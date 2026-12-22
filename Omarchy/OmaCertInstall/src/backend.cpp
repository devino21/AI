#include "backend.h"
#include "restart.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QStandardPaths>
#include <QEventLoopLocker>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QTimer>
#include <QtConcurrentRun>

Backend::Backend(const QString &url, Stores stores, Prewarm prewarm, Alerts alerts, const QString &downloads)
    : m_stores(stores), m_prewarm(prewarm), m_alerts(alerts),
      m_downloads(downloads.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) : downloads),
      m_dashboard(url == "--dashboard"), m_initial(m_dashboard ? QString() : url) {
    connect(&m_profiles, &ProfileWatch::activity, this, &Backend::refresh);
    if (m_initial.isEmpty())
        refresh();
    else
        fetch(url);
}

void Backend::run(const QString &operation, std::function<void(Result &)> job) {
    if (!m_operation.isEmpty())
        return;
    m_operation = operation;
    emit changed();
    auto watcher = new QFutureWatcher<Result>(this);
    const auto locker = std::make_shared<QEventLoopLocker>();
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, locker, operation] {
        const Result r = watcher->result();
        watcher->deleteLater();
        if (operation == "fetch") {
            m_cert = r.cert;
            m_observation = r.observation;
        }
        m_details = m_cert.peer.isNull() ? QVariantMap() : m_cert.details();
        m_targets = r.targets;
        m_profiles.follow(m_targets, m_stores.dataPath());
        m_records = r.records;
        m_alertMode = r.alertMode;
        m_damaged = r.damaged;
        if (operation != "refresh") {
            m_error = r.error;
            m_notice = r.notice;
        }
        m_operation.clear();
        emit changed();
        if (r.installed)
            emit installed();
        if (m_refreshPending) {
            m_refreshPending = false;
            QTimer::singleShot(0, this, &Backend::refresh);
        }
    });
    watcher->setFuture(QtConcurrent::run([job, stores = m_stores, prewarm = m_prewarm, alerts = m_alerts, locker] {
        Result r;
        try {
            job(r);
        } catch (const Problem &e) {
            r.error = e.message;
        }
        const auto targets = stores.discover();
        const bool locked = std::any_of(targets.begin(), targets.end(), [](const auto &t) { return t.lockPid > 1; });
        const int prewarmed = locked ? prewarm.backgroundOwner() : 0;
        for (const auto &target : targets) {
            auto details = target.details();
            details.insert("prewarmed", prewarmed > 1 && target.lockPid == prewarmed);
            r.targets << details;
        }
        try {
            r.alertMode = alerts.mode(stores);
            QList<DamagedRecord> damaged;
            const auto records = stores.receipts(&damaged);
            for (const auto &record : damaged)
                r.damaged << record.details();
            const auto file = stores.dataPath() + "/checks.json";
            auto checks = Health::read(file);
            const auto original = checks;
            if (r.removed)
                checks = {};
            for (const auto &entry : records) {
                const auto origin = entry.cert.origin.toString(QUrl::FullyEncoded);
                if (r.removed && original.contains(origin))
                    checks.insert(origin, original.value(origin));
                if (origin == r.checkedOrigin && !r.observation.isEmpty()
                    && r.observation.value("time").toInteger() >= original.value(origin).toObject().value("time").toInteger())
                    checks.insert(origin, r.observation);
            }
            r.records = Health::describe(records, targets, checks);
            if (checks != original)
                Health::write(file, checks);
        } catch (const Problem &e) {
            r.error = e.message;
        }
        return r;
    }));
}

void Backend::audit() {
    run("audit", [stores = m_stores](Result &) {
        Health::write(stores.dataPath() + "/checks.json", Health::check(stores.receipts()));
    });
}

void Backend::setAlerts(int mode) {
    run("alerts", [mode, alerts = m_alerts, stores = m_stores](Result &r) {
        alerts.configure(stores, mode);
        r.notice = tr("Notification settings saved.");
    });
}

void Backend::testAlert() {
    run("test", [alerts = m_alerts](Result &) {
        alerts.send(tr("Test notification. Click to open the dashboard."));
    });
}

void Backend::refresh() {
    if (!m_operation.isEmpty()) {
        m_refreshPending = true;
        return;
    }
    run("refresh", [](Result &) {});
}

void Backend::pausePrewarm(const QString &id, int pid) {
    run("pause", [id, pid, stores = m_stores, prewarm = m_prewarm](Result &r) {
        prewarm.pause(stores, id, pid);
        r.notice = tr("The browser has quit. You can reopen it after updating certificates.");
    });
}

void Backend::dismiss() {
    m_error.clear();
    m_notice.clear();
    emit changed();
}

void Backend::clear() {
    if (m_operation == "fetch" || m_operation == "install")
        return;
    m_cert = Certificate();
    m_details.clear();
    dismiss();
}

void Backend::fetch(const QString &url, const QString &previous) {
    if (!m_operation.isEmpty())
        return;
    clear();
    run("fetch", [url, previous](Result &r) {
        r.checkedOrigin = Certificate::parse(url).toString(QUrl::FullyEncoded);
        r.observation = {{"time",QDateTime::currentMSecsSinceEpoch()}};
        r.cert = Certificate::fetch(url);
        r.observation = Health::observation(r.cert);
        if (!previous.isEmpty()) {
            if (previous == r.cert.fingerprint())
                r.notice = tr("The device still presents the same certificate.");
            else
                r.error = tr("The fingerprint changed. Verify the new certificate on the device before trusting it.");
        }
    });
}

void Backend::install(const QStringList &ids, const QString &verifiedHash, bool restart) {
    if (!m_operation.isEmpty() || m_cert.peer.isNull() || ids.isEmpty()
        || m_cert.fingerprint() != cleanFingerprint(verifiedHash))
        return;
    QMap<int, QVariantMap> owners;
    if (restart && !m_cert.needsSharedStore()) {
        for (const auto &entry : m_targets) {
            const auto t = entry.toMap();
            const int pid = t.value("lockPid").toInt();
            if (pid > 1 && ids.contains(t.value("id").toString()) && t.value("ready").toBool()
                && !t.value("shared").toBool() && !owners.contains(pid))
                owners.insert(pid, t);
        }
    }
    run("install", [ids, owners, prewarm = m_prewarm, stores = m_stores, cert = m_cert, observation = m_observation](Result &r) {
        const auto problem = cert.restriction();
        if (!problem.isEmpty())
            throw Problem{problem};
        QStringList errors, done, reopened;
        QList<Restart> stopped;
        QSet<int> failed;
        for (const auto &owner : owners) {
            try {
                stopped << Restart::stop(stores, prewarm, owner);
            } catch (const Problem &e) {
                failed.insert(owner.value("lockPid").toInt());
                errors << tr("%1 — %2").arg(owner.value("name").toString(), e.message);
            }
        }
        for (const auto &id : ids) {
            QString name = id;
            try {
                const auto t = stores.target(id);
                if (failed.contains(t.lockPid))
                    continue;
                name = t.name;
                stores.install(cert, t);
                done << t.label();
            } catch (const Problem &e) {
                errors << tr("%1 — %2").arg(name, e.message);
            }
        }
        // Restore each browser once after all writes, including failed writes.
        for (const auto &browser : stopped) {
            if (browser.reopen())
                reopened << browser.name;
            else
                errors << tr("Could not reopen %1. Start it manually.").arg(browser.name);
        }
        r.error = errors.join("\n");
        if (!done.isEmpty()) {
            r.installed = true;
            r.checkedOrigin = cert.origin.toString(QUrl::FullyEncoded);
            r.observation = observation;
            r.notice = cert.needsSharedStore()
                ? tr("Installed in %1. Reopen the browser to apply trust.").arg(done.join(", "))
                : tr("Installed in %1.").arg(done.join(", "));
            if (!reopened.isEmpty())
                r.notice += " " + tr("Reopening %1.").arg(reopened.join(", "));
        }
    });
}

void Backend::remove(const QString &id, const QString &hash) {
    run("remove", [id, hash, stores = m_stores](Result &r) {
        stores.remove(hash, id);
        r.removed = true;
        r.notice = tr("Trust removed. Reopen the browser to apply the change.");
    });
}

void Backend::copy(const QString &text) {
    QGuiApplication::clipboard()->setText(text);
}

void Backend::copyPem() {
    if (!m_cert.peer.isNull())
        copy(QString::fromLatin1(m_cert.peer.toPem()));
}

bool Backend::openDownloads() const {
    return QDesktopServices::openUrl(QUrl::fromLocalFile(m_downloads));
}

void Backend::download(const QString &hash, const QString &target, const QString &format) {
    using Download = std::pair<QString, QString>;
    const auto locker = std::make_shared<QEventLoopLocker>();
    auto watcher = new QFutureWatcher<Download>(this);
    connect(watcher, &QFutureWatcher<Download>::finished, this, [this, watcher, locker] {
        const auto result = watcher->result();
        watcher->deleteLater();
        emit downloadFinished(result.first, result.second);
    });
    watcher->setFuture(QtConcurrent::run([hash, target, format, cert = m_cert, stores = m_stores,
                                         directory = m_downloads, locker]() -> Download {
        try {
            if (target.isEmpty()) {
                if (!cert.peer.isNull() && cert.fingerprint() == hash)
                    return {cert.download(directory, format), {}};
            } else {
                for (const auto &record : stores.receipts())
                    if (record.target == target && record.cert.fingerprint() == hash)
                        return {record.cert.download(directory, format), {}};
            }
            return {{}, tr("This certificate is no longer available. Select it again.")};
        } catch (const Problem &e) {
            return {{}, e.message};
        }
    }));
}
