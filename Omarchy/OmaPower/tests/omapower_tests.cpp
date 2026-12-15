#include <algorithm>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include <QJSEngine>
#include <QJsonArray>

#include "applier.h"
#include "backend.h"
#include "machine.h"
#include "powerconfig.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class OmaPowerTests : public QObject {
    Q_OBJECT

    QTemporaryDir m_home;

    static Machine::Info laptop() {
        Machine::Info info;
        info.hostname = "testbook";
        info.laptop = true;
        info.hasBattery = true;
        info.onBattery = true;
        info.batteryPercent = 64;
        return info;
    }


private slots:
    void initTestCase() {
        QQuickStyle::setStyle("Material");
        QVERIFY(m_home.isValid());
        qputenv("XDG_CONFIG_HOME", (m_home.path() + "/config").toUtf8());
        qputenv("XDG_STATE_HOME", (m_home.path() + "/state").toUtf8());
        qputenv("XDG_RUNTIME_DIR", m_home.path().toUtf8());
        qunsetenv("OMARCHY_POWERPROFILES_STATE_DIR");
        qputenv("OMAPOWER_NO_DBUS", "1");
        qputenv("OMAPOWER_SYSFS", (m_home.path() + "/sys").toUtf8());
        qputenv("OMAPOWER_DMI", (m_home.path() + "/dmi").toUtf8());
        // An empty /proc: no test ever finds, or restarts, the real shell.
        QDir().mkpath(m_home.path() + "/proc");
        qputenv("OMAPOWER_PROC", (m_home.path() + "/proc").toUtf8());
    }

    void init() {
        QFile::remove(PowerConfig::configPath());
    }

    void durationsReadAndPrint() {
        QCOMPARE(PowerConfig::parseDuration("10m"), 600);
        QCOMPARE(PowerConfig::parseDuration("1h30m"), 5400);
        QCOMPARE(PowerConfig::parseDuration("90s"), 90);
        QCOMPARE(PowerConfig::parseDuration("15 min"), 900);
        QCOMPARE(PowerConfig::parseDuration("never"), 0);
        QCOMPARE(PowerConfig::parseDuration("300"), 300);
        QCOMPARE(PowerConfig::parseDuration("soon"), -1);
        QCOMPARE(PowerConfig::parseDuration("10x"), -1);
        QCOMPARE(PowerConfig::parseDuration("48h"), -1);
        QCOMPARE(PowerConfig::formatDuration(0), QString("never"));
        QCOMPARE(PowerConfig::formatDuration(45), QString("45s"));
        QCOMPARE(PowerConfig::formatDuration(5400), QString("1h30m"));
    }

    void desktopsAndLaptopsGetTheirOwnDefaults() {
        const QJsonObject desktop = PowerConfig::defaults({false, false});
        const QJsonObject book = PowerConfig::defaults({true, true});
        auto sleep = [](const QJsonObject &config, const QString &plan, const QString &source) {
            return PowerConfig::plan(config, plan).value(source).toObject().value("sleep").toInt();
        };
        // A desktop on the balanced plan never sleeps on its own; a laptop does.
        QCOMPARE(sleep(desktop, "balanced", "ac"), 0);
        QCOMPARE(sleep(book, "balanced", "ac"), 1800);
        QCOMPARE(sleep(book, "balanced", "battery"), 900);
        QCOMPARE(desktop.value("plans").toArray().size(), 3);
        QCOMPARE(desktop.value("activePlan").toString(), QString("balanced"));
        QCOMPARE(book.value("buttons").toObject().value("battery").toObject().value("lid").toString(), QString("sleep"));
    }

    void normalizeRepairsWhatItCantUse() {
        const QJsonObject broken{
            {"activePlan", "gone"},
            {"plans", QJsonArray{
                QJsonObject{{"id", "custom-1"}, {"name", "Movies"},
                            {"ac", QJsonObject{{"screensaver", -5}, {"lock", 120}, {"sleepMode", "nap"}, {"powerMode", "turbo"}}}},
                QJsonObject{{"id", "custom-1"}, {"name", "Duplicate"}},
                QJsonObject{{"name", "No id"}},
            }},
            {"buttons", QJsonObject{{"ac", QJsonObject{{"power", "explode"}}}}},
            {"lockScreen", QJsonObject{{"displayOff", "long"}}},
        };
        const QJsonObject config = PowerConfig::normalize(broken, {true, true});
        const QJsonArray plans = config.value("plans").toArray();
        // The built-in plans come back, first; the user's plan is kept once.
        QCOMPARE(plans.size(), 4);
        QCOMPARE(plans[0].toObject().value("id").toString(), QString("balanced"));
        const QJsonObject movies = plans[3].toObject();
        QCOMPARE(movies.value("name").toString(), QString("Movies"));
        QCOMPARE(movies.value("builtin").toBool(), false);
        const QJsonObject ac = movies.value("ac").toObject();
        QCOMPARE(ac.value("lock").toInt(), 120);
        QCOMPARE(ac.value("screensaver").toInt(), 300);
        QCOMPARE(ac.value("sleepMode").toString(), QString("suspend"));
        QCOMPARE(ac.value("powerMode").toString(), QString("balanced"));
        QCOMPARE(config.value("activePlan").toString(), QString("balanced"));
        QCOMPARE(config.value("buttons").toObject().value("ac").toObject().value("power").toString(), QString("menu"));
        QCOMPARE(config.value("lockScreen").toObject().value("displayOff").toInt(), 5);
        QCOMPARE(PowerConfig::normalize(config, {true, true}), config);
    }

    void configSurvivesASaveAndALoad() {
        QJsonObject config = PowerConfig::defaults({true, true});
        config["activePlan"] = "power-saver";
        QString error;
        QVERIFY2(PowerConfig::save(PowerConfig::configPath(), config, &error), qPrintable(error));
        QCOMPARE(PowerConfig::load(PowerConfig::configPath(), {true, true}), config);

        write(PowerConfig::configPath(), "{ not json");
        error.clear();
        QCOMPARE(PowerConfig::load(PowerConfig::configPath(), {true, true}, &error), PowerConfig::defaults({true, true}));
        QVERIFY(!error.isEmpty());
    }

    void machineReadsSysfs() {
        const QString sys = m_home.path() + "/sys/power_supply";
        QDir().mkpath(sys + "/BAT0");
        QDir().mkpath(sys + "/AC");
        QDir().mkpath(sys + "/hidpp_battery_0");
        write(sys + "/BAT0/type", "Battery\n");
        write(sys + "/BAT0/capacity", "81\n");
        write(sys + "/AC/type", "Mains\n");
        write(sys + "/AC/online", "0\n");
        // A wireless mouse's battery doesn't make a desktop a laptop.
        write(sys + "/hidpp_battery_0/type", "Battery\n");
        write(sys + "/hidpp_battery_0/scope", "Device\n");
        Machine::Info info = Machine::probe();
        QVERIFY(info.hasBattery);
        QVERIFY(info.laptop);
        QVERIFY(info.onBattery);
        QCOMPARE(info.batteryPercent, 81);
        write(sys + "/AC/online", "1\n");
        QVERIFY(!Machine::probe().onBattery);

        QDir(sys + "/BAT0").removeRecursively();
        QDir(sys + "/AC").removeRecursively();
        info = Machine::probe();
        QVERIFY(!info.hasBattery);
        QVERIFY(!info.laptop);
        QDir().mkpath(m_home.path() + "/dmi");
        write(m_home.path() + "/dmi/chassis_type", "10\n");
        QVERIFY(Machine::probe().laptop);
        QFile::remove(m_home.path() + "/dmi/chassis_type");
        QDir(m_home.path() + "/sys").removeRecursively();
    }

    void lockScreenDelayIsPatched() {
        const QString source = "  Timer {\n    readonly property int idleMs: 5000\n    readonly property int resumeMs: 15000\n  }\n";
        const QString thirty = Applier::patchedLockService(source, 30);
        QVERIFY(thirty.contains("idleMs: 30000"));
        QVERIFY(thirty.contains("resumeMs: 30000"));
        // Shorter than the resume wait keeps Omarchy's 15 s after a wake.
        QVERIFY(Applier::patchedLockService(source, 10).contains("resumeMs: 15000"));
        QVERIFY(Applier::patchedLockService(source, 0).contains("idleMs: 86400000"));
        QVERIFY(Applier::patchedLockService("nothing to change", 30).isEmpty());
    }

    void lockScreenDelayIsReadFromTheClone() {
        QCOMPARE(Machine::lockScreenDisplayOffSeconds(), 5);
        const QString clone = Machine::pluginsDir() + "/someone.lock";
        QDir().mkpath(clone);
        write(clone + "/manifest.json", "{\"id\":\"someone.lock\",\"omarchy\":{\"clonedFrom\":\"omarchy.lock\"}}");
        write(clone + "/Service.qml", "readonly property int idleMs: 45000\nreadonly property int resumeMs: 45000\n");
        // A clone that isn't enabled isn't the lock screen.
        QCOMPARE(Machine::lockScreenDisplayOffSeconds(), 5);
        write(Machine::shellConfigPath(), "{\"plugins\":[{\"id\":\"someone.lock\"}],\"idle\":{\"screensaver\":150,\"lock\":300}}");
        QCOMPARE(Machine::lockCloneDir(), clone);
        QCOMPARE(Machine::lockScreenDisplayOffSeconds(), 45);

        // The first config keeps what the machine does today.
        const QJsonObject first = Machine::initialConfig(laptop());
        const QJsonObject balanced = PowerConfig::plan(first, "balanced").value("ac").toObject();
        QCOMPARE(balanced.value("screensaver").toInt(), 150);
        QCOMPARE(balanced.value("lock").toInt(), 300);
        QCOMPARE(first.value("lockScreen").toObject().value("displayOff").toInt(), 45);
        // And Omarchy's power profile per source: its default until it remembers one.
        QCOMPARE(balanced.value("powerMode").toString(), QString("performance"));
        QDir().mkpath(Machine::powerProfileStateDir());
        write(Machine::powerProfileStateDir() + "/ac", "balanced\n");
        QCOMPARE(PowerConfig::plan(Machine::initialConfig(laptop()), "balanced").value("ac").toObject().value("powerMode").toString(),
                 QString("balanced"));
        QFile::remove(Machine::powerProfileStateDir() + "/ac");

        QDir(clone).removeRecursively();
        QFile::remove(Machine::shellConfigPath());
    }

    void powerButtonBlockComesAndGoes() {
        const QString original = "-- my bindings\no.rebind(\"SUPER + B\", \"Browser\", { launch = \"firefox\" })\n";
        const QString with = Applier::withPowerButtonBlock(original, "/home/me/.local/bin/omapower");
        QVERIFY(with.startsWith(original));
        QVERIFY(with.contains("o.rebind(\"XF86PowerOff\", \"Power button\", \"'/home/me/.local/bin/omapower' press power\", { locked = true })"));
        // Adding it again replaces it rather than doubling it.
        QCOMPARE(Applier::withPowerButtonBlock(with, "/home/me/.local/bin/omapower"), with);
        QCOMPARE(Applier::withoutPowerButtonBlock(with), original);
        QCOMPARE(Applier::withoutPowerButtonBlock(original), original);
    }

    void powerButtonActionsRunTheirCommands() {
        QCOMPARE(Applier::powerButtonCommand("menu"), QStringList({"omarchy-menu", "toggle", "system"}));
        QCOMPARE(Applier::powerButtonCommand("sleep"), QStringList({"systemctl", "suspend"}));
        QCOMPARE(Applier::powerButtonCommand("shutdown"), QStringList({"omarchy", "system", "shutdown"}));
        QVERIFY(Applier::powerButtonCommand("nothing").isEmpty());
        for (const QString &action : PowerConfig::powerButtonActions())
            QVERIFY2(action == "nothing" || !Applier::powerButtonCommand(action).isEmpty(), qPrintable(action));
    }

    void lidSettingsFollowLogindsOrder() {
        const QString etc = m_home.path() + "/etc";
        const QString lib = m_home.path() + "/lib";
        QDir().mkpath(etc);
        QDir().mkpath(lib);
        qputenv("OMAPOWER_LOGIND_DIRS", (lib + ":" + etc).toUtf8());
        qputenv("OMAPOWER_LOGIND_MAIN", (m_home.path() + "/logind.conf").toUtf8());
        // Nothing set: logind's defaults, external power following the lid.
        QCOMPARE(Machine::logindLid(), QJsonObject({{"battery", "suspend"}, {"ac", "suspend"}}));
        write(lib + "/30-lid-external-power.conf", "[Login]\nHandleLidSwitchExternalPower=ignore\n");
        QCOMPARE(Machine::logindLid(), QJsonObject({{"battery", "suspend"}, {"ac", "ignore"}}));
        // A later name wins, and /etc hides the same name elsewhere.
        write(etc + "/90-omapower.conf", Applier::logindDropIn(QJsonObject{
            {"battery", QJsonObject{{"lid", "hibernate"}}}, {"ac", QJsonObject{{"lid", "sleep"}}}}).toUtf8());
        QCOMPARE(Machine::logindLid(), QJsonObject({{"battery", "hibernate"}, {"ac", "suspend"}}));
        write(etc + "/30-lid-external-power.conf", "# HandleLidSwitchExternalPower=poweroff\n");
        QCOMPARE(Machine::logindLid(), QJsonObject({{"battery", "hibernate"}, {"ac", "suspend"}}));
        qunsetenv("OMAPOWER_LOGIND_DIRS");
        qunsetenv("OMAPOWER_LOGIND_MAIN");
    }

    void serviceReadsThePlanForThePowerSource() {
        // OmaModel.js is the service's half of the config format.
        QFile file(QFINDTESTDATA("../plugin/OmaModel.js"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QJSEngine engine;
        const QJSValue loaded = engine.evaluate(QString::fromUtf8(file.readAll()));
        QVERIFY2(!loaded.isError(), qPrintable(loaded.toString()));
        QJSValue effective = engine.globalObject().property("effectiveStages");
        QVERIFY(effective.isCallable());

        QJsonObject config = PowerConfig::defaults({true, true});
        QJsonArray plans = config.value("plans").toArray();
        QJsonObject balanced = plans[0].toObject();
        QJsonObject battery = balanced.value("battery").toObject();
        battery["sleepMode"] = "hibernate";
        balanced["battery"] = battery;
        plans[0] = balanced;
        config["plans"] = plans;
        // The service reads the file with JSON.parse, so the test does too.
        const QJSValue js = engine.globalObject().property("JSON").property("parse").call(
            {QString::fromUtf8(QJsonDocument(config).toJson(QJsonDocument::Compact))});

        const QVariantMap ac = effective.call({js, false, QJSValue::NullValue}).toVariant().toMap();
        QCOMPARE(ac.value("source").toString(), QString("ac"));
        QCOMPARE(ac.value("standby").toInt(), 900);
        QCOMPARE(ac.value("suspend").toInt(), 1800);
        QCOMPARE(ac.value("hibernate").toInt(), 0);

        const QVariantMap onBattery = effective.call({js, true, QJSValue::NullValue}).toVariant().toMap();
        QCOMPARE(onBattery.value("source").toString(), QString("battery"));
        QCOMPARE(onBattery.value("lock").toInt(), 300);
        QCOMPARE(onBattery.value("suspend").toInt(), 0);
        QCOMPARE(onBattery.value("hibernate").toInt(), 900);

        // The shell also resolves both plans while the GUI is closed.
        QJSValue autoConfig = js;
        QJSValue rules = autoConfig.property("autoSwitch");
        rules.setProperty("enabled", true);
        const auto charging = effective.call({autoConfig, false, QJSValue::NullValue}).toVariant().toMap();
        QCOMPARE(charging.value("plan").toString(), QString("high-performance"));
        QCOMPARE(charging.value("standby").toInt(), 1800);
        QCOMPARE(charging.value("suspend").toInt(), 0);
        const auto unplugged = effective.call({autoConfig, true, QJSValue::NullValue}).toVariant().toMap();
        QCOMPARE(unplugged.value("plan").toString(), QString("power-saver"));
        QCOMPARE(unplugged.value("standby").toInt(), 120);
        QCOMPARE(unplugged.value("suspend").toInt(), 600);

        // No config yet: Omarchy's own idle settings, nothing more.
        QJSValue idle = engine.newObject();
        idle.setProperty("screensaver", 120);
        idle.setProperty("lock", 240);
        const QVariantMap fallback = effective.call({QJSValue::NullValue, false, idle}).toVariant().toMap();
        QCOMPARE(fallback.value("screensaver").toInt(), 120);
        QCOMPARE(fallback.value("lock").toInt(), 240);
        QCOMPARE(fallback.value("standby").toInt(), 0);
        QCOMPARE(fallback.value("suspend").toInt(), 0);
    }

    void upgradesPreserveTheManualPlan() {
        QJsonObject v1 = PowerConfig::defaults({true, true});
        v1.remove("autoSwitch");
        v1["version"] = 1;
        v1["activePlan"] = "power-saver";
        const auto config = PowerConfig::normalize(v1, {true, true});
        QCOMPARE(config.value("version").toInt(), 2);
        QCOMPARE(config.value("plans"), v1.value("plans"));
        QVERIFY(!config.value("autoSwitch").toObject().value("enabled").toBool());
        QCOMPARE(PowerConfig::effectivePlanId(config, "ac"), QString("power-saver"));
        QCOMPARE(PowerConfig::effectivePlanId(config, "battery"), QString("power-saver"));
    }

    void autoSwitchFollowsSourceWithoutRewritingTheConfig() {
        const QStringList modes{"power-saver", "balanced", "performance"};
        Backend backend(false);
        auto info = laptop();
        backend.setMachine(info, modes);
        backend.setAutoSwitch(true, "high-performance", "power-saver");
        QVERIFY(backend.dirty());
        QCOMPARE(backend.activePlan(), QString("balanced"));
        backend.save();
        QCOMPARE(backend.activePlan(), QString("power-saver"));
        const auto saved = backend.savedConfig();

        for (bool battery : {true, false, true}) {
            info.onBattery = battery;
            backend.setMachine(info, modes);
            QCOMPARE(backend.activePlan(), battery ? "power-saver" : "high-performance");
            QVERIFY(!backend.dirty());
            QCOMPARE(PowerConfig::load(PowerConfig::configPath(), info.kind()), saved);

            // Only the current profile is applied. Run just the file step,
            // under the test's XDG_STATE_HOME, for the other power source.
            const auto steps = Applier::changes(saved, info, modes, false);
            int applied = 0, remembered = 0;
            for (const auto &step : steps) {
                if (step.command.value(0) == "omarchy-powerprofiles-set") {
                    QCOMPARE(step.command.value(1), info.source());
                    QCOMPARE(step.command.value(2), battery ? "power-saver" : "performance");
                    ++applied;
                } else if (step.label.startsWith("Remember the ")) {
                    QVERIFY(step.action);
                    QCOMPARE(step.action(), QString());
                    QFile other(Machine::powerProfileStateDir() + (battery ? "/ac" : "/battery"));
                    QVERIFY(other.open(QIODevice::ReadOnly));
                    QCOMPARE(other.readAll().trimmed(), battery ? "performance" : "power-saver");
                    ++remembered;
                }
            }
            QCOMPARE(applied, 1);
            QCOMPARE(remembered, 1);
        }
        QFile::remove(Machine::powerProfileStateDir() + "/ac");
        QFile::remove(Machine::powerProfileStateDir() + "/battery");
        backend.setAutoSwitch(false, "high-performance", "power-saver");
        backend.save();
        QCOMPARE(backend.activePlan(), QString("power-saver"));
        info.onBattery = false;
        backend.setMachine(info, modes);
        QCOMPARE(backend.activePlan(), QString("power-saver"));

        const auto id = backend.createPlan("Studio", "balanced");
        backend.setAutoSwitch(true, id, "balanced");
        backend.save();
        QCOMPARE(backend.activePlan(), id);
        backend.deletePlan(id);
        QCOMPARE(backend.activePlan(), id);
        backend.save();
        QCOMPARE(backend.activePlan(), QString("high-performance"));

        backend.setPlanValue("balanced", "battery", "lock", 780);
        backend.activatePlan("balanced");
        QVERIFY(!backend.savedConfig().value("autoSwitch").toObject().value("enabled").toBool());
        QCOMPARE(backend.activePlan(), QString("balanced"));
        QVERIFY(backend.dirty());
        backend.revert();
        QCOMPARE(backend.activePlan(), QString("balanced"));
    }

    void readsOnlyOmaPowerRequests() {
        Backend backend(false);
        backend.readIdleStatus(R"({"service":"omapower","appInhibitors":[null,{"app":"   Demo Player ","reason":"<b>Title</b>  \n video"}]})");
        QVERIFY(backend.idleError().isEmpty());
        QCOMPARE(backend.inhibitors().size(), 1);
        const auto entry = backend.inhibitors().first().toMap();
        QCOMPARE(entry.value("app").toString(), QString("Demo Player"));
        QCOMPARE(entry.value("reason").toString(), QString("<b>Title</b> video"));
        backend.readIdleStatus(R"({"service":"other","appInhibitors":[{}]})");
        QVERIFY(backend.inhibitors().isEmpty());
        QVERIFY(!backend.idleError().isEmpty());
        backend.readIdleStatus("not JSON");
        QVERIFY(!backend.idleError().isEmpty());
        backend.readIdleStatus(R"({"service":"omapower","appInhibitors":[]})");
        QVERIFY(backend.idleError().isEmpty());
        QVERIFY(backend.inhibitors().isEmpty());
    }

    void menuInstallPreservesUserEntries() {
        const QString dir = m_home.path() + "/config/omarchy/extensions";
        QVERIFY(QDir().mkpath(dir));
        const QString path = dir + "/omarchy-menu.jsonc";
        auto contents = [&]() {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) return QByteArray();
            return file.readAll();
        };
        for (const QByteArray &original : QList<QByteArray>{
                 "// { keep this example }\n{\n  // Custom program\n  \"setup.foo\": {\"label\":\"My app\"},\n}\n",
                 "{ \"items\": { \"existing\": {\"action\":\"test\"} } }\n"}) {
            QVERIFY(write(path, original));
            QVERIFY(Applier::menuEntry(true).isEmpty());
            const auto installed = contents();
            QCOMPARE(installed.count("\"setup.omapower\""), 1);
            QVERIFY(installed.contains("omarchy-launch-or-focus omapower"));
            QVERIFY(Applier::menuEntry(true).isEmpty());
            QCOMPARE(contents(), installed);
            QVERIFY(Applier::menuEntry(false).isEmpty());
            QCOMPARE(contents(), original);
        }
        const QByteArray own = R"({"setup.omapower":{"action":"custom"}})";
        QVERIFY(write(path, own));
        QVERIFY(Applier::menuEntry(true).isEmpty());
        QVERIFY(Applier::menuEntry(false).isEmpty());
        QCOMPARE(contents(), own);
        QVERIFY(write(path, "{ invalid"));
        QVERIFY(!Applier::menuEntry(true).isEmpty());
        QCOMPARE(contents(), QByteArray("{ invalid"));
    }


    void serviceFilesComeOutOfTheBinary() {
        bool changed = false;
        QCOMPARE(Applier::installServiceFiles(&changed), QString());
        QVERIFY(changed);
        QVERIFY(Machine::serviceInstalled());
        QVERIFY(!Machine::serviceEnabled());
        const QJsonObject manifest = QJsonDocument::fromJson([] {
            QFile f(Machine::servicePluginDir() + "/manifest.json");
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        }()).object();
        QCOMPARE(manifest.value("omarchy").toObject().value("clonedFrom").toString(), QString("omarchy.idle"));
        QCOMPARE(Applier::installServiceFiles(&changed), QString());
        QVERIFY(!changed);
        QDir(Machine::servicePluginDir()).removeRecursively();
    }

    void shellRestartIsPendingUntilTheShellRestarts() {
        const QString proc = m_home.path() + "/proc";
        QVERIFY(Machine::shellIdentity().isEmpty());
        // No shell running: nothing to wait for.
        QCOMPARE(Machine::markShellRestartPending(), QString());
        QVERIFY(!Machine::shellRestartPending());

        auto startShell = [&](const QString &pid, const QString &start) {
            QDir().mkpath(proc + "/" + pid);
            write(proc + "/" + pid + "/cmdline", QByteArray("/usr/bin/quickshell\0-n\0-p\0/usr/share/omarchy/shell\0", 51));
            // The command name may hold spaces and parentheses.
            write(proc + "/" + pid + "/stat", ("4242 (quick (shell) x) S 1 4242 4242 0 -1 4194560 100 0 0 0 10 5 0 0 20 0 30 0 "
                                               + start + " 1000 200").toUtf8());
        };
        // Another program's quickshell isn't Omarchy's shell.
        QDir().mkpath(proc + "/100");
        write(proc + "/100/cmdline", QByteArray("quickshell\0-c\0bar\0", 18));
        write(proc + "/100/stat", "100 (quickshell) S 1 1 1 0 -1 0 0 0 0 0 0 0 0 0 20 0 1 0 5 0");
        QVERIFY(Machine::shellIdentity().isEmpty());

        startShell("4242", "987654");
        QCOMPARE(Machine::shellIdentity(), QString("4242:987654"));
        QCOMPARE(Machine::markShellRestartPending(), QString());
        QVERIFY(Machine::shellRestartPending());

        // The shell restarted (a new process): nothing is pending any more,
        // and the marker is cleaned up.
        QDir(proc + "/4242").removeRecursively();
        startShell("5150", "999999");
        QVERIFY(!Machine::shellRestartPending());
        QVERIFY(!QFile::exists(Machine::restartMarkerPath()));

        QDir(proc).removeRecursively();
        QDir().mkpath(proc);
    }

    void restartChoiceDecidesTheLastStep() {
        // A lock screen delay that differs from the clone's needs a new shell.
        const QString clone = Machine::pluginsDir() + "/someone.lock";
        QDir().mkpath(clone);
        write(clone + "/manifest.json", "{\"id\":\"someone.lock\",\"omarchy\":{\"clonedFrom\":\"omarchy.lock\"}}");
        write(clone + "/Service.qml", "readonly property int idleMs: 5000\nreadonly property int resumeMs: 15000\n");
        write(Machine::shellConfigPath(), "{\"plugins\":[{\"id\":\"someone.lock\"}]}");
        QJsonObject config = PowerConfig::defaults({false, false});
        config["lockScreen"] = QJsonObject{{"displayOff", 60}};

        const QList<Step> restarting = Applier::changes(config, Machine::Info{}, {}, true);
        QVERIFY(!restarting.isEmpty());
        QCOMPARE(restarting.last().command, QStringList({"omarchy", "restart", "shell"}));

        const QList<Step> waiting = Applier::changes(config, Machine::Info{}, {}, false);
        QCOMPARE(waiting.size(), restarting.size());
        QVERIFY(waiting.last().command.isEmpty());
        QCOMPARE(waiting.last().label, QString("Leave the shell restart for later"));
        for (const Step &step : waiting)
            QVERIFY2(!step.command.contains("restart"), qPrintable(step.label));

        // Nothing that needs a new shell: no restart either way.
        config["lockScreen"] = QJsonObject{{"displayOff", 5}};
        QVERIFY(Applier::changes(config, Machine::Info{}, {}, true).isEmpty());

        QVERIFY(Applier::restartShellWanted(PowerConfig::defaults({false, false})));
        QDir(clone).removeRecursively();
        QFile::remove(Machine::shellConfigPath());
    }

    void restartOptionIsAPreferenceNotADraft() {
        Backend backend(false);
        backend.setMachine(laptop(), {"balanced"});
        QVERIFY(backend.restartShell());
        backend.setRestartShell(false);
        QVERIFY(!backend.restartShell());
        // Stored at once, without asking to be saved.
        QVERIFY(!backend.dirty());
        const QJsonObject saved = PowerConfig::load(PowerConfig::configPath(), {true, true});
        QVERIFY(!Applier::restartShellWanted(saved));
        // Other options leave it alone.
        backend.setAppsKeepAwake(false);
        QVERIFY(!backend.restartShell());
        backend.save();
        const QJsonObject after = PowerConfig::load(PowerConfig::configPath(), {true, true});
        QVERIFY(!Applier::restartShellWanted(after));
        QCOMPARE(after.value("options").toObject().value("appsKeepAwake").toBool(), false);
        QVERIFY(!Applier::restartShellWanted(PowerConfig::normalize(after, {true, true})));
    }

    void backendKeepsADraftUntilSaved() {
        Backend backend(false);
        backend.setMachine(laptop(), {"power-saver", "balanced", "performance"});
        QSignalSpy applied(&backend, &Backend::applied);
        QVERIFY(!backend.dirty());

        backend.setPlanValue("balanced", "battery", "displayOff", 600);
        QVERIFY(backend.dirty());
        backend.revert();
        QVERIFY(!backend.dirty());

        backend.setPlanValue("balanced", "battery", "displayOff", 600);
        backend.setButton("battery", "lid", "hibernate");
        backend.save();
        QCOMPARE(applied.size(), 1);
        QVERIFY(!backend.dirty());
        const QJsonObject saved = PowerConfig::load(PowerConfig::configPath(), {true, true});
        QCOMPARE(PowerConfig::plan(saved, "balanced").value("battery").toObject().value("displayOff").toInt(), 600);
        QCOMPARE(saved.value("buttons").toObject().value("battery").toObject().value("lid").toString(), QString("hibernate"));

        // Switching plans takes effect at once, and leaves other edits a draft.
        backend.setPlanValue("balanced", "ac", "lock", 60);
        backend.activatePlan("power-saver");
        QCOMPARE(backend.activePlan(), QString("power-saver"));
        QVERIFY(backend.dirty());
        const QJsonObject afterSwitch = PowerConfig::load(PowerConfig::configPath(), {true, true});
        QCOMPARE(afterSwitch.value("activePlan").toString(), QString("power-saver"));
        QVERIFY(PowerConfig::plan(afterSwitch, "balanced").value("ac").toObject().value("lock").toInt() != 60);
        backend.revert();
        QCOMPARE(backend.activePlan(), QString("power-saver"));
    }

    void backendManagesPlans() {
        Backend backend(false);
        backend.setMachine(laptop(), {"balanced"});
        const QString id = backend.createPlan("Movies", "high-performance");
        QCOMPARE(id, QString("custom-1"));
        QVERIFY(backend.createPlan("movies", "balanced").isEmpty());
        QVERIFY(backend.planNameTaken("MOVIES"));
        QCOMPARE(PowerConfig::plan(backend.draftConfig(), id).value("ac").toObject().value("powerMode").toString(),
                 QString("performance"));

        backend.renamePlan(id, "Films");
        QCOMPARE(PowerConfig::plan(backend.draftConfig(), id).value("name").toString(), QString("Films"));
        // A new plan only exists once saved, so choosing it saves it.
        backend.activatePlan(id);
        QVERIFY(!backend.dirty());
        QCOMPARE(PowerConfig::load(PowerConfig::configPath(), {true, true}).value("activePlan").toString(), id);

        backend.deletePlan("balanced");
        QCOMPARE(backend.plans().size(), 4);
        backend.deletePlan(id);
        QCOMPARE(backend.plans().size(), 3);
        QCOMPARE(backend.activePlan(), id);  // Removal takes effect on save.
        QCOMPARE(backend.draftConfig().value("activePlan").toString(), QString("balanced"));
        backend.save();
        QCOMPARE(backend.activePlan(), QString("balanced"));

        backend.setPlanValue("power-saver", "ac", "sleep", 0);
        backend.resetPlan("power-saver");
        QCOMPARE(PowerConfig::plan(backend.draftConfig(), "power-saver").value("ac").toObject().value("sleep").toInt(), 1200);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(false);
        backend.setMachine(laptop(), {"power-saver", "balanced", "performance"});

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        QQuickItem *root = window->contentItem();
        auto found = [&](const QString &name) {
            QQuickItem *it = item(root, name);
            if (!it) qWarning() << "no item" << name;
            return it;
        };
        // Scrolls the page so the item is on screen, as a user would.
        auto reveal = [&](QQuickItem *it) {
            for (QQuickItem *p = it->parentItem(); p; p = p->parentItem()) {
                if (!p->inherits("QQuickFlickable")) continue;
                auto *content = p->property("contentItem").value<QQuickItem *>();
                const qreal top = it->mapToItem(content, QPointF(0, 0)).y();
                const qreal bottom = std::max<qreal>(0, p->property("contentHeight").toReal() - p->height());
                p->setProperty("contentY", std::clamp<qreal>(top - 80, 0, bottom));
                QTest::qWait(20);
                return;
            }
        };
        auto click = [&](QQuickItem *it) {
            reveal(it);
            QTest::mouseClick(window, Qt::LeftButton, {}, it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint());
        };
        auto shot = [&](const QString &name) {
            // OMAPOWER_TEST_SHOTS=<dir> keeps pictures of the window to look at.
            if (const QString shots = qEnvironmentVariable("OMAPOWER_TEST_SHOTS"); !shots.isEmpty()) {
                QTest::qWait(300);
                window->grabWindow().save(shots + "/" + name + ".png");
            }
        };

        QVERIFY(found("hostname") && found("source"));
        QCOMPARE(found("hostname")->property("text").toString(), QString("testbook"));
        QCOMPARE(found("source")->property("text").toString(), QString("64%"));
        QVERIFY(found("serviceBanner")->isVisible());

        // The active row and the illustration both show the saved plan.
        QVERIFY(found("plan-balanced") && found("plan-power-saver") && found("plan-high-performance"));
        QVERIFY(found("plan-balanced")->property("active").toBool());
        QVERIFY(!found("plan-power-saver")->property("active").toBool());
        QCOMPARE(found("activePlanName")->property("text").toString(), QString("Balanced"));
        QVERIFY(!found("use-balanced")->isVisible());

        // Using another plan takes effect at once.
        click(found("use-power-saver"));
        QTRY_VERIFY(found("plan-power-saver")->property("active").toBool());
        QCOMPARE(backend.activePlan(), QString("power-saver"));
        QTRY_COMPARE(found("activePlanName")->property("text").toString(), QString("Power saver"));
        QVERIFY(!backend.dirty());
        backend.activatePlan("balanced");
        QTRY_VERIFY(found("plan-balanced")->property("active").toBool());
        shot("plans");

        // Set both source assignments, save, then confirm manual override.
        QTest::keyClick(window, Qt::Key_A);
        auto *automatic = window->findChild<QObject *>("automatic");
        QVERIFY(automatic);
        QTRY_VERIFY(automatic->property("opened").toBool());
        QCOMPARE(found("auto-ac")->property("currentText").toString(), QString("High performance"));
        QCOMPARE(found("auto-battery")->property("currentText").toString(), QString("Power saver"));
        click(found("autoEnabled"));
        QTRY_VERIFY(found("autoEnabled")->property("on").toBool());
        shot("auto-switch");
        click(found("applyAuto"));
        QTRY_VERIFY(!automatic->property("visible").toBool());
        QVERIFY(backend.dirty());
        QCOMPARE(backend.activePlan(), QString("balanced"));
        QTest::keySequence(window, QKeySequence("Ctrl+S"));
        QTRY_COMPARE(backend.activePlan(), QString("power-saver"));
        QTRY_VERIFY(found("planArtwork")->property("source").toUrl().path().endsWith("power-saver.png"));
        click(found("use-balanced"));
        auto *manual = window->findChild<QObject *>("manualPlan");
        QVERIFY(manual);
        QTRY_VERIFY(manual->property("opened").toBool());
        click(found("useManual"));
        QTRY_VERIFY(!manual->property("visible").toBool());
        QTRY_COMPARE(backend.activePlan(), QString("balanced"));
        QVERIFY(!backend.savedConfig().value("autoSwitch").toObject().value("enabled").toBool());

        // A laptop gets a column for each power source.
        QTest::keyClick(window, Qt::Key_2);
        QTRY_VERIFY(found("setting-sleep-battery") && found("setting-sleep-battery")->isVisible());
        auto *batterySleep = found("setting-sleep-battery");
        QCOMPARE(batterySleep->property("currentText").toString(), QString("15 minutes"));
        QVERIFY(found("setting-powerMode-ac"));

        // The plan picker switches both columns. A keyboard selection of
        // a power mode goes into the selected plan's draft.
        auto select = [&](QQuickItem *combo, int key) {
            reveal(combo);
            combo->forceActiveFocus();
            QTest::keyClick(window, Qt::Key(key));
        };
        select(found("planPicker"), Qt::Key_Down);
        QTRY_COMPARE(batterySleep->property("currentText").toString(), QString("10 minutes"));
        select(found("planPicker"), Qt::Key_Up);
        QTRY_COMPARE(batterySleep->property("currentText").toString(), QString("15 minutes"));
        select(found("setting-powerMode-battery"), Qt::Key_Up);
        QTRY_VERIFY(backend.dirty());
        QCOMPARE(PowerConfig::plan(backend.draftConfig(), "balanced").value("battery").toObject().value("powerMode").toString(),
                 QString("power-saver"));
        backend.revert();
        QTRY_VERIFY(!backend.dirty());

        // The list opens below its box, in rows far closer than Material's 48 px.
        QObject *popup = batterySleep->property("popup").value<QObject *>();
        QVERIFY(popup);
        click(batterySleep);
        QTRY_VERIFY(popup->property("opened").toBool());
        auto *list = popup->property("contentItem").value<QQuickItem *>();
        QVERIFY(list);
        QTRY_COMPARE(list->property("count").toInt(), 16);
        QVERIFY(list->property("contentHeight").toReal() / 16 <= 28);
        shot("dropdown");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!popup->property("visible").toBool());

        // A change brings up the save bar; its box says whether saving may
        // restart the shell, and Ctrl+S saves.
        auto *status = found("status");
        backend.setPlanValue("balanced", "battery", "sleep", 1200);
        QTRY_COMPARE(batterySleep->property("currentText").toString(), QString("20 minutes"));
        QCOMPARE(status->property("text").toString(), QString("You have unsaved changes."));
        auto *restartBox = found("restartShell");
        QTRY_VERIFY(restartBox->isVisible());
        QTRY_VERIFY(found("saveBar")->isVisible());
        QVERIFY(found("saveBar")->mapToScene(QPointF()).y() >= window->height() - 65);
        shot("settings");
        QVERIFY(restartBox->property("checked").toBool());
        QTest::mouseClick(window, Qt::LeftButton, {},
                          restartBox->mapToScene(QPointF(10, restartBox->height() / 2)).toPoint());
        QTRY_VERIFY(!backend.restartShell());
        QVERIFY(backend.dirty());
        QTest::keySequence(window, QKeySequence("Ctrl+S"));
        QTRY_VERIFY(!found("saveBar")->isVisible());
        QVERIFY(QFile::exists(PowerConfig::configPath()));
        QVERIFY(!found("restartNow")->isVisible());
        backend.setRestartShell(true);

        // An odd value set from the command line still shows.
        backend.setPlanValue("balanced", "ac", "lock", 420);
        QTRY_COMPARE(found("setting-lock-ac")->property("currentText").toString(), QString("7 minutes"));
        backend.revert();

        // The System page: a laptop's lid among the machine's own settings.
        QTest::keyClick(window, Qt::Key_3);
        QTRY_VERIFY(found("button-lid-battery") && found("button-lid-battery")->isVisible());
        QCOMPARE(found("button-lid-battery")->property("currentText").toString(), QString("Sleep"));
        QCOMPARE(found("button-power-ac")->property("currentText").toString(), QString("Power menu"));
        select(found("button-lid-ac"), Qt::Key_Up);
        QTRY_COMPARE(found("button-lid-ac")->property("currentText").toString(), QString("Shut down"));
        backend.revert();
        QTRY_COMPARE(found("button-lid-ac")->property("currentText").toString(), QString("Lock only"));
        QVERIFY(found("lockScreenDisplayOff")->isVisible());
        QVERIFY(found("restartShellOption")->property("on").toBool());
        shot("system");
        // Appearance is local. The switch should not create a plan draft.
        QVERIFY(found("artwork")->property("on").toBool());
        click(found("artwork"));
        QTRY_VERIFY(!found("artwork")->property("on").toBool());
        QVERIFY(!backend.dirty());
        click(found("artwork"));
        QTRY_VERIFY(found("artwork")->property("on").toBool());

        // A long list stays inside the Awake tab, including app-supplied
        // text that could otherwise be mistaken for rich text.
        QTest::keyClick(window, Qt::Key_4);
        QJsonArray requests;
        for (int i = 0; i < 240; ++i)
            requests.append(QJsonObject{{"app", QString("Player %1").arg(i)},
                                        {"reason", i ? QString("Playing video") : QString("<b>Video</b>") + QString(1400, 'x')}});
        backend.readIdleStatus(QJsonDocument(QJsonObject{{"service","omapower"},{"appInhibitors", requests}}).toJson());
        auto *awake = found("awakeList");
        QVERIFY(awake);
        QTRY_VERIFY(awake->isVisible());
        QTRY_COMPARE(awake->property("count").toInt(), 240);
        QTRY_VERIFY(awake->property("contentHeight").toReal() > awake->height());
        QVERIFY(awake->height() > 0 && awake->height() < window->height());
        QCOMPARE(backend.inhibitors().first().toMap().value("reason").toString().size(), 1024);
        QVERIFY(QMetaObject::invokeMethod(awake, "positionViewAtEnd"));
        QTRY_VERIFY(awake->property("contentY").toReal() > 0);
        QCOMPARE(window->height(), 680);
        shot("awake");
        backend.readIdleStatus(R"({"service":"omapower","appInhibitors":[]})");
        QTRY_COMPARE(awake->property("count").toInt(), 0);

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // N names a new plan; typing in the field doesn't trigger shortcuts.
        auto *nameDialog = window->findChild<QObject *>("nameDialog");
        QTest::keyClick(window, Qt::Key_N);
        QTRY_VERIFY(nameDialog->property("opened").toBool());
        for (const char c : QByteArray("Night 4"))
            QTest::keyClick(window, c);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!nameDialog->property("visible").toBool());
        QCOMPARE(PowerConfig::plan(backend.draftConfig(), "custom-1").value("name").toString(), QString("Night 4"));
        QTRY_COMPARE(found("planPicker")->property("currentText").toString(), QString("Night 4"));

        backend.revert();
        QTest::keyClick(window, Qt::Key_1);
        QTRY_COMPARE(window->property("page").toInt(), 0);
        QTRY_VERIFY(found("planArtwork")->isVisible());
        auto stages = [&]() {
            return found("activeSchedule")->property("stages").value<QJSValue>().toVariant().toList();
        };
        // Screen off and lock on the same deadline are grouped in one step.
        QTRY_COMPARE(stages().size(), 4);
        QCOMPARE(stages().at(2).toMap().value("label").toString(), QString("Lock & screen off"));
        for (const auto &key : PowerConfig::timedKeys())
            backend.setPlanValue("balanced", "battery", key, 0);
        QCOMPARE(stages().size(), 4);  // Still showing saved values.
        backend.save();
        QTRY_COMPARE(stages().size(), 1);
        QCOMPARE(stages().first().toMap().value("label").toString(), QString("No idle timers"));

        // A desktop has one column and no lid.
        Machine::Info desktop;
        desktop.hostname = "tower";
        backend.setMachine(desktop, {"balanced"});
        QTest::keyClick(window, Qt::Key_2);
        QTRY_VERIFY(found("setting-sleep-ac") && found("setting-sleep-ac")->isVisible());
        QTRY_VERIFY(!item(root, "setting-sleep-battery"));
        QCOMPARE(found("source")->property("text").toString(), QString("Plugged in"));

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(OmaPowerTests)
#include "omapower_tests.moc"
