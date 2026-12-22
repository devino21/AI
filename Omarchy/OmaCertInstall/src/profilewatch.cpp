#include "profilewatch.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <sys/inotify.h>
#include <unistd.h>

ProfileWatch::ProfileWatch() {
    m_debounce.setSingleShot(true);
    connect(&m_debounce, &QTimer::timeout, this, &ProfileWatch::activity);
    connect(&m_notifier, &QSocketNotifier::activated, this, &ProfileWatch::drain);
}

ProfileWatch::~ProfileWatch() {
    m_notifier.setEnabled(false);
    if (m_fd >= 0)
        close(m_fd);
}

void ProfileWatch::follow(const QVariantList &targets, const QString &data) {
    QStringList dirs;
    const auto desktops = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const auto &dir : desktops + QStringList{data, data + "/records"})
        if (QDir(dir).exists())
            dirs << dir;
    for (const auto &target : targets) {
        const auto t = target.toMap();
        if (t.value("shared").toBool() || t.value("database").toString().isEmpty())
            continue;
        QDir profile = QFileInfo(t.value("database").toString()).dir();
        if (profile.exists())
            dirs << profile.absolutePath();
        if (profile.cdUp())
            dirs << profile.absolutePath();
    }
    dirs.removeDuplicates();
    if (m_dirs == dirs && m_fd >= 0)
        return;

    m_notifier.setEnabled(false);
    if (m_fd >= 0)
        close(m_fd);
    m_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_fd < 0)
        return;
    m_dirs.clear();
    for (const auto &dir : dirs) {
        // Watching open or read-only close would react to our own lock probes.
        if (inotify_add_watch(m_fd, QFile::encodeName(dir).constData(),
                              IN_CLOSE_WRITE | IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO) >= 0)
            m_dirs << dir;
    }
    m_notifier.setSocket(m_fd);
    m_notifier.setEnabled(true);
}

void ProfileWatch::drain() {
    alignas(inotify_event) char buffer[16384];
    ssize_t count;
    while ((count = read(m_fd, buffer, sizeof(buffer))) > 0) {
        for (ssize_t offset = 0; offset < count;) {
            const auto *event = reinterpret_cast<const inotify_event *>(buffer + offset);
            offset += sizeof(inotify_event) + event->len;
            if (event->mask & (IN_IGNORED | IN_Q_OVERFLOW)) {
                m_dirs.clear();
                m_debounce.start(120);
                continue;
            }
            if (!event->len)
                continue;
            const QByteArrayView name(event->name);
            if (name.endsWith(".desktop") || name == "checks.json" || name == "alerts.json"
                || (name.endsWith(".json") && name.contains('_')) || name == "SingletonLock" || name == "SingletonSocket" || name == "ServerCertificate"
                || name == "ServerCertificate-journal" || name == "ServerCertificate-wal"
                || ((event->mask & IN_ISDIR) && (name == "Default" || name.startsWith("Profile ")))) {
                // Start-up creates the singleton before opening the database.
                m_debounce.start(event->mask & (IN_CREATE | IN_MOVED_TO) ? 650 : 120);
            }
        }
    }
}
