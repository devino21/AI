#include "cli.h"

#include "plugin.h"
#include "rules.h"
#include "setup.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTextStream>

namespace {

QTextStream &out() {
    static QTextStream stream(stdout);
    return stream;
}

QTextStream &err() {
    static QTextStream stream(stderr);
    return stream;
}

int fail(const QString &message) {
    err() << "omawindock: " << message << Qt::endl;
    return 1;
}

const char *kUsage =
    "Usage: omawindock [command]\n"
    "\n"
    "A Windows 11 style dock for Omarchy: a blue line under open apps, live\n"
    "window previews on hover, and the taskbar's settings.\n"
    "\n"
    "  omawindock                  open the settings window\n"
    "  omawindock on               use OmaWinDock in place of Omarchy's dock\n"
    "  omawindock off              go back to Omarchy's dock\n"
    "  omawindock status [--json]  which dock runs, and how OmaWinDock is installed\n"
    "  omawindock get [key]        print the settings, or one of them\n"
    "  omawindock set <key> <value>\n"
    "                              change a setting; the dock follows at once\n"
    "  omawindock reset            put every setting back to its default\n"
    "  omawindock restart-shell    restart the Omarchy shell, to load a newer dock\n"
    "  omawindock menu install|remove\n"
    "                              add or remove Setup > OmaWinDock in the Omarchy menu\n"
    "  omawindock uninstall        go back to Omarchy's dock and remove OmaWinDock's\n"
    "                              plugin and menu entry (the settings are kept)\n"
    "  omawindock --version\n"
    "\n"
    "Settings (omawindock get shows their values):\n"
    "  alignment center|start      iconSize 24-64           showAppsButton true|false\n"
    "  indicatorColor blue|accent|custom                    customColor #RRGGBB\n"
    "  dimUnfocused true|false\n"
    "  hoverEffect highlight|grow|grow-large|magnify|lift|none\n"
    "  shelfStyle glass|solid|tinted                        shelfOpacity 30-100 (%)\n"
    "  urgentColor #RRGGBB, or \"\" for the theme's\n"
    "  previews true|false         previewSize small|medium|large\n"
    "  previewDelay 0-1500 (ms)    flashUrgent true|false   clickToMinimize true|false\n"
    "  displays all|focused|<monitor name>\n"
    "Position, visibility and background are Omarchy's dock settings: omarchy dock --help\n";

// A value as typed: true and false, whole numbers, or text.
QVariant parseValue(const QString &text) {
    const QString lower = text.trimmed().toLower();
    if (lower == "true" || lower == "on" || lower == "yes") return true;
    if (lower == "false" || lower == "off" || lower == "no") return false;
    static const QRegularExpression integer("^-?[0-9]+$");
    if (integer.match(lower).hasMatch()) return text.toInt();
    return text.trimmed();
}

QString show(const QVariant &value) {
    if (value.typeId() == QMetaType::Bool) return value.toBool() ? "true" : "false";
    if (value.typeId() == QMetaType::Double && value.toDouble() == qRound(value.toDouble()))
        return QString::number(qRound(value.toDouble()));
    return value.toString();
}

// Runs a setup action to the end, printing its steps.
int runSetup(Setup::Action action) {
    Setup setup;
    QEventLoop loop;
    bool ok = false;
    QString error;
    QObject::connect(&setup, &Setup::progress, [](const QString &message) { out() << message << "…" << Qt::endl; });
    QObject::connect(&setup, &Setup::finished, &loop, [&](bool success, const QString &message) {
        ok = success;
        error = message;
        loop.quit();
    });
    setup.run(action);
    if (setup.running()) loop.exec();
    return ok ? 0 : fail(error);
}

// The dock the shell runs, from OmaWinDock's own status call.
QJsonObject shellStatus() {
    QProcess process;
    process.start("omarchy-shell", {"omarchy.dock", "status"});
    if (!process.waitForFinished(3000) || process.exitCode() != 0) return {};
    return QJsonDocument::fromJson(process.readAllStandardOutput()).object();
}

}  // namespace

namespace Cli {

bool wantsWindow(const QStringList &args) {
    return args.isEmpty() || args.first() == "open";
}

int run(const QStringList &args) {
    const QString command = args.value(0);
    const QStringList rest = args.mid(1);
    Rules rules;
    if (!rules.valid()) return fail("the dock's settings rules are missing from this build");

    if (command == "-h" || command == "--help" || command == "help") {
        out() << kUsage;
        return 0;
    }
    if (command == "-v" || command == "--version") {
        out() << "omawindock " << rules.release() << Qt::endl;
        return 0;
    }
    if (command == "on" || command == "enable" || command == "setup") {
        if (!rest.isEmpty()) return fail("usage: omawindock on");
        const int code = runSetup(Setup::Action::TurnOn);
        if (code == 0) out() << "OmaWinDock is the dock." << Qt::endl;
        return code;
    }
    if (command == "off" || command == "disable") {
        if (!rest.isEmpty()) return fail("usage: omawindock off");
        const int code = runSetup(Setup::Action::TurnOff);
        if (code == 0) out() << "Omarchy's dock is back." << Qt::endl;
        return code;
    }
    if (command == "uninstall") {
        const int code = runSetup(Setup::Action::Uninstall);
        if (code == 0) out() << "OmaWinDock is removed; its settings are kept in " << Paths::settingsFile() << Qt::endl;
        return code;
    }
    if (command == "restart-shell") return runSetup(Setup::Action::RestartShell);

    if (command == "status") {
        const bool json = rest.contains("--json");
        const QJsonObject config = Plugin::readShellConfig();
        const QJsonObject running = shellStatus();
        const bool ours = running.value("dock").toString() == "omawindock";
        QJsonObject status{
            {"version", rules.release()},
            {"installed", Plugin::installed()},
            {"current", Plugin::current()},
            {"enabled", Plugin::enabled(config)},
            {"running", ours},
            {"runningVersion", ours ? running.value("version").toString() : QString()},
            {"menuEntry", Plugin::menuEntryInstalled()},
            {"settings", QJsonObject::fromVariantMap(rules.parse(SettingsFile::read()))},
        };
        if (ours) status["screens"] = running.value("screens");
        if (json) {
            out() << QJsonDocument(status).toJson(QJsonDocument::Indented);
            return 0;
        }
        out() << "OmaWinDock " << rules.release() << Qt::endl;
        out() << "  dock plugin:  "
              << (!status["installed"].toBool() ? "not installed (run: omawindock on)"
                  : status["current"].toBool()  ? "installed"
                                                : "installed, out of date (run: omawindock on)")
              << Qt::endl;
        out() << "  in use:       " << (status["enabled"].toBool() ? "yes" : "no, Omarchy's dock is") << Qt::endl;
        out() << "  shell runs:   "
              << (ours ? "OmaWinDock " + status["runningVersion"].toString() : QStringLiteral("Omarchy's dock"))
              << Qt::endl;
        out() << "  Setup menu:   " << (status["menuEntry"].toBool() ? "yes" : "no") << Qt::endl;
        return 0;
    }

    if (command == "get") {
        const QVariantMap settings = rules.parse(SettingsFile::read());
        if (rest.isEmpty()) {
            out() << QJsonDocument(QJsonObject::fromVariantMap(settings)).toJson(QJsonDocument::Indented);
            return 0;
        }
        if (!settings.contains(rest.first())) return fail("no setting named " + rest.first());
        out() << show(settings.value(rest.first())) << Qt::endl;
        return 0;
    }

    if (command == "set") {
        if (rest.size() != 2) return fail("usage: omawindock set <key> <value>");
        QVariantMap settings = rules.parse(SettingsFile::read());
        const QString key = rest.at(0);
        if (!settings.contains(key)) return fail("no setting named " + key + " (see omawindock --help)");
        const QVariant wanted = parseValue(rest.at(1));
        settings[key] = wanted;
        settings = rules.normalize(settings);
        const QString result = show(settings.value(key));
        // A value the rules threw out comes back as the default; one they only
        // tidied (a number kept in range, #abc written out) is kept.
        const bool tidied = result.compare(show(wanted), Qt::CaseInsensitive) != 0;
        if (tidied && wanted.typeId() != QMetaType::Int && result == show(rules.defaults().value(key)))
            return fail(rest.at(1) + " is not a value " + key + " takes (see omawindock --help)");
        if (const QString error = SettingsFile::write(settings); !error.isEmpty()) return fail(error);
        out() << key << " = " << result << Qt::endl;
        return 0;
    }

    if (command == "reset") {
        if (const QString error = SettingsFile::write(rules.defaults()); !error.isEmpty()) return fail(error);
        out() << "OmaWinDock's settings are back to their defaults." << Qt::endl;
        return 0;
    }

    if (command == "menu") {
        if (rest != QStringList{"install"} && rest != QStringList{"remove"})
            return fail("usage: omawindock menu install|remove");
        if (const QString error = Plugin::menuEntry(rest.first() == "install"); !error.isEmpty()) return fail(error);
        return 0;
    }

    err() << kUsage;
    return fail("unknown command: " + command);
}

}  // namespace Cli
