#include "stores.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <memory>
#include <sqlite3.h>

namespace {
constexpr auto tr = [](const char *s) { return QCoreApplication::translate("Stores", s); };

QString busyMessage() {
    return tr("Close all windows and background processes of the selected browser, then retry.");
}

class Database {
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db{nullptr, sqlite3_close};
    using Query = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;
public:
    Database(const QString &file, bool writable) {
        if (!QFileInfo(file).isFile() || QFileInfo(file).isSymLink())
            throw Problem{tr("Open the browser once to initialize this profile, then close it and refresh.")};
        sqlite3 *raw = nullptr;
        int rc = sqlite3_open_v2(QFile::encodeName(file).constData(), &raw,
                    (writable ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY) | SQLITE_OPEN_NOFOLLOW, nullptr);
        db.reset(raw);
        if (rc != SQLITE_OK)
            throw Problem{tr("Cannot open the certificate database. Check file permissions.")};
        sqlite3_busy_timeout(raw, 800);
        sqlite3_db_config(raw, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
        sqlite3_db_config(raw, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
    }

    Query query(const char *sql, const QByteArray &hash = {}, const QByteArray &der = {}, const QByteArray &trust = {}) {
        sqlite3_stmt *s = nullptr;
        const int rc = sqlite3_prepare_v2(db.get(), sql, -1, &s, nullptr);
        Query stmt(s, sqlite3_finalize);
        if (rc == SQLITE_BUSY || rc == SQLITE_LOCKED)
            throw Problem{busyMessage()};
        if (rc != SQLITE_OK || !s)
            throw Problem{tr("Unrecognized certificate database. No changes were made.")};
        if (!hash.isEmpty())
            sqlite3_bind_text(s, 1, hash.constData(), hash.size(), SQLITE_TRANSIENT);
        if (!der.isEmpty())
            sqlite3_bind_blob(s, 2, der.constData(), der.size(), SQLITE_TRANSIENT);
        if (!trust.isEmpty())
            sqlite3_bind_blob(s, 3, trust.constData(), trust.size(), SQLITE_TRANSIENT);
        return stmt;
    }

    bool step(const Query &stmt) {
        const int rc = sqlite3_step(stmt.get());
        if (rc == SQLITE_BUSY || rc == SQLITE_LOCKED)
            throw Problem{busyMessage()};
        if (rc != SQLITE_DONE && rc != SQLITE_ROW)
            throw Problem{tr("The certificate database rejected the operation. Check permissions and free space.")};
        return rc == SQLITE_ROW;
    }

    void validate() {
        // Only touch Chromium's v1 ServerCertificate schema. Never create or
        // migrate browser tables, replace a distrust rule, or loosen constraints.
        if (!step(query("SELECT 1 WHERE (SELECT value FROM meta WHERE key='version')='1' "
                        "AND (SELECT value FROM meta WHERE key='last_compatible_version')='1' "
                        "AND (SELECT count(*) FROM pragma_table_info('certificates'))=3 "
                        "AND (SELECT count(*) FROM pragma_table_info('certificates') "
                        "WHERE (name='sha256hash_hex' AND pk=1 AND type='TEXT') OR "
                        "(name IN ('der_cert','trust_settings') AND type='BLOB'))=3 "
                        "AND NOT EXISTS (SELECT 1 FROM sqlite_schema WHERE type IN ('trigger','view'))")))
            throw Problem{tr("Unsupported browser database version. No changes were made.")};
    }

    static QByteArray trusted() {
        // Chromium CertificateMetadata v1: field 1 (trust), message length 2,
        // field 1 (trust_type), enum TRUSTED (3). Only explicit CA:false here.
        return QByteArray::fromHex("0a020803");
    }

    QString rule(const Certificate &cert) {
        step(query("BEGIN"));
        validate();
        const auto hash = cert.fingerprint().toLatin1();
        const auto der = cert.peer.toDer();
        auto rows = query("SELECT sha256hash_hex=?1 AND der_cert=?2 AND trust_settings=?3 "
                          "FROM certificates WHERE lower(sha256hash_hex)=?1 OR der_cert=?2", hash, der, trusted());
        if (!step(rows))
            return "missing";
        return sqlite3_column_int(rows.get(), 0) == 1 && !step(rows) ? "present" : "changed";
    }

    void changeChromium(const Certificate &cert, bool removing) {
        step(query("BEGIN EXCLUSIVE"));
        validate();
        const QByteArray trust = trusted();
        const auto hash = cert.fingerprint().toLatin1();
        const auto der = cert.peer.toDer();
        const char *exact = "sha256hash_hex=?1 AND der_cert=?2 AND trust_settings=?3";
        if (removing) {
            step(query(QByteArray("DELETE FROM certificates WHERE ") + exact, hash, der, trust));
        } else {
            if (step(query("SELECT 1 FROM certificates WHERE lower(sha256hash_hex)=?1 OR der_cert=?2", hash, der)))
                throw Problem{tr("This certificate already has a browser rule. It was left unchanged.")};
            step(query("INSERT INTO certificates(sha256hash_hex,der_cert,trust_settings) VALUES(?1,?2,?3)",
                       hash, der, trust));
        }
        if (sqlite3_changes(db.get()) != 1 ||
            step(query(QByteArray("SELECT 1 FROM certificates WHERE ") + exact, hash, der, trust)) == removing)
            throw Problem{tr("The saved certificate or its trust settings changed. Nothing was overwritten.")};
        step(query("COMMIT"));
        // sqlite3_close rolls back any uncommitted transaction on an exception.
    }
};

QByteArray certutil(const QString &dir, QStringList args, const QByteArray &input = {}) {
    QProcess p;
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("LC_ALL", "C");
    p.setProcessEnvironment(env);
    const QString exe = QStandardPaths::findExecutable("certutil");
    if (exe.isEmpty())
        throw Problem{tr("Install the nss package to use the shared store.")};
    p.start(exe, QStringList{"-d", "sql:" + dir} + args);
    if (!input.isEmpty())
        p.write(input);
    p.closeWriteChannel();
    if (!p.waitForFinished(6000)) {
        p.kill();
        p.waitForFinished();
        throw Problem{tr("NSS did not respond. Check the browser’s certificate manager.")};
    }
    if (p.exitCode() != 0 || p.exitStatus() != QProcess::NormalExit)
        throw Problem{tr("NSS could not complete the operation. %1").arg(QString::fromUtf8(p.readAllStandardError()).trimmed().left(300))};
    return p.readAllStandardOutput();
}

QString sharedRule(const Target &target, const Certificate &cert) {
    const QString dir = QFileInfo(target.database).absolutePath();
    const auto der = cert.peer.toDer();
    const QString nick = "OmaCertInstall-" + cert.fingerprint();
    const auto hasPeer = [&] {
        const auto list = QString::fromUtf8(certutil(dir, {"-L"}));
        return list.contains(QRegularExpression("(?m)^" + nick + "[ \\t]+P,,[ \\t]*$"))
               && certutil(dir, {"-L", "-n", nick, "-r"}) == der;
    };
    // A read-only guard against changing a pre-existing entry under another
    // nickname. NSS owns all writes and the private-key database is untouched.
    const auto present = [&] {
        Database nss(target.database, false);
        return nss.step(nss.query("SELECT 1 FROM nssPublic WHERE CAST(a3 AS TEXT)=?1 OR a11=?2",
                                  nick.toUtf8(), der));
    };
    if (!present())
        return "missing";
    return hasPeer() ? "present" : "changed";
}

void changeShared(const Target &target, const Certificate &cert, bool removing) {
    const QString dir = QFileInfo(target.database).absolutePath();
    const QString nick = "OmaCertInstall-" + cert.fingerprint();
    const auto state = sharedRule(target, cert);
    if (removing) {
        if (state != "present")
            throw Problem{tr("The NSS entry is missing or has changed. Nothing was removed.")};
        certutil(dir, {"-D", "-n", nick});
        if (sharedRule(target, cert) != "missing")
            throw Problem{tr("Could not verify removal. Check your browser’s certificate manager.")};
    } else {
        if (state != "missing")
            throw Problem{tr("NSS already contains this certificate. Its trust settings were preserved.")};
        certutil(dir, {"-A", "-t", "P,,", "-n", nick}, cert.peer.toDer());
        if (sharedRule(target, cert) != "present")
            throw Problem{tr("Could not confirm peer trust. Check your browser’s certificate manager.")};
    }
}
}

bool Target::ready() const {
    return reason.isEmpty() && lockPid != ProbeFailed && QFileInfo(database).isFile();
}

QString Target::label() const {
    return profile.isEmpty() ? name : name + " · " + (profile == "Default" ? tr("Default profile") : profile);
}

QVariantMap Target::details() const {
    return {{"id", id}, {"name", name}, {"profile", profile}, {"icon", icon}, {"database", database},
            {"running", running()}, {"lockPid", std::max(0, lockPid)}, {"shared", shared},
            {"unavailable", lockPid == ProbeFailed && QFileInfo(database).isFile()},
            {"ready", ready()}, {"reason", reason}};
}

QVariantMap Receipt::details() const {
    QVariantMap out = cert.details();
    out.insert("target", target);
    out.insert("label", label);
    return out;
}

Stores::Stores() : Stores(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation),
                          QDir::homePath(), QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)) { scanDesktop = true; }

Stores::Stores(QString config, QString home, QString data) : config(config), home(home), data(data) {}

bool Stores::compatible(const QString &database) {
    try {
        Database(database, false).validate();
        return true;
    } catch (const Problem &) {
        return false;
    }
}

QString Stores::rule(const Receipt &r, const QList<Target> &targets) {
    // A receipt alone is never evidence that the rule is still installed.
    for (const auto &t : targets) {
        if (t.id != r.target || t.database != r.database || !t.ready() || t.running())
            continue;
        try {
            return t.shared ? sharedRule(t, r.cert) : Database(t.database, false).rule(r.cert);
        } catch (const Problem &) {
            return "unchecked";
        }
    }
    return "unchecked";
}

Target Stores::target(const QString &id) const {
    for (const auto &t : discover())
        if (t.id == id)
            return t;
    throw Problem{tr("Browser profile unavailable. Refresh the browser list.")};
}

QString Stores::receiptFile(const QString &id, const QString &sha256) const {
    return data + "/records/" + id + "_" + sha256 + ".json";
}

QList<Receipt> Stores::receipts(QList<DamagedRecord> *damaged) const {
    QList<Receipt> result;
    const auto skip = [damaged](const QString &file, const QString &problem) {
        if (damaged)
            damaged->append({file, problem});
    };
    const QDir folder(data + "/records");
    for (const auto &f : folder.entryInfoList({"*.json"}, QDir::Files | QDir::NoSymLinks, QDir::Time)) {
        const QString path = f.absoluteFilePath();
        QFile input(path);
        if (!input.open(QIODevice::ReadOnly)) {
            skip(path, tr("Cannot read this installation record. Check its permissions."));
            continue;
        }
        const auto obj = QJsonDocument::fromJson(input.read(1024 * 1024)).object();
        const QString id = obj["target"].toString();
        Certificate cert;
        try {
            cert.origin = Certificate::parse(obj["origin"].toString());
            cert.peer = QSslCertificate(QByteArray::fromBase64(obj["der"].toString().toLatin1()), QSsl::Der);
        } catch (const Problem &) {
            // Its advice is for an address someone types. No certificate then.
        }
        if (cert.peer.isNull() || path != receiptFile(id, cert.fingerprint()))
            skip(path, tr("This installation record is damaged. The browser may still trust its certificate. Remove that certificate in the browser’s certificate manager, then delete the file."));
        else
            result << Receipt{id, obj["label"].toString(), obj["database"].toString(), cert};
    }
    return result;
}

void Stores::install(const Certificate &cert, const Target &t) const {
    const auto problem = cert.restriction();
    if (!problem.isEmpty())
        throw Problem{problem};
    if (cert.needsSharedStore() != t.shared)
        throw Problem{tr("Choose a compatible trust store for this certificate.")};
    change(cert, t, false);
}

void Stores::remove(const QString &sha256, const QString &id) const {
    const auto t = target(id);
    QList<DamagedRecord> damaged;
    for (const auto &receipt : receipts(&damaged))
        if (receipt.target == id && receipt.cert.fingerprint() == sha256 && receipt.database == t.database)
            return change(receipt.cert, t, true);
    for (const auto &record : damaged)
        if (record.file == receiptFile(id, sha256))
            throw Problem{record.problem + "\n" + record.file};
    throw Problem{tr("No matching installation record was found for this profile.")};
}

void Stores::change(const Certificate &cert, const Target &t, bool removing) const {
    if (!QDir().mkpath(data + "/records", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
        throw Problem{tr("Cannot create the local installation history.")};
    QLockFile lock(data + "/change.lock");
    if (!lock.tryLock())
        throw Problem{tr("Another installation is in progress. Try again shortly.")};
    const auto current = target(t.id);
    if (current.database != t.database || current.shared != t.shared)
        throw Problem{tr("The browser profile changed. Refresh the browser list.")};
    if (!current.reason.isEmpty())
        throw Problem{current.reason};
    if (current.running())
        throw Problem{busyMessage()};
    if (current.lockPid == Target::ProbeFailed && QFileInfo(current.database).isFile())
        throw Problem{tr("Cannot check this profile’s lock. Check file permissions.")};
    const QString path = receiptFile(t.id, cert.fingerprint());
    // A browser can lose a rule independently of the local history. Restore
    // only a confirmed absence in the original store after a fresh review.
    bool restore = false;
    if (!removing && QFileInfo::exists(path)) {
        for (const auto &r : receipts()) {
            if (r.target == current.id && r.cert.fingerprint() == cert.fingerprint()
                && r.database == current.database && r.cert.origin == cert.origin
                && rule(r, {current}) == "missing") {
                restore = true;
                break;
            }
        }
    }
    if (!restore && QFileInfo::exists(path) != removing)
        throw Problem{tr("The installation history has changed. Check the Dashboard before retrying.")};
    QSaveFile record(path);
    record.setDirectWriteFallback(false);
    if (!removing && !restore) {
        const QJsonObject obj{{"origin", cert.origin.toString(QUrl::FullyEncoded)}, {"target", t.id},
                              {"label", t.label()}, {"database", t.database},
                              {"der", QString::fromLatin1(cert.peer.toDer().toBase64())}};
        const QByteArray bytes = QJsonDocument(obj).toJson();
        if (!record.open(QIODevice::WriteOnly) || record.write(bytes) != bytes.size() || !record.flush())
            throw Problem{tr("Cannot save a local installation record. Check permissions and free space.")};
    }
    const auto apply = [&](bool remove) {
        if (t.shared)
            changeShared(t, cert, remove);
        else
            Database(t.database, true).changeChromium(cert, remove);
    };
    apply(removing);
    if (removing) {
        if (!QFile::remove(path))
            throw Problem{tr("Trust removed, but the installation record could not be deleted.")};
    } else if (!restore && !record.commit()) {
        apply(true);
        throw Problem{tr("Could not save the record. The installation was rolled back.")};
    }
}
