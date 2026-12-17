#include "backend.h"
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QGuiApplication>
#include <QHostInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <cmath>

Backend::Backend(QString path, QString command)
    : folder(path.isEmpty() ? QDir::homePath() + "/.local/share/omabasalt" : path),
      program(command.isEmpty() ? QDir::homePath() + "/.local/bin/omabasalt-server" : command) {
    const auto shell = QDir::homePath() + "/.config/omarchy/shell.toml";
    auto *watch = new QFileSystemWatcher(this);
    auto readSize = [this, shell, watch] {
        QFile file(shell);
        if (!file.open(QIODevice::ReadOnly))
            return;
        if (!watch->files().contains(shell))
            watch->addPath(shell);
        auto m = QRegularExpression("base-size *= *([0-9]+)").match(QString::fromUtf8(file.readAll()));
        textSize = m.hasMatch() ? qBound(10, m.captured(1).toInt(), 19) : 12;
        emit updated();
    };
    connect(watch, &QFileSystemWatcher::fileChanged, this, readSize);
    readSize();
    QFile rules(":/options.json");
    if (!rules.open(QIODevice::ReadOnly))
        qFatal("Missing option schema");
    schema = QJsonDocument::fromJson(rules.readAll()).object().toVariantMap();
    for (auto it = schema.cbegin(); it != schema.cend(); ++it)
        defaults[it.key()] = it.value().toList().first();
    saved = defaults;
    QFile file(folder + "/desk.json");
    if (file.exists()) {
        const auto doc =
            file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()) : QJsonDocument();
        if (!doc.isObject())
            error = tr("Cannot read the saved settings.");
        const auto map = doc.object().toVariantMap();
        for (auto it = map.cbegin(); it != map.cend(); ++it) {
            if (valid(it.key(), it.value()))
                saved[it.key()] = it.value();
            else
                error = tr("Invalid setting: %1").arg(it.key());
        }
    }
    options = saved;
    network.setProxy(QNetworkProxy::NoProxy);
    sample.setInterval(1000);
    connect(&sample, &QTimer::timeout, this, &Backend::readActivity);
    timer.setInterval(2300);
    connect(&timer, &QTimer::timeout, this, &Backend::refresh);
    throttle.setInterval(250);
    throttle.setSingleShot(true);
    connect(&throttle, &QTimer::timeout, this, &Backend::refresh);
    connect(&probe, &QProcess::finished, this, [this](int code) {
        const auto doc = QJsonDocument::fromJson(probe.readAllStandardOutput());
        if (code || !doc.isObject()) {
            auto detail = QString::fromUtf8(probe.readAllStandardError()).trimmed();
            if (error.isEmpty())
                fail(detail.isEmpty() ? tr("Service status unavailable.") : detail);
            return;
        }
        stats = doc.object().toVariantMap();
        if (stats.value("ready").toBool() && stats.value("port").toInt() > 0) {
            if (!sample.isActive()) {
                sample.start();
                readActivity();
            }
        } else {
            sample.stop();
            setActivity({});
        }
        emit updated();
    });
    connect(&probe, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && error.isEmpty())
            fail(tr("Cannot start %1").arg(program));
    });
    connect(&control, &QProcess::readyReadStandardOutput, this, [this] {
        if (!action.startsWith("runtime-") && !action.startsWith("use-"))
            return;
        while (control.canReadLine()) {
            const auto line = QString::fromUtf8(control.readLine()).trimmed();
            if (!line.isEmpty()) {
                componentMessage = line;
                append(line);
                emit updated();
            }
        }
    });
    connect(&control, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const auto cmd = action;
        const bool ok = code == 0 && status == QProcess::NormalExit;
        const QString reply = QString::fromUtf8(control.readAll()).trimmed();
        const bool component = cmd.startsWith("runtime-") || cmd.startsWith("use-");
        action.clear();
        if (component && !reply.isEmpty())
            componentMessage = reply.section('\n', -1);
        if (component && !ok && !componentMessage.isEmpty())
            fail(componentMessage);
        else if (!ok)
            fail(reply.isEmpty() ? tr("Command failed. Check the log.") : reply.section('\n', -1));
        if (ok && !component && cmd != "restore") {
            stats["state"] = cmd == "stop" ? "inactive" : "activating";
            stats["ready"] = false;
            stats["percent"] = 0;
            sample.stop();
            setActivity({});
        }
        emit updated();
        emit completed(cmd, ok);
        throttle.start();
    });
    connect(&control, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        auto cmd = action;
        action.clear();
        fail(tr("Cannot start %1").arg(program));
        emit completed(cmd, false);
    });
    connect(&journal, &QProcess::readyReadStandardOutput, this, [this] {
        while (journal.canReadLine()) {
            auto event = QJsonDocument::fromJson(journal.readLine()).object();
            auto msg = event["MESSAGE"].toString().trimmed();
            if (msg.isEmpty() || msg.contains("[systemd-run]"))
                continue;
            append(msg, event["__REALTIME_TIMESTAMP"].toString().toLongLong() / 1000);
        }
        if (!throttle.isActive() && timer.isActive())
            throttle.start();
    });
    connect(&journal, &QProcess::errorOccurred, this, [this] { fail(tr("Cannot open the service journal.")); });
    connect(&journal, &QProcess::finished, this, [this] { fail(tr("Service journal disconnected.")); });
}

Backend::~Backend() {
    for (auto *p : {&probe, &control, &journal}) {
        p->disconnect();
        if (p->state() != QProcess::NotRunning) {
            p->kill();
            p->waitForFinished(1000);
        }
    }
}
bool Backend::pending() const {
    auto live = stats.value("config").toMap();
    return stats.value("state") == "active" && !live.isEmpty() && live != saved;
}
bool Backend::valid(QString key, QVariant value) const {
    auto rule = schema.value(key).toList();
    if (rule.size() == 2)
        return rule[1].toList().contains(value);
    if (rule.size() != 4)
        return false;
    bool ok = false;
    double n = value.toDouble(&ok);
    return ok && n >= rule[1].toDouble() && n <= rule[2].toDouble() &&
           (rule[3].toDouble() < 1 || n == std::floor(n));
}
void Backend::replace(QVariantMap values) {
    if (values == options)
        return;
    if (past.size() >= 128)
        past.removeFirst();
    past.append(options);
    future.clear();
    options = values;
    emit edited();
}
void Backend::change(QString key, QVariant value) {
    if (!valid(key, value)) {
        fail(tr("Invalid setting: %1").arg(key));
        return;
    }
    auto next = options;
    next[key] = value;
    replace(next);
}
void Backend::undo() {
    if (!past.isEmpty()) {
        future.append(options);
        options = past.takeLast();
        emit edited();
    }
}
void Backend::redo() {
    if (!future.isEmpty()) {
        past.append(options);
        options = future.takeLast();
        emit edited();
    }
}
void Backend::reset(bool factory) { replace(factory ? defaults : saved); }
bool Backend::save() {
    QSaveFile file(folder + "/desk.json");
    file.setDirectWriteFallback(false);
    auto bytes = QJsonDocument(QJsonObject::fromVariantMap(options)).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        fail(file.errorString());
        return false;
    }
    saved = options;
    error.clear();
    emit edited();
    emit updated();
    append(tr("Settings saved."));
    return true;
}
void Backend::monitor(bool active) {
    if (!running) {
        running = true;
        if (QFileInfo::exists(program)) {
            journal.start("journalctl", {"--user", "-u", "omabasalt-session.service", "--no-pager", "-n", "400", "-f",
                                         "-o", "json", "--output-fields=MESSAGE"});
            refresh();
        } else
            fail(tr("Cannot start %1").arg(program));
    }
    if (QFileInfo::exists(program)) {
        timer.start(active ? 2300 : 6000);
        if (active)
            refresh();
    } else
        timer.stop();
}
void Backend::refresh() {
    if (probe.state() == QProcess::NotRunning && action.isEmpty())
        probe.start(program, {"inspect"});
}
void Backend::run(QString cmd) {
    static const QRegularExpression install(R"(^runtime-install [0-9]{1,9}(?:\.[0-9]{1,9}){2}\z)");
    if (!action.isEmpty() || (!install.match(cmd).hasMatch() && !QStringList{"start", "stop", "restart", "restore",
            "runtime-check", "runtime-upgrade", "runtime-rollback", "use-sc117", "use-obliteratus"}.contains(cmd)))
        return;
    componentMessage.clear();
    action = cmd;
    error.clear();
    append("$ omabasalt-server " + cmd);
    emit updated();
    control.setProcessChannelMode(QProcess::MergedChannels);
    control.start(program, cmd.split(' '));
}
void Backend::resolvePeers(const QVariantMap &data) {
    const auto now = QDateTime::currentSecsSinceEpoch();
    // Check even when the idle snapshot stays unchanged. Retry negative results
    // and refresh names when a DHCP lease changes hands.
    const auto rows = data.value("clients").toList() + data.value("requests").toList();
    for (const auto &row : rows) {
        const auto ip = row.toMap().value("peer").toString();
        const QHostAddress address(ip);
        if (address.isNull() || lookupAfter.value(ip) > now)
            continue;
        lookupAfter[ip] = now + 60;
        QHostInfo::lookupHost(ip, this, [this, ip](const QHostInfo &result) {
            QString name = result.hostName();
            if (result.error() != QHostInfo::NoError || !QHostAddress(name).isNull())
                name.clear();
            lookupAfter[ip] = QDateTime::currentSecsSinceEpoch() + (name.isEmpty() ? 60 : 300);
            if (hostNames.value(ip).toString() != name) {
                hostNames[ip] = name;
                emit namesChanged();
            }
        });
    }
}
void Backend::setActivity(const QVariantMap &data) {
    resolvePeers(data);
    if (activity != data) {
        activity = data;
        emit activityChanged();
    }
}
void Backend::readActivity() {
    if (request)
        return;
    const auto since = stats.value("since");
    const auto port = stats.value("port").toInt();
    QNetworkRequest get(QUrl(QString("http://127.0.0.1:%1/desk/activity").arg(port)));
    get.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    get.setTransferTimeout(1800);
    request = network.get(get);
    connect(request, &QNetworkReply::finished, this, [this, since, port] {
        auto *reply = request;
        request = nullptr;
        reply->deleteLater();
        if (!sample.isActive() || since != stats.value("since") || port != stats.value("port").toInt())
            return;
        QJsonObject data;
        if (!reply->error() && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200)
            data = QJsonDocument::fromJson(reply->readAll()).object();
        setActivity(data.toVariantMap());
    });
}
void Backend::append(QString text, qint64 when) {
    auto dt = when ? QDateTime::fromMSecsSinceEpoch(when) : QDateTime::currentDateTime();
    emit line(dt.toString("HH:mm:ss"), text);
}
void Backend::fail(QString msg) {
    error = msg;
    append(msg);
    emit updated();
}
void Backend::copy(QString value) { QGuiApplication::clipboard()->setText(value); }
void Backend::browse(bool chat) {
    int port = stats.value("port", saved.value("port")).toInt();
    auto url = chat ? QUrl(QString("http://127.0.0.1:%1/").arg(port))
                    : QUrl::fromLocalFile(QDir::homePath() + "/.local/share/basalt/models");
    if (!QDesktopServices::openUrl(url))
        fail(tr("Could not open %1").arg(url.toString()));
}
