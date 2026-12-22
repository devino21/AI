#include "restart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QScopeGuard>
#include <csignal>
#include <poll.h>
#include <sys/pidfd.h>
#include <unistd.h>

namespace {
constexpr auto tr = [](const char *s) { return QCoreApplication::translate("Restart", s); };
}

Restart Restart::stop(const Stores &stores, const Prewarm &prewarm, const QVariantMap &reviewed) {
    const auto id = reviewed.value("id").toString();
    const int pid = reviewed.value("lockPid").toInt();
    const auto changed = tr("The browser status changed. Refresh the list and try again.");
    const auto manual = tr("Could not verify the browser process. Quit it manually and try again.");
    if (pid <= 1 || reviewed.value("shared").toBool())
        throw Problem{manual};

    // Pin the process before rechecking its lock. A recycled PID must never
    // cause us to signal a different process.
    const int fd = pidfd_open(pid, 0);
    if (fd < 0)
        throw Problem{changed};
    const auto guard = qScopeGuard([fd] { close(fd); });
    const auto t = stores.target(id);
    if (!t.ready() || t.shared || t.lockPid != pid || t.database != reviewed.value("database").toString())
        throw Problem{changed};

    const auto proc = QString("/proc/%1").arg(pid);
    const auto exe = QFileInfo(proc + "/exe").symLinkTarget();
    const auto launcher = t.browserLauncher(QFileInfo(exe).fileName());
    QDir root = QFileInfo(t.database).dir();
    QStringList args;
    if (root.dirName() == t.profile) {
        if (!root.cdUp())
            throw Problem{manual};
        args << "--profile-directory=" + t.profile;
    }
    const auto singleton = QFileInfo(root.filePath("SingletonLock")).symLinkTarget();
    if (QFileInfo(proc).ownerId() != getuid() || launcher.isEmpty()
        || !singleton.endsWith("-" + QString::number(pid)))
        throw Problem{manual};

    if (reviewed.value("prewarmed").toBool()) {
        prewarm.pause(stores, id, pid);
    } else {
        // Only the reviewed owner. No name-based kill, forced exit or
        // command-line replay (which could reopen private URLs).
        if (pidfd_send_signal(fd, SIGTERM, nullptr, 0) != 0)
            throw Problem{changed};
    }
    pollfd wait{fd, POLLIN, 0};
    if (poll(&wait, 1, 10000) <= 0 || !(wait.revents & POLLIN))
        throw Problem{tr("Could not confirm that the browser quit. Refresh to check again.")};
    return {t.name, launcher, args};
}

bool Restart::reopen() const {
    QProcess browser;
    browser.setProgram(launcher);
    browser.setArguments(arguments);
    browser.setStandardOutputFile(QProcess::nullDevice());
    browser.setStandardErrorFile(QProcess::nullDevice());
    return browser.startDetached();
}
