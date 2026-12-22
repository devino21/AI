#include "health.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QLockFile>
#include <QProcess>
#include <QSaveFile>
#include <QThreadPool>
#include <QtConcurrentMap>

namespace {
constexpr auto tr = [](const char *s) { return QCoreApplication::translate("Health", s); };
const QString timer = "omacertinstall-notify.timer";

bool command(const QString &program, const QStringList &args) {
    QProcess child;
    child.start(program, args);
    child.closeWriteChannel();
    return child.waitForFinished(12000) && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0;
}
}

QJsonObject Health::read(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.read(8*1024*1024)).object();
}

void Health::write(const QString &path, const QJsonObject &data) {
    const auto bytes = QJsonDocument(data).toJson(QJsonDocument::Compact);
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!QDir().mkpath(QFileInfo(path).absolutePath(), QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner)
        || !file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner|QFile::WriteOwner)
        || file.write(bytes) != bytes.size() || !file.commit())
        throw Problem{tr("Could not save dashboard settings. Check file permissions.")};
}

QJsonObject Health::observation(const Certificate &cert) {
    return {{"sha256",cert.fingerprint()}, {"time",QDateTime::currentMSecsSinceEpoch()}};
}

QJsonObject Health::check(const QList<Receipt> &records) {
    QStringList origins;
    for (const auto &r : records)
        origins << r.cert.origin.toString(QUrl::FullyEncoded);
    origins.removeDuplicates();
    QThreadPool pool;
    pool.setMaxThreadCount(4);
    const auto results = QtConcurrent::blockingMapped<QList<QJsonObject>>(&pool, origins, [](const QString &origin) {
        try {
            return observation(Certificate::fetch(origin));
        } catch (const Problem &) {
            return QJsonObject{{"time", QDateTime::currentMSecsSinceEpoch()}};
        }
    });
    QJsonObject checks;
    for (int i = 0; i < origins.size(); ++i)
        checks.insert(origins[i], results[i]);
    return checks;
}

QVariantList Health::describe(const QList<Receipt> &records, const QList<Target> &targets, const QJsonObject &checks) {
    QVariantList rows;
    for (const auto &r : records) {
        auto row = r.details();
        const auto observation = checks[row["origin"].toString()].toObject();
        const auto hash = observation["sha256"].toString();
        const auto store = Stores::rule(r, targets);
        const QString server = observation.isEmpty() ? "unchecked" : hash.isEmpty() ? "unreachable"
                              : hash == r.cert.fingerprint() ? "match" : "changed";
        const auto lifetime = QDateTime::currentDateTimeUtc().secsTo(r.cert.peer.expiryDate());
        row["days"] = lifetime <= 0 ? 0 : (lifetime + 86399)/86400;
        row["store"] = store;
        row["server"] = server;
        row["serverSha256"] = hash;
        if (!observation.isEmpty())
            row["checkedAt"] = QDateTime::fromMSecsSinceEpoch(observation["time"].toInteger());
        row["attention"] = !row["problem"].toString().isEmpty() || store == "missing" || store == "changed"
                        || server == "changed" || server == "unreachable";
        rows << row;
    }
    return rows;
}

int Alerts::mode(const Stores &stores) const {
    const auto current = Health::read(stores.dataPath() + "/alerts.json")["mode"].toInt();
    return current == 1 || current == 2 ? current : 0;
}

void Alerts::configure(const Stores &stores, int requested) const {
    const auto path = stores.dataPath() + "/alerts.json";
    const int previous = mode(stores);
    if (requested < 0 || requested > 2)
        throw Problem{tr("Invalid notification setting.")};
    if (!command(systemctl, {"--user", "daemon-reload"}))
        throw Problem{tr("Cannot reach the user service manager.")};
    // The timer is only enabled here, after the user saves their choice.
    Health::write(path, {{"mode",requested}});
    if (!command(systemctl, {"--user", requested ? "enable" : "disable", "--now", timer})) {
        Health::write(path, {{"mode",previous}});
        throw Problem{tr("Could not change the notification timer. Check the app installation.")};
    }
}

void Alerts::send(const QString &message) const {
    // Omarchy accepts a fixed argument vector for click-through. Keep device
    // names and fingerprints off the desktop and notification history.
    if (!command(omarchy, {"notification","send","--app-name","OmaCertInstall","-i","omacertinstall","-u","normal",
                           tr("Certificate health"),message,"--exec",QCoreApplication::applicationFilePath(),"open","--dashboard"}))
        throw Problem{tr("Could not send the notification. Check the Omarchy session.")};
}

QVariantMap Alerts::run(const Stores &stores) const {
    const int setting = mode(stores);
    if (!setting)
        return {{"enabled",false},{"sent",false}};
    const auto root = stores.dataPath();
    QLockFile lock(root + "/notify.lock");
    if (!lock.tryLock())
        throw Problem{tr("A notification check is already running.")};
    const auto records = stores.receipts();
    const auto previous = Health::read(root + "/notified.json");
    QJsonObject current;
    QJsonObject checks;
    if (setting == 2) {
        checks = Health::check(records);
        Health::write(root + "/checks.json", checks);
    }
    const auto targets = stores.discover();
    QSet<QString> expiry, changes, offline, recovered, rules;
    for (const auto &r : records) {
        const auto hash = r.cert.fingerprint();
        const auto origin = r.cert.origin.toString(QUrl::FullyEncoded);
        const auto left = QDateTime::currentDateTimeUtc().secsTo(r.cert.peer.expiryDate());
        const int bucket = left <= 0 ? 0 : left <= 86400 ? 1 : left <= 7*86400 ? 7 : left <= 30*86400 ? 30 : -1;
        if (bucket >= 0) {
            current[hash] = bucket;
            if (previous[hash].toInt(-1) != bucket)
                expiry.insert(hash);
        }
        const auto ruleKey = "rule|" + r.target + "|" + hash;
        const auto rule = Stores::rule(r, targets);
        if (rule == "missing" || rule == "changed") {
            current[ruleKey] = rule;
            if (previous.value(ruleKey).toString() != rule)
                rules.insert(ruleKey);
        } else if (rule == "unchecked" && previous.contains(ruleKey)) {
            current[ruleKey] = previous.value(ruleKey);
        }
        if (setting != 2) continue;
        const auto observed = checks[origin].toObject()["sha256"].toString();
        const auto key = origin + "|" + hash;
        const auto old = previous[key].toString();
        if (observed.isEmpty()) {
            const bool repeated = old == "down" || old == "offline";
            current[key] = repeated ? "offline" : "down";
            if (old == "down") offline.insert(origin);
        } else if (observed != hash) {
            current[key] = observed;
            if (old != observed) changes.insert(origin);
        } else if (old == "offline" || old.size() == 64) {
            recovered.insert(origin);
        }
    }
    QStringList parts;
    if (!expiry.isEmpty()) parts << tr("Expiring or expired (%1)").arg(expiry.size());
    if (!rules.isEmpty()) parts << tr("Browser rules to review (%1)").arg(rules.size());
    if (!changes.isEmpty()) parts << tr("Changed (%1)").arg(changes.size());
    if (!offline.isEmpty()) parts << tr("Unreachable (%1)").arg(offline.size());
    if (!recovered.isEmpty()) parts << tr("Recovered (%1)").arg(recovered.size());
    if (!parts.isEmpty())
        send(parts.join("  ·  "));
    Health::write(root + "/notified.json", current);
    return {{"enabled",true},{"sent",!parts.isEmpty()},{"origins",checks.size()}};
}
