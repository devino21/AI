#include "stores.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <fcntl.h>
#include <unistd.h>

namespace {
constexpr auto tr = [](const char *s) { return QCoreApplication::translate("Browsers", s); };

// Chromium holds a POSIX lock on the profile’s ServerCertificate database.
// F_GETLK asks the kernel who would prevent an exclusive write. It acquires
// no lock, reads no certificate data, and ignores stale singleton files.
int profileLock(const QString &path) {
    if (!QFileInfo(path).isFile())
        return Target::ProbeFailed;
    const int fd = open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return Target::ProbeFailed;
    struct flock lock{};
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    lock.l_len = 0;
    const int rc = fcntl(fd, F_GETLK, &lock);
    close(fd);
    if (rc == -1)
        return Target::ProbeFailed;
    if (lock.l_type == F_UNLCK)
        return 0;
    return lock.l_pid > 0 ? lock.l_pid : Target::UnknownOwner;
}

struct Browser {
    QString id, name, icon, folder;
    QStringList commands;
};

// Only known native profile layouts can ever become writable. Desktop files
// provide display names and icons, never an executable or a database to open.
const QList<Browser> browsers{
    {"brave","Brave","brave-desktop","BraveSoftware/Brave-Browser",{"brave","brave-browser","brave-browser-stable"}},
    {"chromium","Chromium","chromium","chromium",{"chromium","chromium-browser","ungoogled-chromium"}},
    {"chrome","Google Chrome","google-chrome","google-chrome",{"google-chrome-stable","google-chrome"}},
    {"edge","Microsoft Edge","microsoft-edge","microsoft-edge",{"microsoft-edge-stable","microsoft-edge"}},
    {"opera","Opera","opera","opera",{"opera","opera-stable"}},
    {"vivaldi","Vivaldi","vivaldi","vivaldi",{"vivaldi-stable","vivaldi"}},
    {"firefox","Firefox","firefox","",{"firefox","firefox-esr"}},
    {"zen","Zen Browser","zen-browser","",{"zen-browser","zen","zen-bin"}},
    {"ladybird","Ladybird","org.ladybird.Ladybird","",{"ladybird","Ladybird"}},
    {"librewolf","LibreWolf","librewolf","",{"librewolf"}},
    {"floorp","Floorp","floorp","",{"floorp"}},
    {"waterfox","Waterfox","waterfox","",{"waterfox"}},
    {"tor-browser","Tor Browser","torbrowser-launcher","",{"torbrowser-launcher"}},
};

QString reasonFor(const QString &id) {
    if (id == "ladybird")
        return tr("Ladybird has no supported per-site trust store.");
    if (id == "firefox" || id == "zen" || id == "librewolf" || id == "floorp" || id == "waterfox")
        return tr("Firefox-based browser. Single-certificate trust is unavailable.");
    return tr("Detected browser. Its trust store is unsupported.");
}

void otherBrowsers(QList<Target> &targets, const QString &home) {
    auto paths = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    paths << home + "/.local/share/flatpak/exports/share/applications"
          << "/var/lib/flatpak/exports/share/applications";
    QSet<QString> seen, names;
    for (const auto &t : targets)
        names.insert(t.name.toCaseFolded());
    const QRegularExpression safeIcon("^[A-Za-z0-9._-]{1,128}$");
    for (const auto &path : paths) {
        for (const auto &file : QDir(path).entryInfoList({"*.desktop"}, QDir::Files | QDir::Readable)) {
            const auto id = file.completeBaseName();
            if (seen.contains(id) || id == "omarchy-browser")
                continue;
            seen.insert(id);
            QFile f(file.absoluteFilePath());
            if (file.size() > 512*1024 || !f.open(QIODevice::ReadOnly))
                continue;
            const auto bytes = f.read(512*1024);
            if (!bytes.contains("WebBrowser"))
                continue;
            QHash<QByteArray,QString> values;
            bool main = false;
            for (const auto &line : bytes.split('\n')) {
                if (line.startsWith('[')) {
                    if (main) break;
                    main = line.trimmed() == "[Desktop Entry]";
                }
                const auto eq = line.indexOf('=');
                if (main && eq > 0)
                    values.insert(line.left(eq), QString::fromUtf8(line.mid(eq+1)).trimmed());
            }
            const auto name = values["Name"].remove(QRegularExpression("[\\p{Cc}\\p{Cf}]")).left(72);
            if (values["Type"] != "Application" || values["NoDisplay"] == "true" || values["Hidden"] == "true"
                || !values["Categories"].split(';').contains("WebBrowser") || name.isEmpty()
                || names.contains(name.toCaseFolded()))
                continue;
            const auto cmd = QProcess::splitCommand(values["Exec"]).value(0);
            if (cmd.isEmpty() || QStandardPaths::findExecutable(cmd).isEmpty())
                continue;
            const auto exe = QFileInfo(cmd).fileName();
            const bool packaged = exe == "flatpak" || values.contains("X-Flatpak");
            if (!packaged && std::any_of(browsers.begin(), browsers.end(), [&](const auto &b) {
                    return b.commands.contains(exe) && names.contains(b.name.toCaseFolded());
                }))
                continue;
            names.insert(name.toCaseFolded());
            const auto icon = safeIcon.match(values["Icon"]).hasMatch() ? values["Icon"] : QString("omacertinstall");
            targets << Target{"desktop-" + id, name, "", icon, "", Target::ProbeFailed, false,
                              packaged ? tr("Sandboxed browser. Profile access is unavailable.") : reasonFor(id)};
        }
    }
}
}

QList<Target> Stores::discover() const {
    QList<Target> targets;
    QStringList names;
    for (const auto &b : browsers) {
        if (std::none_of(b.commands.begin(), b.commands.end(), [](const QString &cmd) {
                return !QStandardPaths::findExecutable(cmd).isEmpty(); }))
            continue;
        if (b.folder.isEmpty()) {
            targets << Target{b.id,b.name,"",b.icon,"",Target::ProbeFailed,false,reasonFor(b.id)};
            continue;
        }
        const QString root = config + "/" + b.folder;
        QStringList profiles;
        for (const auto &folder : QDir(root).entryList({"Default", "Profile *"}, QDir::Dirs | QDir::NoSymLinks, QDir::Name))
            if (QRegularExpression("^(Default|Profile [0-9]+)$").match(folder).hasMatch())
                profiles << folder;
        // Opera has also shipped with the profile at the user-data root.
        const bool direct = b.id == "opera" && profiles.isEmpty() && QFileInfo(root + "/ServerCertificate").isFile();
        if (profiles.isEmpty())
            profiles << "Default";
        names << b.name;
        for (const QString &profile : profiles) {
            const auto id = b.id + (profile == "Default" ? QString() : "-" + profile.section(' ', 1));
            const auto db = (direct ? root : root + "/" + profile) + "/ServerCertificate";
            Target t{id,b.name,profile,b.icon,db,profileLock(db),false};
            if (t.lockPid == 0 && !compatible(db))
                t.reason = tr("Unsupported browser database version. No changes were made.");
            targets << t;
        }
    }
    if (scanDesktop)
        otherBrowsers(targets, home);
    if (!names.isEmpty()) {
        const QString legacy = home + "/.pki/nssdb";
        const QString nss = QDir(legacy).exists() ? legacy : home + "/.local/share/pki/nssdb";
        targets << Target{"shared-nss",tr("Shared NSS store"),names.join(", "),"",nss + "/cert9.db",0,true};
    }
    return targets;
}

// A desktop file or the process's original command line must never supply a
// launch command. Some vendor binaries have a different name from the wrapper.
QString Target::browserLauncher(const QString &executable) const {
    const auto family = id.section('-', 0, 0);
    const bool vendorBinary = (family == "chrome" && executable == "chrome")
        || (family == "edge" && executable == "msedge")
        || (family == "vivaldi" && executable == "vivaldi-bin");
    for (const auto &b : browsers) {
        if (b.id != family || b.folder.isEmpty() || (!vendorBinary && !b.commands.contains(executable)))
            continue;
        for (const auto &cmd : b.commands) {
            const auto path = QStandardPaths::findExecutable(cmd);
            if (!path.isEmpty())
                return path;
        }
    }
    return {};
}
