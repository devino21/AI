#pragma once

#include <QSslCertificate>
#include <QUrl>
#include <QVariantMap>

struct Problem {
    QString message;
};

// Always keep the bytes that were reviewed. Trust changes never reconnect and
// silently take whatever a server presents on a second handshake.
struct Certificate {
    QUrl origin;
    QSslCertificate peer;
    QString fingerprint() const;
    bool selfSigned() const;
    bool needsSharedStore() const;
    QString download(const QString &directory, const QString &format) const;
    QString restriction() const;
    QVariantMap details() const;

    static QUrl parse(QString input);
    static Certificate fetch(const QString &input);
};

QString cleanFingerprint(QString text);
