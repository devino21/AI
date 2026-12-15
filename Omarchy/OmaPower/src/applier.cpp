#include "applier.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <memory>

namespace Applier {

namespace {

const char *kBlockBegin = "-- >>> OmaPower power button >>>";
const char *kBlockEnd = "-- <<< OmaPower power button <<<";

QString readText(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(file.readAll());
}

QString writeText(const QString &path, const QString &text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) return QString("%1: %2").arg(path, file.errorString());
    file.write(text.toUtf8());
    if (!file.commit()) return QString("%1: %2").arg(path, file.errorString());
    return {};
}

// pkexec's dialog shows a reason when one is registered for the exact command
// line just before it runs (Omarchy's polkit agent). Without the agent the
// dialog simply has none.
Step polkitReason(const QStringList &pkexecArgs, const QString &reason) {
    return Step{
        QStringLiteral("Explain the password prompt"),
        {},
        [pkexecArgs, reason]() {
            QProcess::execute("omarchy-shell", {"-q", "omarchy.polkit", "expect", pkexecArgs.join(' '), reason});
            return QString();
        },
    };
}

QString runtimeDir() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    return dir.isEmpty() ? QDir::tempPath() : dir;
}

}  // namespace

QString omapowerProgram() {
    const QString onPath = QStandardPaths::findExecutable("omapower");
    return onPath.isEmpty() ? QCoreApplication::applicationFilePath() : onPath;
}

QStringList powerProfilesCommand() {
    return {"omarchy-powerprofiles-list"};
}

QString logindValue(const QString &lidAction) {
    if (lidAction == "sleep") return "suspend";
    if (lidAction == "hibernate") return "hibernate";
    if (lidAction == "shutdown") return "poweroff";
    return "ignore";
}

QString logindDropIn(const QJsonObject &buttons) {
    return QString(
        "# Written by OmaPower: what closing the lid does, on battery and plugged in.\n"
        "# Change it in OmaPower (Buttons and lid); `omapower uninstall` removes it.\n"
        "# \"ignore\" still locks: Omarchy locks on lid close by itself.\n"
        "[Login]\n"
        "HandleLidSwitch=%1\n"
        "HandleLidSwitchExternalPower=%2\n")
        .arg(logindValue(buttons.value("battery").toObject().value("lid").toString()),
             logindValue(buttons.value("ac").toObject().value("lid").toString()));
}

QStringList powerButtonCommand(const QString &action) {
    if (action == "menu") return {"omarchy-menu", "toggle", "system"};
    if (action == "sleep") return {"systemctl", "suspend"};
    if (action == "hibernate") return {"systemctl", "hibernate"};
    if (action == "shutdown") return {"omarchy", "system", "shutdown"};
    if (action == "lock") return {"omarchy-system-lock"};
    // The key's release would wake the monitors again (Omarchy turns
    // key_press_enables_dpms on), so it waits for the release first.
    if (action == "display-off")
        return {"bash", "-c", "sleep 0.5; hyprctl eval 'hl.dispatch(hl.dsp.dpms({action = \"off\"}))'"};
    return {};
}

QString powerButtonBlock(const QString &program) {
    return QString(
        "%1\n"
        "-- Written by OmaPower: the power key does what OmaPower's settings say\n"
        "-- (the Omarchy power menu unless you change it). `omapower uninstall` removes it.\n"
        "o.rebind(\"XF86PowerOff\", \"Power button\", \"'%2' press power\", { locked = true })\n"
        "%3\n")
        .arg(kBlockBegin, program, kBlockEnd);
}

QString withoutPowerButtonBlock(const QString &bindings) {
    const int begin = bindings.indexOf(kBlockBegin);
    if (begin < 0) return bindings;
    const int end = bindings.indexOf(kBlockEnd, begin);
    if (end < 0) return bindings;
    int stop = end + int(strlen(kBlockEnd));
    if (stop < bindings.size() && bindings[stop] == '\n') ++stop;
    // The blank line written before the block goes with it.
    int start = begin;
    if (start >= 2 && bindings.mid(start - 2, 2) == "\n\n") --start;
    return bindings.left(start) + bindings.mid(stop);
}

QString withPowerButtonBlock(const QString &bindings, const QString &program) {
    QString base = withoutPowerButtonBlock(bindings);
    if (!base.isEmpty() && !base.endsWith('\n')) base += '\n';
    if (!base.isEmpty()) base += '\n';
    return base + powerButtonBlock(program);
}

QString patchedLockService(const QString &source, int seconds) {
    static const QRegularExpression idle("readonly property int idleMs: \\d+");
    static const QRegularExpression resume("readonly property int resumeMs: \\d+");
    if (!idle.match(source).hasMatch() || !resume.match(source).hasMatch()) return {};
    // 0 is "never": a day, which the lock screen's timer still holds.
    const qint64 idleMs = seconds <= 0 ? qint64(PowerConfig::kMaxSeconds) * 1000 : qint64(seconds) * 1000;
    // Waking from sleep, the panel takes seconds to light up; Omarchy waits
    // 15 s there, so the delay after a resume is never shorter than that.
    const qint64 resumeMs = qMax<qint64>(15000, idleMs);
    QString out = source;
    out.replace(idle, QString("readonly property int idleMs: %1").arg(idleMs));
    out.replace(resume, QString("readonly property int resumeMs: %1").arg(resumeMs));
    return out;
}

namespace {

// The last step when something needs a new shell to load.
Step shellRestartStep(bool restartShell) {
    if (restartShell) return Step{"Restart the Omarchy shell", {"omarchy", "restart", "shell"}, {}};
    return Step{"Leave the shell restart for later", {}, []() { return Machine::markShellRestartPending(); }};
}

}  // namespace

bool restartShellWanted(const QJsonObject &config) {
    return config.value("options").toObject().value("restartShell").toBool(true);
}

QList<Step> restartShellNow() {
    return {Step{"Restart the Omarchy shell", {"omarchy", "restart", "shell"}, {}}};
}

QList<Step> changes(const QJsonObject &config, const Machine::Info &info, const QStringList &availableProfiles,
                    bool restartShell) {
    QList<Step> steps;

    // Power mode. Omarchy remembers a profile per power source and switches
    // when the source changes; setting the other source's profile with
    // omarchy-powerprofiles-set would apply it now, so that one is only
    // written to Omarchy's state file.
    if (!availableProfiles.isEmpty()) {
        QStringList sources{"ac"};
        if (info.hasBattery) sources << "battery";
        for (const QString &source : sources) {
            const QJsonObject plan = PowerConfig::plan(config, PowerConfig::effectivePlanId(config, source));
            const QString mode = plan.value(source).toObject().value("powerMode").toString();
            if (!availableProfiles.contains(mode)) continue;
            if (source == info.source()) {
                steps << Step{QString("Set the power mode to %1").arg(mode),
                              {"omarchy-powerprofiles-set", source, mode}, {}};
            } else {
                steps << Step{QString("Remember the %1 power mode for %2").arg(mode, source), {}, [source, mode]() {
                    const QString path = Machine::powerProfileStateDir() + "/" + source;
                    if (readText(path).trimmed() == mode) return QString();
                    return writeText(path, mode + "\n");
                }};
            }
        }
    }

    // The lock screen's delay before the display goes dark.
    const int lockDisplay = config.value("lockScreen").toObject().value("displayOff").toInt(5);
    if (lockDisplay != Machine::lockScreenDisplayOffSeconds()) {
        if (Machine::lockCloneDir().isEmpty())
            steps << Step{"Copy Omarchy's lock screen to change its delay", {"omarchy-plugin-clone", "omarchy.lock"}, {}};
        steps << Step{"Set the lock screen's display delay", {}, [lockDisplay]() {
            const QString dir = Machine::lockCloneDir();
            if (dir.isEmpty()) return QString("No copy of Omarchy's lock screen to change");
            const QString path = dir + "/Service.qml";
            const QString patched = patchedLockService(readText(path), lockDisplay);
            if (patched.isEmpty()) return QString("%1 doesn't have the lock screen's delay where OmaPower expects it").arg(path);
            return writeText(path, patched);
        }, true};
    }

    // The lid, through logind, which only root can configure.
    const QJsonObject buttons = config.value("buttons").toObject();
    if (info.laptop) {
        const QJsonObject wanted{
            {"battery", logindValue(buttons.value("battery").toObject().value("lid").toString())},
            {"ac", logindValue(buttons.value("ac").toObject().value("lid").toString())},
        };
        if (wanted != Machine::logindLid()) {
            const QString temp = runtimeDir() + "/omapower-logind.conf";
            const QString dropIn = Machine::logindDropInPath();
            steps << Step{"Prepare the lid settings", {}, [temp, buttons]() { return writeText(temp, logindDropIn(buttons)); }};
            const QStringList pkexecArgs{
                "/bin/sh", "-c",
                QString("install -D -m 0644 '%1' '%2' && systemctl reload systemd-logind").arg(temp, dropIn)};
            steps << polkitReason(pkexecArgs, "OmaPower needs to change what closing the lid does");
            steps << Step{"Change what closing the lid does (asks for your password)",
                          QStringList{"pkexec"} + pkexecArgs, {}};
        }
    }

    // The power button, once something other than the menu is chosen.
    const bool customPowerButton = buttons.value("ac").toObject().value("power").toString() != "menu"
        || buttons.value("battery").toObject().value("power").toString() != "menu";
    if (customPowerButton && !Machine::powerButtonBindingInstalled()) {
        steps << Step{"Let OmaPower handle the power button", {}, []() {
            const QString path = Machine::hyprBindingsPath();
            return writeText(path, withPowerButtonBlock(readText(path), omapowerProgram()));
        }};
        steps << Step{"Reload Hyprland", {"hyprctl", "reload"}, {}};
    } else if (!customPowerButton && Machine::powerButtonBindingInstalled()) {
        // Back to Omarchy's menu everywhere: the key goes back to Omarchy too.
        steps << Step{"Give the power button back to Omarchy", {}, []() {
            const QString path = Machine::hyprBindingsPath();
            return writeText(path, withoutPowerButtonBlock(readText(path)));
        }};
        steps << Step{"Reload Hyprland", {"hyprctl", "reload"}, {}};
    }

    bool restart = false;
    for (const Step &step : steps) restart = restart || step.restartsShell;
    if (restart) steps << shellRestartStep(restartShell);
    return steps;
}

QString installServiceFiles(bool *changed) {
    static const QStringList files{"manifest.json", "Service.qml", "IdleModel.js", "OmaModel.js", "LICENSE.power-saving"};
    if (changed) *changed = false;
    const QString dir = Machine::servicePluginDir();
    for (const QString &name : files) {
        QFile source(":/plugin/" + name);
        if (!source.open(QIODevice::ReadOnly)) return QString("The OmaPower binary is missing its %1").arg(name);
        const QByteArray content = source.readAll();
        QFile existing(dir + "/" + name);
        if (existing.open(QIODevice::ReadOnly) && existing.readAll() == content) continue;
        existing.close();
        if (const QString error = writeText(dir + "/" + name, QString::fromUtf8(content)); !error.isEmpty()) return error;
        if (changed) *changed = true;
    }
    return {};
}

QList<Step> setup(const Machine::Info &info, bool powerButton, bool restartShell) {
    QList<Step> steps;
    steps << Step{"Add OmaPower to the Setup menu", {}, []() { return menuEntry(true); }};
    const bool wasEnabled = Machine::serviceEnabled();
    auto changed = std::make_shared<bool>(false);

    if (!QFile::exists(PowerConfig::configPath())) {
        steps << Step{"Write the first OmaPower config", {}, [info]() {
            QString error;
            PowerConfig::save(PowerConfig::configPath(), Machine::initialConfig(info), &error);
            return error;
        }};
    }
    steps << Step{"Install the OmaPower idle service", {}, [changed]() { return installServiceFiles(changed.get()); }};
    if (!wasEnabled) {
        steps << Step{"Let the shell find it", {"omarchy-shell", "shell", "rescanPlugins"}, {}};
        steps << Step{"Turn it on in place of Omarchy's idle service", {"omarchy-plugin-enable", "omapower.idle"}, {}};
    } else {
        // An updated service only takes effect after a restart: the shell's
        // hot reload keeps the old compiled QML.
        steps << Step{"Restart the Omarchy shell if the service changed", {}, [changed, restartShell]() {
            if (!*changed) return QString();
            if (!restartShell) return Machine::markShellRestartPending();
            return QProcess::execute("omarchy", {"restart", "shell"}) == 0 ? QString() : QString("omarchy restart shell failed");
        }};
    }
    if (powerButton && !Machine::powerButtonBindingInstalled()) {
        steps << Step{"Let OmaPower handle the power button", {}, []() {
            const QString path = Machine::hyprBindingsPath();
            return writeText(path, withPowerButtonBlock(readText(path), omapowerProgram()));
        }};
        steps << Step{"Reload Hyprland", {"hyprctl", "reload"}, {}};
    }
    return steps;
}

QList<Step> uninstall() {
    QList<Step> steps;
    steps << Step{"Remove the OmaPower menu entry", {}, []() { return menuEntry(false); }};
    if (Machine::serviceInstalled()) {
        steps << Step{"Turn the OmaPower idle service off", {"omarchy-plugin-disable", "omapower.idle"}, {}};
        steps << Step{"Remove it", {}, []() {
            return QDir(Machine::servicePluginDir()).removeRecursively() ? QString() : QString("Couldn't remove %1").arg(Machine::servicePluginDir());
        }};
        steps << Step{"Let the shell bring Omarchy's idle service back", {"omarchy-shell", "shell", "rescanPlugins"}, {}};
    }
    if (Machine::powerButtonBindingInstalled()) {
        steps << Step{"Give the power button back to Omarchy", {}, []() {
            const QString path = Machine::hyprBindingsPath();
            return writeText(path, withoutPowerButtonBlock(readText(path)));
        }};
        steps << Step{"Reload Hyprland", {"hyprctl", "reload"}, {}};
    }
    if (QFile::exists(Machine::logindDropInPath())) {
        const QStringList pkexecArgs{
            "/bin/sh", "-c", QString("rm -f '%1' && systemctl reload systemd-logind").arg(Machine::logindDropInPath())};
        steps << polkitReason(pkexecArgs, "OmaPower is removing its lid settings");
        steps << Step{"Remove OmaPower's lid settings (asks for your password)", QStringList{"pkexec"} + pkexecArgs, {}};
    }
    return steps;
}

}  // namespace Applier

void StepRunner::start(const QList<Step> &steps) {
    m_steps = steps;
    m_errors.clear();
    m_running = true;
    QTimer::singleShot(0, this, &StepRunner::next);
}

QStringList StepRunner::runAndWait(const QList<Step> &steps) {
    QEventLoop loop;
    QStringList errors;
    auto connection = connect(this, &StepRunner::finished, &loop, [&](const QStringList &e) {
        errors = e;
        loop.quit();
    });
    start(steps);
    loop.exec();
    disconnect(connection);
    return errors;
}

void StepRunner::next() {
    if (m_steps.isEmpty()) {
        m_running = false;
        emit finished(m_errors);
        return;
    }
    const Step step = m_steps.takeFirst();
    emit progress(step.label);

    if (step.command.isEmpty()) {
        if (step.action) {
            const QString error = step.action();
            if (!error.isEmpty()) m_errors << QString("%1: %2").arg(step.label, error);
        }
        QTimer::singleShot(0, this, &StepRunner::next);
        return;
    }

    m_process = new QProcess(this);
    m_process->setProgram(step.command.first());
    m_process->setArguments(step.command.mid(1));
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::finished, this, [this, step](int code, QProcess::ExitStatus status) {
        if (status != QProcess::NormalExit || code != 0) {
            QString output = QString::fromUtf8(m_process->readAll()).trimmed();
            // pkexec answers 126 when the password dialog is dismissed.
            if (step.command.first() == "pkexec" && code == 126) output = "the password prompt was dismissed";
            m_errors << QString("%1: %2").arg(step.label, output.isEmpty() ? QString("exited with %1").arg(code) : output.left(400));
        }
        m_process->deleteLater();
        m_process = nullptr;
        next();
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, step](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        m_errors << QString("%1: %2 isn't installed").arg(step.label, step.command.first());
        m_process->deleteLater();
        m_process = nullptr;
        next();
    });
    m_process->start();
}
