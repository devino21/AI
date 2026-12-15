#include "cli.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QTextStream>
#include <optional>

#include "applier.h"
#include "machine.h"
#include "powerconfig.h"

namespace Cli {

namespace {

// --restart or --no-restart on the command line, over the config's choice,
// for that one command.
std::optional<bool> restartOverride;

bool restartShell(const QJsonObject &config) {
    return restartOverride.value_or(Applier::restartShellWanted(config));
}

QTextStream &out() {
    static QTextStream stream(stdout);
    return stream;
}

QTextStream &err() {
    static QTextStream stream(stderr);
    return stream;
}

int fail(const QString &message) {
    err() << "omapower: " << message << Qt::endl;
    return 1;
}

void printJson(const QJsonValue &value) {
    const QJsonDocument doc = value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
    out() << doc.toJson(QJsonDocument::Indented);
    out().flush();
}

QStringList availableProfiles() {
    QProcess process;
    process.start(Applier::powerProfilesCommand().first(), Applier::powerProfilesCommand().mid(1));
    if (!process.waitForFinished(5000) || process.exitCode() != 0) return {};
    return QString::fromUtf8(process.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
}

struct Context {
    Machine::Info info;
    QJsonObject config;
    QString active() const { return PowerConfig::effectivePlanId(config, info.source()); }
};

Context loadContext() {
    Context context;
    context.info = Machine::probe();
    QString error;
    if (QFile::exists(PowerConfig::configPath()))
        context.config = PowerConfig::load(PowerConfig::configPath(), context.info.kind(), &error);
    else
        context.config = Machine::initialConfig(context.info);
    if (!error.isEmpty()) err() << "omapower: " << error << " (using the defaults)" << Qt::endl;
    return context;
}

int runSteps(const QList<Step> &steps) {
    if (steps.isEmpty()) return 0;
    StepRunner runner;
    QObject::connect(&runner, &StepRunner::progress, [](const QString &label) { err() << "· " << label << Qt::endl; });
    const QStringList errors = runner.runAndWait(steps);
    for (const QString &error : errors) err() << "omapower: " << error << Qt::endl;
    return errors.isEmpty() ? 0 : 1;
}

// Saves and puts the config into effect.
int commit(Context &context) {
    context.config = PowerConfig::normalize(context.config, context.info.kind());
    QString error;
    if (!PowerConfig::save(PowerConfig::configPath(), context.config, &error)) return fail(error);
    const int code = runSteps(Applier::changes(context.config, context.info, availableProfiles(), restartShell(context.config)));
    if (Machine::shellRestartPending())
        err() << "omapower: the change waits for the shell to restart (omarchy restart shell)" << Qt::endl;
    return code;
}

QString settingKey(const QString &name) {
    const QString key = QString(name).remove('-').toLower();
    if (key == "screensaver") return "screensaver";
    if (key == "displayoff" || key == "display" || key == "screenoff") return "displayOff";
    if (key == "lock") return "lock";
    if (key == "sleep" || key == "suspend") return "sleep";
    if (key == "sleepmode") return "sleepMode";
    if (key == "powermode" || key == "profile") return "powerMode";
    return {};
}

bool setPlanValue(QJsonObject &config, int index, const QString &source, const QString &key, const QString &value, QString *error) {
    QJsonArray plans = config.value("plans").toArray();
    QJsonObject plan = plans[index].toObject();
    QJsonObject side = plan.value(source).toObject();
    if (PowerConfig::timedKeys().contains(key)) {
        const int seconds = PowerConfig::parseDuration(value);
        if (seconds < 0) {
            *error = QString("can't read \"%1\" as a time (try 10m, 1h, 90s or never)").arg(value);
            return false;
        }
        side[key] = seconds;
    } else if (key == "sleepMode") {
        if (!PowerConfig::sleepModes().contains(value)) {
            *error = "sleep mode is one of: " + PowerConfig::sleepModes().join(", ");
            return false;
        }
        side[key] = value;
    } else if (key == "powerMode") {
        if (!PowerConfig::powerModes().contains(value)) {
            *error = "power mode is one of: " + PowerConfig::powerModes().join(", ");
            return false;
        }
        side[key] = value;
    }
    plan[source] = side;
    plans[index] = plan;
    config["plans"] = plans;
    return true;
}

QJsonObject statusJson(const Context &context) {
    const QJsonObject plan = PowerConfig::plan(context.config, context.active());
    QJsonObject machine{
        {"hostname", context.info.hostname},
        {"type", context.info.laptop ? "laptop" : "desktop"},
        {"battery", context.info.hasBattery},
        {"source", context.info.source()},
        {"canHibernate", context.info.canHibernate},
    };
    if (context.info.batteryPercent >= 0) machine["batteryPercent"] = context.info.batteryPercent;
    return QJsonObject{
        {"machine", machine},
        {"activePlan", plan.value("id")},
        {"autoSwitch", context.config.value("autoSwitch")},
        {"activePlanName", plan.value("name")},
        {"settings", plan.value(context.info.source())},
        {"buttons", context.config.value("buttons")},
        {"lockScreen", context.config.value("lockScreen")},
        {"options", context.config.value("options")},
        {"configExists", QFile::exists(PowerConfig::configPath())},
        {"service", QJsonObject{{"installed", Machine::serviceInstalled()}, {"enabled", Machine::serviceEnabled()}}},
        {"powerButtonBinding", Machine::powerButtonBindingInstalled()},
        {"logindLid", Machine::logindLid()},
        {"restartPending", Machine::shellRestartPending()},
    };
}

int status(const QStringList &args) {
    const Context context = loadContext();
    const QJsonObject json = statusJson(context);
    if (args.contains("--json")) {
        printJson(json);
        return 0;
    }
    const QJsonObject plan = PowerConfig::plan(context.config, context.active());
    QString source = context.info.onBattery ? "on battery" : "plugged in";
    if (context.info.batteryPercent >= 0) source += QString(" (%1%)").arg(context.info.batteryPercent);
    out() << context.info.hostname << " · " << (context.info.laptop ? "laptop" : "desktop") << " · " << source << "\n";
    out() << "Plan: " << plan.value("name").toString() << "\n";
    if (context.config.value("autoSwitch").toObject().value("enabled").toBool())
        out() << "Automatic plan switching: on\n";
    out() << "Now:  " << PowerConfig::summary(plan.value(context.info.source()).toObject()) << "\n";
    out() << "Lock screen: display off after "
          << PowerConfig::formatDuration(context.config.value("lockScreen").toObject().value("displayOff").toInt()) << "\n";
    out() << "Idle service: "
          << (Machine::serviceEnabled() ? "enabled" : (Machine::serviceInstalled() ? "installed, not enabled" : "not installed (run: omapower setup)"))
          << "\n";
    out() << "Restarts the shell when a change needs it: "
          << (Applier::restartShellWanted(context.config) ? "yes" : "no (omapower auto-restart on)") << "\n";
    if (Machine::shellRestartPending())
        out() << "A change waits for the shell to restart: run omarchy restart shell\n";
    out().flush();
    return 0;
}

int plans(const QStringList &args) {
    const Context context = loadContext();
    const QString active = context.active();
    if (args.contains("--json")) {
        printJson(context.config.value("plans"));
        return 0;
    }
    for (const QJsonValue &value : context.config.value("plans").toArray()) {
        const QJsonObject plan = value.toObject();
        const QString id = plan.value("id").toString();
        out() << (id == active ? "● " : "  ") << plan.value("name").toString() << "  (" << id << ")\n";
        out() << "    plugged in: " << PowerConfig::summary(plan.value("ac").toObject()) << "\n";
        if (context.info.hasBattery)
            out() << "    on battery: " << PowerConfig::summary(plan.value("battery").toObject()) << "\n";
    }
    out().flush();
    return 0;
}

int show(const QStringList &args) {
    const Context context = loadContext();
    const QStringList rest = QStringList(args).filter(QRegularExpression("^[^-]"));
    const QString which = rest.isEmpty() ? context.active() : rest.first();
    const int index = PowerConfig::planIndex(context.config, which);
    if (index < 0) return fail(QString("no plan called \"%1\" (see: omapower plans)").arg(which));
    printJson(context.config.value("plans").toArray().at(index));
    return 0;
}

int activate(const QStringList &args) {
    if (args.isEmpty()) return fail("which plan? (see: omapower plans)");
    Context context = loadContext();
    const int index = PowerConfig::planIndex(context.config, args.join(' '));
    if (index < 0) return fail(QString("no plan called \"%1\" (see: omapower plans)").arg(args.join(' ')));
    PowerConfig::selectManualPlan(context.config, context.config.value("plans").toArray().at(index).toObject().value("id").toString());
    return commit(context);
}

int autoSwitch(const QStringList &args) {
    Context ctx = loadContext();
    QJsonObject rules = ctx.config.value("autoSwitch").toObject();
    if (args.isEmpty() || args == QStringList{"--json"}) {
        printJson(rules);
        return 0;
    }
    if (args == QStringList{"off"}) {
        PowerConfig::selectManualPlan(ctx.config, ctx.active());
    } else if (args[0] == "on" && (args.size() == 1 || args.size() == 3)) {
        if (args.size() == 3) {
            const QString ac = PowerConfig::plan(ctx.config, args[1]).value("id").toString();
            const QString battery = PowerConfig::plan(ctx.config, args[2]).value("id").toString();
            if (ac.isEmpty() || battery.isEmpty()) return fail("choose two existing plans (see: omapower plans)");
            rules["ac"] = ac;
            rules["battery"] = battery;
        }
        rules["enabled"] = true;
        ctx.config["autoSwitch"] = rules;
    } else {
        return fail("usage: omapower auto-switch [off | on [<ac-plan> <battery-plan>]]");
    }
    return commit(ctx);
}

int set(const QStringList &args) {
    if (args.size() != 4) return fail("usage: omapower set <plan> <ac|battery> <setting> <value>");
    Context context = loadContext();
    const int index = PowerConfig::planIndex(context.config, args[0]);
    if (index < 0) return fail(QString("no plan called \"%1\"").arg(args[0]));
    const QString source = args[1] == "plugged-in" ? "ac" : args[1];
    if (source != "ac" && source != "battery") return fail("the source is ac or battery");
    const QString key = settingKey(args[2]);
    if (key.isEmpty()) return fail("the setting is one of: screensaver, display-off, lock, sleep, sleep-mode, power-mode");
    QString error;
    if (!setPlanValue(context.config, index, source, key, args[3], &error)) return fail(error);
    return commit(context);
}

int buttons(const QStringList &args) {
    if (args.size() != 3) return fail("usage: omapower buttons <ac|battery> <power|lid> <action>");
    Context context = loadContext();
    const QString source = args[0] == "plugged-in" ? "ac" : args[0];
    if (source != "ac" && source != "battery") return fail("the source is ac or battery");
    const QString which = args[1];
    const QStringList &allowed = which == "lid" ? PowerConfig::lidActions() : PowerConfig::powerButtonActions();
    if (which != "power" && which != "lid") return fail("the button is power or lid");
    if (!allowed.contains(args[2])) return fail(QString("the %1 action is one of: %2").arg(which, allowed.join(", ")));
    QJsonObject all = context.config.value("buttons").toObject();
    QJsonObject side = all.value(source).toObject();
    side[which] = args[2];
    all[source] = side;
    context.config["buttons"] = all;
    return commit(context);
}

int lockScreen(const QStringList &args) {
    if (args.size() != 1) return fail("usage: omapower lock-screen <time>   (e.g. 30s, 2m, never)");
    const int seconds = PowerConfig::parseDuration(args[0]);
    if (seconds < 0) return fail(QString("can't read \"%1\" as a time").arg(args[0]));
    Context context = loadContext();
    context.config["lockScreen"] = QJsonObject{{"displayOff", seconds}};
    return commit(context);
}

int appsKeepAwake(const QStringList &args) {
    if (args.size() != 1 || (args[0] != "on" && args[0] != "off")) return fail("usage: omapower apps-keep-awake <on|off>");
    Context context = loadContext();
    QJsonObject options = context.config.value("options").toObject();
    options["appsKeepAwake"] = args[0] == "on";
    context.config["options"] = options;
    return commit(context);
}

int autoRestart(const QStringList &args) {
    if (args.size() != 1 || (args[0] != "on" && args[0] != "off")) return fail("usage: omapower auto-restart <on|off>");
    Context context = loadContext();
    QJsonObject options = context.config.value("options").toObject();
    options["restartShell"] = args[0] == "on";
    context.config["options"] = options;
    context.config = PowerConfig::normalize(context.config, context.info.kind());
    QString error;
    // Only the preference changes; nothing needs putting into effect.
    return PowerConfig::save(PowerConfig::configPath(), context.config, &error) ? 0 : fail(error);
}

int create(const QStringList &args) {
    QStringList rest = args;
    QString from = "balanced";
    const int fromAt = rest.indexOf("--from");
    if (fromAt >= 0 && fromAt + 1 < rest.size()) {
        from = rest[fromAt + 1];
        rest.remove(fromAt, 2);
    }
    const QString name = rest.join(' ').trimmed();
    if (name.isEmpty()) return fail("usage: omapower create <name> [--from <plan>]");
    Context context = loadContext();
    if (PowerConfig::planIndex(context.config, name) >= 0) return fail(QString("there is already a plan called \"%1\"").arg(name));
    const int basis = PowerConfig::planIndex(context.config, from);
    if (basis < 0) return fail(QString("no plan called \"%1\"").arg(from));
    QJsonObject plan = context.config.value("plans").toArray().at(basis).toObject();
    plan["id"] = PowerConfig::newPlanId(context.config);
    plan["name"] = name;
    plan["builtin"] = false;
    QJsonArray plans = context.config.value("plans").toArray();
    plans.append(plan);
    context.config["plans"] = plans;
    out() << plan.value("id").toString() << Qt::endl;
    return commit(context);
}

int rename(const QStringList &args) {
    if (args.size() < 2) return fail("usage: omapower rename <plan> <new name>");
    Context context = loadContext();
    const int index = PowerConfig::planIndex(context.config, args[0]);
    if (index < 0) return fail(QString("no plan called \"%1\"").arg(args[0]));
    QJsonArray plans = context.config.value("plans").toArray();
    QJsonObject plan = plans[index].toObject();
    plan["name"] = args.mid(1).join(' ').trimmed();
    plans[index] = plan;
    context.config["plans"] = plans;
    return commit(context);
}

int remove(const QStringList &args) {
    if (args.size() != 1) return fail("usage: omapower delete <plan>");
    Context context = loadContext();
    const int index = PowerConfig::planIndex(context.config, args[0]);
    if (index < 0) return fail(QString("no plan called \"%1\"").arg(args[0]));
    QJsonArray plans = context.config.value("plans").toArray();
    const QJsonObject plan = plans[index].toObject();
    if (plan.value("builtin").toBool()) return fail("the built-in plans can't be deleted (reset one with: omapower reset <plan>)");
    plans.removeAt(index);
    context.config["plans"] = plans;
    if (context.config.value("activePlan").toString() == plan.value("id").toString()) context.config["activePlan"] = "balanced";
    return commit(context);
}

int reset(const QStringList &args) {
    if (args.size() != 1) return fail("usage: omapower reset <plan>");
    Context context = loadContext();
    const int index = PowerConfig::planIndex(context.config, args[0]);
    if (index < 0) return fail(QString("no plan called \"%1\"").arg(args[0]));
    QJsonArray plans = context.config.value("plans").toArray();
    QJsonObject plan = plans[index].toObject();
    const QString basis = plan.value("builtin").toBool() ? plan.value("id").toString() : QStringLiteral("balanced");
    plan["ac"] = PowerConfig::planSettings(basis, "ac", context.info.kind());
    plan["battery"] = PowerConfig::planSettings(basis, "battery", context.info.kind());
    plans[index] = plan;
    context.config["plans"] = plans;
    return commit(context);
}

int exportConfig(const QStringList &args) {
    const Context context = loadContext();
    const QByteArray json = QJsonDocument(context.config).toJson(QJsonDocument::Indented);
    if (args.isEmpty() || args[0] == "-") {
        out() << json;
        out().flush();
        return 0;
    }
    QFile file(args[0]);
    if (!file.open(QIODevice::WriteOnly)) return fail(QString("%1: %2").arg(args[0], file.errorString()));
    file.write(json);
    return 0;
}

int importConfig(const QStringList &args) {
    if (args.size() != 1) return fail("usage: omapower import <file|->");
    QByteArray data;
    if (args[0] == "-") {
        QFile in;
        if (!in.open(stdin, QIODevice::ReadOnly)) return fail("can't read stdin");
        data = in.readAll();
    } else {
        QFile file(args[0]);
        if (!file.open(QIODevice::ReadOnly)) return fail(QString("%1: %2").arg(args[0], file.errorString()));
        data = file.readAll();
    }
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (!doc.isObject()) return fail("that isn't an OmaPower config: " + error.errorString());
    Context context = loadContext();
    // Whatever another machine wrote is checked against this one: a desktop
    // keeps the laptop's battery settings but never shows them.
    context.config = PowerConfig::normalize(doc.object(), context.info.kind());
    return commit(context);
}

int apply() {
    Context context = loadContext();
    return commit(context);
}

int setup(const QStringList &args) {
    const Machine::Info info = Machine::probe();
    const QJsonObject config = loadContext().config;
    const int code = runSteps(Applier::setup(info, args.contains("--power-button"), restartShell(config)));
    if (code == 0) out() << "OmaPower's idle service is installed. Open OmaPower to choose a plan." << Qt::endl;
    return code;
}

int uninstall() {
    const int code = runSteps(Applier::uninstall());
    if (code == 0) out() << "OmaPower is off; Omarchy's own idle service is back. Your plans are kept in "
                         << PowerConfig::configPath() << Qt::endl;
    return code;
}

// What the power key does, run by the Hyprland binding.
int press(const QStringList &args) {
    if (args.value(0) != "power") return fail("usage: omapower press power");
    const Context context = loadContext();
    const QString action = context.config.value("buttons").toObject().value(context.info.source()).toObject().value("power").toString();
    const QStringList command = Applier::powerButtonCommand(action);
    if (command.isEmpty()) return 0;
    return QProcess::startDetached(command.first(), command.mid(1)) ? 0 : fail("couldn't run " + command.first());
}

}  // namespace

QString usage() {
    return QStringLiteral(
        "OmaPower: power plans for Omarchy\n"
        "\n"
        "  omapower                          open the window\n"
        "  omapower status [--json]          this machine, its plan and what it does now\n"
        "  omapower plans [--json]           every plan; ● marks the active one\n"
        "  omapower show [plan]              a plan's settings as JSON\n"
        "  omapower plan <plan>              switch to a plan\n"
        "  omapower auto-switch [on [<ac-plan> <battery-plan>]|off]  show or change automatic plans\n"
        "  omapower set <plan> <ac|battery> <setting> <value>\n"
        "        settings: screensaver, display-off, lock, sleep   (10m, 1h, 90s, never)\n"
        "                  sleep-mode    suspend | hibernate | suspend-then-hibernate\n"
        "                  power-mode    power-saver | balanced | performance\n"
        "  omapower buttons <ac|battery> <power|lid> <action>\n"
        "        power: menu, sleep, hibernate, shutdown, lock, display-off, nothing\n"
        "        lid:   sleep, hibernate, shutdown, lock\n"
        "  omapower lock-screen <time>       how long the lock screen stays lit\n"
        "  omapower apps-keep-awake <on|off> let video and calls hold off idle\n"
        "  omapower auto-restart <on|off>    restart the shell when a change needs it\n"
        "                                    (--restart / --no-restart: just this once)\n"
        "  omapower create <name> [--from <plan>]\n"
        "  omapower rename <plan> <name>\n"
        "  omapower delete <plan>\n"
        "  omapower reset <plan>             a plan back to its defaults\n"
        "  omapower export [file]            the config, to copy to another machine\n"
        "  omapower import <file|->          take a config from another machine\n"
        "  omapower apply                    put the saved config into effect again\n"
        "  omapower menu install|remove       manage the Omarchy Setup menu entry\n"
        "  omapower setup [--power-button]   install the idle service (once per machine)\n"
        "  omapower uninstall                hand idle back to Omarchy\n"
        "\n"
        "A plan is chosen by its id or its name. Each machine keeps its own plans in\n"
        "~/.config/omapower/config.json.\n");
}

bool isCommand(const QStringList &args) {
    static const QStringList commands{
        "status", "plans", "show", "plan", "set", "buttons", "lock-screen", "apps-keep-awake", "create",
        "rename", "delete", "reset", "export", "import", "apply", "setup", "uninstall", "menu", "press", "auto-restart", "auto-switch",
        "help", "--help", "-h", "--version", "-v"};
    QStringList rest = args;
    rest.removeAll("--restart");
    rest.removeAll("--no-restart");
    return !rest.isEmpty() && commands.contains(rest.first());
}

int run(const QStringList &given) {
    QStringList args = given;
    if (args.removeAll("--no-restart")) restartOverride = false;
    if (args.removeAll("--restart")) restartOverride = true;
    const QString command = args.value(0);
    const QStringList rest = args.mid(1);
    if (command == "help" || command == "--help" || command == "-h") {
        out() << usage();
        out().flush();
        return 0;
    }
    if (command == "--version" || command == "-v") {
        out() << "omapower " << QCoreApplication::applicationVersion() << Qt::endl;
        return 0;
    }
    if (command == "status") return status(rest);
    if (command == "plans") return plans(rest);
    if (command == "show") return show(rest);
    if (command == "plan") return activate(rest);
    if (command == "auto-switch") return autoSwitch(rest);
    if (command == "set") return set(rest);
    if (command == "buttons") return buttons(rest);
    if (command == "lock-screen") return lockScreen(rest);
    if (command == "apps-keep-awake") return appsKeepAwake(rest);
    if (command == "auto-restart") return autoRestart(rest);
    if (command == "create") return create(rest);
    if (command == "rename") return rename(rest);
    if (command == "delete") return remove(rest);
    if (command == "reset") return reset(rest);
    if (command == "export") return exportConfig(rest);
    if (command == "import") return importConfig(rest);
    if (command == "apply") return apply();
    if (command == "menu") {
        if (rest != QStringList{"install"} && rest != QStringList{"remove"}) return fail("usage: omapower menu install|remove");
        const QString error = Applier::menuEntry(rest.first() == "install");
        return error.isEmpty() ? 0 : fail(error);
    }
    if (command == "setup") return setup(rest);
    if (command == "uninstall") return uninstall();
    if (command == "press") return press(rest);
    err() << usage();
    return 1;
}

}  // namespace Cli
