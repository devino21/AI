#include "backend.h"

#include "plugin.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

namespace {

const QStringList kPositions = {"bottom", "top", "left", "right"};
const QStringList kVisibilities = {"always", "first-app", "hidden", "off"};
const QStringList kBackgrounds = {"auto", "glassy", "none"};

// A pinned app's name and icon from its desktop entry, for the sample dock.
QVariantMap desktopEntry(const QString &id) {
    const QString path = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id + ".desktop");
    QVariantMap app{{"id", id}, {"name", id}, {"icon", QString()}};
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly)) return app;
    bool inEntry = false;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.startsWith('[')) {
            if (inEntry) break;
            inEntry = line == "[Desktop Entry]";
            continue;
        }
        if (!inEntry) continue;
        if (line.startsWith("Name=")) app["name"] = line.mid(5);
        else if (line.startsWith("Icon=")) app["icon"] = line.mid(5);
    }
    return app;
}

QJsonObject readJson(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

}  // namespace

Backend::Backend(QObject *parent) : QObject(parent) {
    // Settings are written a moment after the last change, so dragging a
    // slider writes the file once rather than on every step.
    m_writeTimer.setSingleShot(true);
    m_writeTimer.setInterval(150);
    connect(&m_writeTimer, &QTimer::timeout, this, &Backend::writeSettings);

    // A file replaced by an atomic save drops off the watcher; reading again
    // re-arms it on the new file, a moment after the burst of events.
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(80);
    connect(&m_reloadTimer, &QTimer::timeout, this, [this] {
        readSettings();
        readShellConfig();
        watch();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reloadTimer, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reloadTimer, qOverload<>(&QTimer::start));

    connect(&m_setup, &Setup::progress, this, [this](const QString &message) {
        m_progress = message;
        emit busyChanged();
    });
    connect(&m_setup, &Setup::finished, this, [this](bool ok, const QString &error) {
        m_progress.clear();
        emit busyChanged();
        if (!ok) setError(error);
        refresh();
    });

    updatePluginFiles();
    readSettings();
    readShellConfig();
    watch();
    queryShell();
    queryMonitors();
}

// An installed dock older than this app is brought up to date as the app
// opens, as a package upgrade of the app would expect. The shell keeps running
// the old one until it restarts, which the window offers.
void Backend::updatePluginFiles() {
    if (Plugin::installed() && !Plugin::current()) {
        if (const QString error = Plugin::install(); !error.isEmpty()) setError(error);
    }
}

void Backend::watch() {
    const QStringList files = {Paths::settingsFile(), Paths::shellConfig()};
    QStringList paths;
    for (const QString &file : files) {
        if (QFileInfo::exists(file)) paths << file;
        // The folder too, so a file that doesn't exist yet is seen arriving.
        QString dir = QFileInfo(file).absolutePath();
        while (!QFileInfo::exists(dir) && dir != "/") dir = QFileInfo(dir).absolutePath();
        paths << dir;
    }
    paths.removeDuplicates();
    const QStringList watched = m_watcher.files() + m_watcher.directories();
    for (const QString &path : paths) {
        if (!watched.contains(path)) m_watcher.addPath(path);
    }
}

void Backend::readSettings() {
    // A change waiting to be written is newer than the file.
    if (m_writeTimer.isActive()) return;
    const QVariantMap next = m_rules.parse(SettingsFile::read());
    if (next == m_settings) return;
    m_settings = next;
    emit settingsChanged();
}

void Backend::readShellConfig() {
    const QJsonObject config = Plugin::readShellConfig();
    const QJsonObject dock = config.value("dock").toObject();
    const QJsonObject defaults = readJson(qEnvironmentVariable("OMARCHY_PATH", "/usr/share/omarchy") + "/config/omarchy/shell.json")
                                     .value("dock").toObject();

    const QString position = dock.value("position").toString(defaults.value("position").toString("bottom"));
    // A shell.json from before the visibility setting said autohide.
    QString visibility = dock.value("visibility").toString();
    if (!kVisibilities.contains(visibility)) visibility = dock.value("autohide").toBool() ? "hidden" : "first-app";
    const QString background = dock.value("background").toString(defaults.value("background").toString("auto"));
    const QJsonArray pins = dock.contains("pinned") ? dock.value("pinned").toArray() : defaults.value("pinned").toArray();

    QVariantList apps;
    for (const QJsonValue &pin : pins) {
        QString id = pin.toString();
        if (id.endsWith(".desktop")) id.chop(8);
        if (!id.isEmpty()) apps << desktopEntry(id);
    }

    const QJsonObject bar = config.value("bar").toObject();
    const QString barEdge = bar.value("hidden").toBool() ? QString() : bar.value("position").toString("top");

    const bool wasInstalled = m_installed, wasEnabled = m_enabled;
    m_installed = Plugin::installed();
    m_enabled = Plugin::enabled(config);

    const bool dockChange = position != m_position || visibility != m_visibility || background != m_background
                            || apps != m_previewApps || barEdge != m_barEdge;
    m_position = kPositions.contains(position) ? position : "bottom";
    m_visibility = visibility;
    m_background = kBackgrounds.contains(background) ? background : "auto";
    m_previewApps = apps;
    m_barEdge = barEdge;
    if (dockChange) emit dockChanged();
    if (wasInstalled != m_installed || wasEnabled != m_enabled) {
        emit statusChanged();
        queryShell();
    }
}

void Backend::writeSettings() {
    if (const QString error = SettingsFile::write(m_settings); !error.isEmpty())
        setError(tr("Could not save the settings: %1").arg(error));
    watch();
}

void Backend::flush() {
    if (!m_writeTimer.isActive()) return;
    m_writeTimer.stop();
    writeSettings();
}

void Backend::set(const QString &key, const QVariant &value) {
    if (!m_settings.contains(key)) return;
    QVariantMap next = m_settings;
    next[key] = value;
    next = m_rules.normalize(next);
    if (next == m_settings) return;
    m_settings = next;
    emit settingsChanged();
    m_writeTimer.start();
}

void Backend::resetDefaults() {
    const QVariantMap defaults = m_rules.defaults();
    if (defaults == m_settings) return;
    m_settings = defaults;
    emit settingsChanged();
    m_writeTimer.start();
}

void Backend::setDock(const QString &key, const QString &value) {
    const QStringList allowed = key == "position" ? kPositions
                                : key == "visibility" ? kVisibilities
                                : key == "background" ? kBackgrounds
                                                      : QStringList();
    if (!allowed.contains(value)) return;
    QString *field = key == "position" ? &m_position : key == "visibility" ? &m_visibility : &m_background;
    if (*field == value) return;
    // Shown at once; the saved value comes back through shell.json.
    *field = value;
    emit dockChanged();
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(process->readAll()).trimmed();
        process->deleteLater();
        if (status != QProcess::NormalExit || code != 0) {
            setError(output.isEmpty() ? tr("Omarchy could not change the dock") : output);
            readShellConfig();
        }
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        process->deleteLater();
        setError(tr("%1 is not installed").arg("omarchy-dock"));
        readShellConfig();
    });
    process->start("omarchy-dock", {key, value});
}

bool Backend::restartNeeded() const {
    if (!m_statusKnown || !m_enabled || busy()) return false;
    return !m_running || m_runningVersion != m_rules.release();
}

void Backend::start(Setup::Action action) {
    if (m_setup.running()) return;
    dismissError();
    m_setup.run(action);
    emit busyChanged();
    emit statusChanged();
}

void Backend::turnOn() { start(Setup::Action::TurnOn); }
void Backend::turnOff() { start(Setup::Action::TurnOff); }
void Backend::restartShell() { start(Setup::Action::RestartShell); }

void Backend::setError(const QString &error) {
    if (m_error == error) return;
    m_error = error;
    emit errorChanged();
}

void Backend::dismissError() { setError({}); }

void Backend::refresh() {
    readSettings();
    readShellConfig();
    watch();
    queryShell();
    queryMonitors();
}

// Which dock the running shell has: OmaWinDock answers its status call with
// its release; Omarchy's own dock has no such call.
void Backend::queryShell() {
    const int query = ++m_queries;
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process, query](int code, QProcess::ExitStatus status) {
        const QJsonObject reply = QJsonDocument::fromJson(process->readAllStandardOutput()).object();
        process->deleteLater();
        if (query != m_queries) return;
        const bool running = status == QProcess::NormalExit && code == 0 && reply.value("dock").toString() == "omawindock";
        const QString version = running ? reply.value("version").toString() : QString();
        if (m_statusKnown && running == m_running && version == m_runningVersion) return;
        m_statusKnown = true;
        m_running = running;
        m_runningVersion = version;
        emit statusChanged();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, query](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        process->deleteLater();
        if (query != m_queries) return;
        m_statusKnown = true;
        m_running = false;
        m_runningVersion.clear();
        emit statusChanged();
    });
    process->start("omarchy-shell", {"omarchy.dock", "status"});
}

void Backend::queryMonitors() {
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus status) {
        const QJsonArray list = QJsonDocument::fromJson(process->readAllStandardOutput()).array();
        process->deleteLater();
        if (status != QProcess::NormalExit || code != 0) return;
        QStringList names;
        for (const QJsonValue &monitor : list) {
            const QString name = monitor.toObject().value("name").toString();
            if (!name.isEmpty()) names << name;
        }
        names.sort();
        if (names == m_monitors) return;
        m_monitors = names;
        emit monitorsChanged();
    });
    connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) process->deleteLater();
    });
    process->start("hyprctl", {"monitors", "-j"});
}
