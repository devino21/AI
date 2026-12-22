#include "prewarm.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

namespace {
const QString unit = "omarchy-browser-prewarm.service";
constexpr auto tr = [](const char *s) { return QCoreApplication::translate("Prewarm", s); };

QByteArray command(const QString &exe, const QStringList &args, int timeout = 1500) {
    QProcess p;
    p.start(exe, args);
    p.closeWriteChannel();
    if (!p.waitForFinished(timeout)) {
        if (p.state() != QProcess::NotRunning) {
            p.kill();
            p.waitForFinished(1000);
        }
        return {};
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
        return {};
    auto result = p.readAllStandardOutput();
    return result.isEmpty() ? QByteArray("") : result;
}

bool hasWindow(const QString &hyprctl, int owner) {
    const auto clients = QJsonDocument::fromJson(command(hyprctl, {"-j", "clients"}));
    if (!clients.isArray())
        throw Problem{tr("Could not check for open windows. The browser is still running.")};
    for (const auto &client : clients.array()) {
        int pid = client.toObject().value("pid").toInt(-1);
        if (pid < 1)
            throw Problem{tr("Could not check for open windows. The browser is still running.")};
        // Web apps and browser dialogs can also belong to child processes.
        while (pid > 1) {
            if (pid == owner)
                return true;
            QFile status(QString("/proc/%1/status").arg(pid));
            if (!status.open(QIODevice::ReadOnly))
                throw Problem{tr("Could not check for open windows. The browser is still running.")};
            int parent = -1;
            for (const auto &line : status.readAll().split('\n'))
                if (line.startsWith("PPid:"))
                    parent = line.mid(5).trimmed().toInt();
            if (parent < 0 || parent == pid)
                throw Problem{tr("Could not check for open windows. The browser is still running.")};
            pid = parent;
        }
    }
    return false;
}
}

int Prewarm::owner() const {
    const auto pid = command(systemctl, {"--user", "show", unit, "--property=MainPID", "--value"});
    return pid.trimmed().toInt();
}

int Prewarm::backgroundOwner() const {
    // A browser launched by the service can also have active windows.
    // Only describe it as a background process after checking Hyprland.
    const int pid = owner();
    try {
        return pid > 1 && !hasWindow(hyprctl, pid) ? pid : 0;
    } catch (const Problem &) {
        return 0;
    }
}

void Prewarm::pause(const Stores &stores, const QString &id, int expectedPid) const {
    const auto changed = tr("The browser status changed. Refresh the list and try again.");
    if (expectedPid <= 1 || stores.target(id).lockPid != expectedPid || owner() != expectedPid)
        throw Problem{changed};
    if (hasWindow(hyprctl, expectedPid))
        throw Problem{tr("Close this browser’s windows and web apps first, then refresh.")};
    if (owner() != expectedPid || stores.target(id).lockPid != expectedPid)
        throw Problem{changed};
    // The unit's ExecStop handles shutdown. Never signal a PID directly,
    // disable the service, or restart unrelated browsers.
    if (command(systemctl, {"--user", "stop", unit}, 7000).isNull() || stores.target(id).running())
        throw Problem{tr("Could not confirm that the browser quit. Refresh to check again.")};
}
