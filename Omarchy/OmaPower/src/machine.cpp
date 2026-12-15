#include "machine.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSaveFile>
#include <QSysInfo>
#include <unistd.h>
#include <memory>

namespace Machine {

namespace {

QString readText(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(file.readAll()).trimmed();
}

QString sysfs() {
    return qEnvironmentVariable("OMAPOWER_SYSFS", "/sys/class");
}

QString configHome() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
}

QJsonObject readJson(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

// The system bus is absent in tests and containers; every answer then falls
// back to what sysfs says, or to "no".
QDBusInterface *systemInterface(const QString &service, const QString &path, const QString &interface) {
    if (qEnvironmentVariableIsSet("OMAPOWER_NO_DBUS")) return nullptr;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) return nullptr;
    auto *iface = new QDBusInterface(service, path, interface, bus);
    if (!iface->isValid()) {
        delete iface;
        return nullptr;
    }
    iface->setTimeout(1500);
    return iface;
}

QString logindAnswer(const char *method) {
    std::unique_ptr<QDBusInterface> login(systemInterface(
        "org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager"));
    if (!login) return {};
    QDBusReply<QString> reply = login->call(QString::fromLatin1(method));
    return reply.isValid() ? reply.value() : QString();
}

}  // namespace

Info probe() {
    Info info;
    // OMAPOWER_HOSTNAME stands in for the real name in screenshots.
    info.hostname = qEnvironmentVariable("OMAPOWER_HOSTNAME", QSysInfo::machineHostName());

    // A battery of the system, not of a mouse or a headset: those report
    // scope "Device".
    bool mainsOnline = false;
    bool sawMains = false;
    const QDir supplies(sysfs() + "/power_supply");
    for (const QString &name : supplies.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString dir = supplies.filePath(name);
        const QString type = readText(dir + "/type");
        if (type == "Battery" && readText(dir + "/scope") != "Device") {
            info.hasBattery = true;
            bool ok = false;
            const int capacity = readText(dir + "/capacity").toInt(&ok);
            if (ok) info.batteryPercent = capacity;
        } else if (type == "Mains" || type == "USB" || type == "USB_C") {
            sawMains = sawMains || type == "Mains";
            if (readText(dir + "/online") == "1") mainsOnline = true;
        }
    }

    // The same chassis types omarchy-hw-laptop counts as a laptop.
    static const QStringList laptopChassis{"8", "9", "10", "14", "30", "31", "32"};
    const QString chassis = readText(qEnvironmentVariable("OMAPOWER_DMI", "/sys/class/dmi/id") + "/chassis_type");
    info.laptop = laptopChassis.contains(chassis) || info.hasBattery;

    // UPower is what Omarchy's own power profile switching listens to, so it
    // decides; sysfs answers when UPower isn't there.
    info.onBattery = info.hasBattery && sawMains && !mainsOnline;
    std::unique_ptr<QDBusInterface> upower(systemInterface(
        "org.freedesktop.UPower", "/org/freedesktop/UPower", "org.freedesktop.UPower"));
    if (upower) {
        const QVariant onBattery = upower->property("OnBattery");
        if (onBattery.isValid()) info.onBattery = onBattery.toBool();
    }

    info.canHibernate = logindAnswer("CanHibernate") == "yes";
    info.canSuspendThenHibernate = logindAnswer("CanSuspendThenHibernate") == "yes";
    return info;
}

QString pluginsDir() {
    return configHome() + "/omarchy/plugins";
}

QString servicePluginDir() {
    return pluginsDir() + "/omapower.idle";
}

QString shellConfigPath() {
    return configHome() + "/omarchy/shell.json";
}

QString hyprBindingsPath() {
    return configHome() + "/hypr/bindings.lua";
}

QString powerProfileStateDir() {
    const QString overrideDir = qEnvironmentVariable("OMARCHY_POWERPROFILES_STATE_DIR");
    if (!overrideDir.isEmpty()) return overrideDir;
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/omarchy/powerprofiles";
}

bool serviceInstalled() {
    return QFile::exists(servicePluginDir() + "/manifest.json") && QFile::exists(servicePluginDir() + "/Service.qml");
}

namespace {

bool pluginListed(const QString &id) {
    for (const QJsonValue &value : readJson(shellConfigPath()).value("plugins").toArray()) {
        const QJsonObject entry = value.toObject();
        if (entry.value("id").toString() == id)
            return !entry.contains("enabled") || entry.value("enabled").toBool();
    }
    return false;
}

}  // namespace

bool serviceEnabled() {
    return serviceInstalled() && pluginListed("omapower.idle");
}

QString lockCloneDir() {
    const QDir plugins(pluginsDir());
    for (const QString &name : plugins.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QJsonObject manifest = readJson(plugins.filePath(name) + "/manifest.json");
        if (manifest.value("omarchy").toObject().value("clonedFrom").toString() != "omarchy.lock") continue;
        if (pluginListed(manifest.value("id").toString())) return plugins.filePath(name);
    }
    return {};
}

int lockScreenDisplayOffSeconds() {
    const QString dir = lockCloneDir();
    if (dir.isEmpty()) return 5;
    static const QRegularExpression idleMs("readonly property int idleMs: (\\d+)");
    const auto match = idleMs.match(readText(dir + "/Service.qml"));
    if (!match.hasMatch()) return 5;
    const long ms = match.captured(1).toLong();
    // The longest a lock screen waits is a day; more than that is "never".
    return ms >= long(PowerConfig::kMaxSeconds) * 1000 ? 0 : int(ms / 1000);
}

QString logindDropInPath() {
    return qEnvironmentVariable("OMAPOWER_LOGIND_DROPIN", "/etc/systemd/logind.conf.d/90-omapower.conf");
}

QJsonObject logindLid() {
    // systemd's order: the main file, then every drop-in by file name, a name
    // in /etc hiding the same name in /run and /usr/lib.
    const QStringList dirs = qEnvironmentVariable(
        "OMAPOWER_LOGIND_DIRS", "/usr/lib/systemd/logind.conf.d:/run/systemd/logind.conf.d:/etc/systemd/logind.conf.d")
        .split(':', Qt::SkipEmptyParts);
    QMap<QString, QString> dropIns;
    for (const QString &dir : dirs) {
        for (const QFileInfo &file : QDir(dir).entryInfoList({"*.conf"}, QDir::Files))
            dropIns[file.fileName()] = file.filePath();
    }
    QStringList files{qEnvironmentVariable("OMAPOWER_LOGIND_MAIN", "/etc/systemd/logind.conf")};
    files += dropIns.values();

    QString lid = "suspend";
    QString external;
    for (const QString &path : files) {
        for (const QString &raw : readText(path).split('\n')) {
            const QString line = raw.trimmed();
            if (line.startsWith('#') || line.startsWith(';')) continue;
            const int eq = line.indexOf('=');
            if (eq < 0) continue;
            const QString key = line.left(eq).trimmed();
            const QString value = line.mid(eq + 1).trimmed();
            if (key == "HandleLidSwitch") lid = value;
            else if (key == "HandleLidSwitchExternalPower") external = value;
        }
    }
    // Unset, the external-power setting follows HandleLidSwitch.
    return QJsonObject{{"battery", lid}, {"ac", external.isEmpty() ? lid : external}};
}

bool powerButtonBindingInstalled() {
    return readText(hyprBindingsPath()).contains("-- >>> OmaPower power button >>>");
}

QString shellIdentity() {
    const QDir proc(qEnvironmentVariable("OMAPOWER_PROC", "/proc"));
    const uint uid = ::getuid();
    for (const QString &pid : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool numeric = false;
        pid.toLongLong(&numeric);
        if (!numeric) continue;
        const QString dir = proc.filePath(pid);
        if (QFileInfo(dir).ownerId() != uid) continue;
        QFile cmdline(dir + "/cmdline");
        if (!cmdline.open(QIODevice::ReadOnly)) continue;
        const QList<QByteArray> args = cmdline.readAll().split('\0');
        if (args.isEmpty()) continue;
        const QString program = QFileInfo(QString::fromLocal8Bit(args.first())).fileName();
        if (program != "quickshell" && program != "qs") continue;
        // Omarchy runs `quickshell -n -p <omarchy>/shell`.
        bool omarchy = false;
        for (const QByteArray &arg : args) {
            const QString path = QString::fromLocal8Bit(arg);
            if (path.endsWith("/shell") || path.endsWith("/shell/")) omarchy = true;
        }
        if (!omarchy) continue;
        // Field 22 of stat is the start time; the command name before it may
        // hold spaces, so fields count from after its closing parenthesis.
        const QString stat = readText(dir + "/stat");
        const QStringList fields = stat.mid(stat.lastIndexOf(')') + 2).split(' ', Qt::SkipEmptyParts);
        if (fields.size() < 20) continue;
        return pid + ":" + fields.at(19);
    }
    return {};
}

QString restartMarkerPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/omapower/restart-pending";
}

bool shellRestartPending() {
    const QString marker = readText(restartMarkerPath());
    if (marker.isEmpty()) return false;
    if (marker == shellIdentity()) return true;
    // The shell it was waiting for has restarted since: it's done.
    QFile::remove(restartMarkerPath());
    return false;
}

QString markShellRestartPending() {
    const QString shell = shellIdentity();
    // No shell running: the next one loads everything as it starts.
    if (shell.isEmpty()) return {};
    QDir().mkpath(QFileInfo(restartMarkerPath()).absolutePath());
    QSaveFile file(restartMarkerPath());
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) return file.errorString();
    file.write(shell.toUtf8() + "\n");
    return file.commit() ? QString() : file.errorString();
}

QJsonObject shellIdle() {
    return readJson(shellConfigPath()).value("idle").toObject();
}

QJsonObject initialConfig(const Info &info) {
    QJsonObject config = PowerConfig::defaults(info.kind());
    const QJsonObject idle = shellIdle();
    QJsonArray plans = config.value("plans").toArray();
    QJsonObject balanced = plans[0].toObject();
    QJsonObject ac = balanced.value("ac").toObject();
    if (idle.value("screensaver").isDouble()) ac["screensaver"] = idle.value("screensaver").toInt();
    if (idle.value("lock").isDouble()) ac["lock"] = idle.value("lock").toInt();
    // Omarchy's own power profile choice per source: what it remembered, or
    // its default (performance plugged in, balanced on battery).
    const QString acMode = readText(powerProfileStateDir() + "/ac");
    const QString batteryMode = readText(powerProfileStateDir() + "/battery");
    ac["powerMode"] = acMode.isEmpty() ? QStringLiteral("performance") : acMode;
    QJsonObject battery = balanced.value("battery").toObject();
    battery["powerMode"] = batteryMode.isEmpty() ? QStringLiteral("balanced") : batteryMode;
    balanced["battery"] = battery;
    balanced["ac"] = ac;
    plans[0] = balanced;
    config["plans"] = plans;
    config["lockScreen"] = QJsonObject{{"displayOff", lockScreenDisplayOffSeconds()}};
    return PowerConfig::normalize(config, info.kind());
}

}  // namespace Machine
