#include "certificate.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QHostAddress>
#include <QTemporaryDir>
#include <QFile>
#include <openssl/pkcs7.h>
#include <QNetworkProxy>
#include <QRegularExpression>
#include <QSslSocket>
#include <openssl/x509v3.h>
#include <memory>

namespace {
constexpr auto tr = [](const char *s) { return QCoreApplication::translate("Certificate", s); };

using X509Ptr = std::unique_ptr<X509, decltype(&X509_free)>;
X509Ptr decode(const QSslCertificate &peer) {
    const QByteArray der = peer.toDer();
    const auto *p = reinterpret_cast<const unsigned char *>(der.constData());
    return X509Ptr(d2i_X509(nullptr, &p, der.size()), X509_free);
}

QString plain(QString text) {
    // Do not let control characters from the peer rearrange labels or values.
    return text.remove(QRegularExpression("[\\p{Cc}\\p{Cf}]")).left(2048);
}
}

QString cleanFingerprint(QString text) {
    text.remove(QRegularExpression("[:\\s]"));
    if (!QRegularExpression("^[0-9a-fA-F]{64}$").match(text).hasMatch())
        return {};
    return text.toLower();
}

QUrl Certificate::parse(QString input) {
    input = input.trimmed();
    const QString invalid = tr("Enter an HTTPS address or a host with an optional port. Leave out credentials.");
    if (input.isEmpty() || input.size() > 8192 || input.contains('\\') ||
        input.contains(QRegularExpression("[\\p{Cc}\\p{Cf}]")))
        throw Problem{invalid};
    if (!input.contains("://"))
        input.prepend("https://");
    const QUrl url(input, QUrl::StrictMode);
    const QString host = url.host(QUrl::FullyEncoded);
    if (!url.isValid() || url.scheme() != "https" || host.isEmpty() || host.startsWith('.') || host.contains('%')
        || url.authority().contains('@') || url.port(443) < 1)
        throw Problem{invalid};
    // No URL path, query or fragment is ever sent, logged or saved.
    QUrl origin;
    origin.setScheme("https");
    origin.setHost(url.host());
    if (url.port(443) != 443)
        origin.setPort(url.port());
    if (!origin.isValid())
        throw Problem{invalid};
    return origin;
}

Certificate Certificate::fetch(const QString &input) {
    const QUrl origin = parse(input);
    if (!QSslSocket::supportsSsl())
        throw Problem{tr("TLS is unavailable. Check your Qt and OpenSSL installation.")};
    QSslSocket socket;
    socket.setProxy(QNetworkProxy::NoProxy);
    // This socket only collects the public certificate. Do not send HTTP
    // requests, follow redirects, offer client credentials or change Qt defaults.
    socket.setPeerVerifyMode(QSslSocket::QueryPeer);
    socket.connectToHostEncrypted(origin.host(), origin.port(443));
    if (!socket.waitForEncrypted(10000))
        throw Problem{tr("Could not connect to %1. %2").arg(origin.authority(), socket.errorString())};
    const QSslCertificate peer = socket.peerCertificate();
    socket.abort();
    if (peer.isNull())
        throw Problem{tr("The server did not present a certificate.")};
    return {origin, peer};
}

QString Certificate::fingerprint() const {
    return QString::fromLatin1(peer.digest(QCryptographicHash::Sha256).toHex());
}

bool Certificate::selfSigned() const {
    auto x = decode(peer);
    return x && X509_self_signed(x.get(), 1) == 1;
}

bool Certificate::needsSharedStore() const {
    // Chromium can interpret a trusted certificate without basicConstraints
    // (or with CA=true) as an issuer. Only NSS can express peer-only trust then.
    auto x = decode(peer);
    if (!x)
        return true;
    const uint32_t flags = X509_get_extension_flags(x.get());
    return !(flags & EXFLAG_BCONS) || (flags & (EXFLAG_CA | EXFLAG_INVALID));
}

QString Certificate::restriction() const {
    auto x = decode(peer);
    if (!x || peer.isBlacklisted() || !peer.effectiveDate().isValid() || !peer.expiryDate().isValid()
        || X509_get_extension_flags(x.get()) & (EXFLAG_INVALID | EXFLAG_CRITICAL))
        return tr("The certificate is invalid or has unsupported extensions.");
    const auto now = QDateTime::currentDateTimeUtc();
    if (peer.expiryDate() <= now)
        return tr("This certificate has expired. Renew it on the device first.");
    if (peer.effectiveDate() > now)
        return tr("This certificate is not valid yet. Check the device clock.");
    const QString host = origin.host();
    const QByteArray name = QUrl::toAce(host);
    const bool match = QHostAddress(host).isNull()
        ? !name.isEmpty() && X509_check_host(x.get(), name.constData(), name.size(),
              X509_CHECK_FLAG_NEVER_CHECK_SUBJECT | X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS, nullptr) == 1
        : X509_check_ip_asc(x.get(), host.toLatin1().constData(), 0) == 1;
    if (!match)
        return tr("No matching subject alternative name for %1. Use a listed name or reissue the certificate.").arg(host);
    if (!selfSigned())
        return tr("Only self-signed server certificates can be installed. For a private CA, use your issuer’s trusted root.");
    if (X509_check_purpose(x.get(), X509_PURPOSE_SSL_SERVER, 0) != 1)
        return tr("This certificate does not allow TLS server authentication.");
    return {};
}

QVariantMap Certificate::details() const {
    QStringList names;
    const auto sans = peer.subjectAlternativeNames();
    for (auto it = sans.cbegin(); it != sans.cend(); ++it)
        if (it.key() == QSsl::DnsEntry || it.key() == QSsl::IpAddressEntry)
            names << plain(it.value());
    names.sort();
    return {{"origin", origin.toString(QUrl::FullyEncoded)}, {"host", origin.authority(QUrl::FullyEncoded)},
            {"subject", plain(peer.subjectDisplayName())}, {"issuer", plain(peer.issuerDisplayName())},
            {"names", names.join(", ")}, {"serial", QString::fromLatin1(peer.serialNumber())},
            {"start", peer.effectiveDate()}, {"expiry", peer.expiryDate()}, {"selfSigned", selfSigned()},
            {"sha256", fingerprint()}, {"sharedOnly", needsSharedStore()}, {"problem", restriction()}};
}

// Write the reviewed public certificate, never a new fetch, chain or private key.
QString Certificate::download(const QString &directory, const QString &format) const {
    QByteArray bytes;
    if (format == "pem" || format == "crt")
        bytes = peer.toPem();
    else if (format == "der" || format == "cer")
        bytes = peer.toDer();
    else if (format == "p7b") {
        auto x = decode(peer);
        std::unique_ptr<PKCS7, decltype(&PKCS7_free)> bag(PKCS7_new(), PKCS7_free);
        if (x && bag && PKCS7_set_type(bag.get(), NID_pkcs7_signed)
            && PKCS7_content_new(bag.get(), NID_pkcs7_data) && PKCS7_add_certificate(bag.get(), x.get())) {
            PKCS7_set_detached(bag.get(), 1);
            const int size = i2d_PKCS7(bag.get(), nullptr);
            if (size > 0) {
                bytes.resize(size);
                auto *out = reinterpret_cast<unsigned char *>(bytes.data());
                if (i2d_PKCS7(bag.get(), &out) != size)
                    bytes.clear();
            }
        }
    }
    if (peer.isNull() || bytes.isEmpty())
        throw Problem{tr("Could not encode this certificate.")};

    const auto failure = tr("Could not save the file. Check your Downloads folder and available space.");
    QDir dir(directory);
    if (!QDir::isAbsolutePath(directory) || !QDir().mkpath(directory))
        throw Problem{failure};
    const auto host = origin.host(QUrl::FullyEncoded).left(100).replace(QRegularExpression("[^A-Za-z0-9.-]"), "_");
    const auto base = host + "-" + fingerprint().left(12);
    // Stage privately in the destination filesystem. Publish only a complete
    // file, leaving existing downloads and symbolic links alone.
    QTemporaryDir staging(dir.filePath(".omacert-XXXXXX"));
    if (!staging.isValid())
        throw Problem{failure};
    QFile file(staging.filePath("certificate"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFile::ReadOwner | QFile::WriteOwner)
        || file.write(bytes) != bytes.size() || !file.flush())
        throw Problem{failure};
    file.close();
    // QFile::rename refuses to replace a file, even on simultaneous downloads.
    for (int i = 0; i < 1000; ++i) {
        const auto suffix = i ? QString(" (%1)").arg(i) : QString();
        const auto path = dir.filePath(base + suffix + "." + format);
        if (file.rename(path))
            return path;
        if (!QFileInfo::exists(path))
            break;
    }
    throw Problem{failure};
}
