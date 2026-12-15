#include "powerconfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace PowerConfig {

const QStringList &timedKeys() {
    static const QStringList keys{"screensaver", "displayOff", "lock", "sleep"};
    return keys;
}

const QStringList &sleepModes() {
    static const QStringList modes{"suspend", "hibernate", "suspend-then-hibernate"};
    return modes;
}

const QStringList &powerModes() {
    static const QStringList modes{"power-saver", "balanced", "performance"};
    return modes;
}

// "menu" is Omarchy's own: the system menu.
const QStringList &powerButtonActions() {
    static const QStringList actions{"menu", "sleep", "hibernate", "shutdown", "lock", "display-off", "nothing"};
    return actions;
}

// "lock" is logind's ignore: Omarchy locks on lid close by itself (and keeps
// a docked laptop running), so ignoring the switch in logind leaves exactly
// that.
const QStringList &lidActions() {
    static const QStringList actions{"sleep", "hibernate", "shutdown", "lock"};
    return actions;
}

const QStringList &builtinPlanIds() {
    static const QStringList ids{"balanced", "power-saver", "high-performance"};
    return ids;
}

QString configPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/omapower/config.json";
}

namespace {

QJsonObject side(int screensaver, int displayOff, int lock, int sleep, const QString &powerMode) {
    return QJsonObject{
        {"screensaver", screensaver},
        {"displayOff", displayOff},
        {"lock", lock},
        {"sleep", sleep},
        {"sleepMode", "suspend"},
        {"powerMode", powerMode},
    };
}

QString builtinName(const QString &id) {
    if (id == "power-saver") return "Power saver";
    if (id == "high-performance") return "High performance";
    return "Balanced";
}

bool validSeconds(const QJsonValue &value) {
    return value.isDouble() && value.toDouble() >= 0 && value.toDouble() <= kMaxSeconds;
}

QJsonObject normalizeSide(const QJsonObject &in, const QJsonObject &fallback) {
    QJsonObject out;
    for (const QString &key : timedKeys())
        out[key] = validSeconds(in.value(key)) ? in.value(key).toInt() : fallback.value(key).toInt();
    const QString sleepMode = in.value("sleepMode").toString();
    out["sleepMode"] = sleepModes().contains(sleepMode) ? sleepMode : fallback.value("sleepMode").toString();
    const QString powerMode = in.value("powerMode").toString();
    out["powerMode"] = powerModes().contains(powerMode) ? powerMode : fallback.value("powerMode").toString();
    return out;
}

QJsonObject buttonSide(const QJsonObject &in, const QString &lidDefault) {
    const QString power = in.value("power").toString();
    const QString lid = in.value("lid").toString();
    return QJsonObject{
        {"power", powerButtonActions().contains(power) ? power : "menu"},
        {"lid", lidActions().contains(lid) ? lid : lidDefault},
    };
}

}  // namespace

QJsonObject planSettings(const QString &planId, const QString &source, const Machine &machine) {
    // Desktops are left running in balanced and high performance: people keep
    // downloads, builds and remote sessions going on them. Power saver still
    // sleeps them after an hour.
    const bool battery = source == "battery";
    if (planId == "power-saver") {
        if (battery) return side(60, 120, 180, 600, "power-saver");
        return side(300, 600, 600, machine.laptop ? 1200 : 3600, "power-saver");
    }
    if (planId == "high-performance") {
        if (battery) return side(300, 600, 600, 1800, "performance");
        return side(900, 1800, 1800, 0, "performance");
    }
    if (battery) return side(120, 300, 300, 900, "balanced");
    return side(300, 900, 600, machine.laptop ? 1800 : 0, "balanced");
}

QJsonObject builtinPlan(const QString &planId, const Machine &machine) {
    const QString id = builtinPlanIds().contains(planId) ? planId : QStringLiteral("balanced");
    QJsonObject plan{
        {"id", id},
        {"name", builtinName(id)},
        {"builtin", true},
        {"ac", planSettings(id, "ac", machine)},
    };
    // A plan keeps battery settings on a desktop too, so a plan exported from
    // a laptop and imported back loses nothing.
    plan["battery"] = planSettings(id, "battery", machine);
    return plan;
}

QJsonObject defaults(const Machine &machine) {
    QJsonArray plans;
    for (const QString &id : builtinPlanIds())
        plans.append(builtinPlan(id, machine));
    return QJsonObject{
        {"version", kVersion},
        {"activePlan", "balanced"},
        {"autoSwitch", QJsonObject{{"enabled", false}, {"ac", "high-performance"}, {"battery", "power-saver"}}},
        {"plans", plans},
        {"buttons", QJsonObject{
            // Omarchy's own behaviour: the lid suspends on battery and only
            // locks on power (a docked laptop keeps running).
            {"ac", QJsonObject{{"power", "menu"}, {"lid", "lock"}}},
            {"battery", QJsonObject{{"power", "menu"}, {"lid", "sleep"}}},
        }},
        {"lockScreen", QJsonObject{{"displayOff", 5}}},
        {"options", QJsonObject{{"appsKeepAwake", true}, {"restartShell", true}}},
    };
}

QJsonObject normalize(const QJsonObject &config, const Machine &machine) {
    QJsonObject out = defaults(machine);

    QJsonArray plans;
    QStringList seen;
    for (const QJsonValue &value : config.value("plans").toArray()) {
        const QJsonObject in = value.toObject();
        const QString id = in.value("id").toString().trimmed();
        if (id.isEmpty() || seen.contains(id)) continue;
        seen << id;
        const bool builtin = builtinPlanIds().contains(id);
        QString name = in.value("name").toString().trimmed();
        if (name.isEmpty()) name = builtin ? builtinName(id) : id;
        // A plan the user made starts from balanced wherever it lacks a value.
        const QString basis = builtin ? id : QStringLiteral("balanced");
        QJsonObject plan{
            {"id", id},
            {"name", name.left(64)},
            {"builtin", builtin},
            {"ac", normalizeSide(in.value("ac").toObject(), planSettings(basis, "ac", machine))},
            {"battery", normalizeSide(in.value("battery").toObject(), planSettings(basis, "battery", machine))},
        };
        plans.append(plan);
    }
    // The built-in plans are always there, in their place at the top.
    QJsonArray ordered;
    for (const QString &id : builtinPlanIds()) {
        bool found = false;
        for (const QJsonValue &value : plans) {
            if (value.toObject().value("id").toString() == id) {
                ordered.append(value);
                found = true;
            }
        }
        if (!found) ordered.append(builtinPlan(id, machine));
    }
    for (const QJsonValue &value : plans) {
        if (!builtinPlanIds().contains(value.toObject().value("id").toString()))
            ordered.append(value);
    }
    out["plans"] = ordered;

    const QString active = config.value("activePlan").toString();
    out["activePlan"] = plan(out, active).value("id").toString("balanced");

    // Persist IDs, not localized display names. A deleted assignment falls
    // back to its source's built-in plan. Older files stay in manual mode.
    const QJsonObject rules = config.value("autoSwitch").toObject();
    QJsonObject automatic = out.value("autoSwitch").toObject();
    automatic["enabled"] = rules.value("enabled").toBool(false);
    for (const QString &source : {QStringLiteral("ac"), QStringLiteral("battery")}) {
        const QString id = rules.value(source).toString();
        if (!id.isEmpty() && plan(out, id).value("id").toString() == id) automatic[source] = id;
    }
    out["autoSwitch"] = automatic;

    const QJsonObject buttons = config.value("buttons").toObject();
    out["buttons"] = QJsonObject{
        {"ac", buttonSide(buttons.value("ac").toObject(), "lock")},
        {"battery", buttonSide(buttons.value("battery").toObject(), "sleep")},
    };

    const QJsonValue lockDisplay = config.value("lockScreen").toObject().value("displayOff");
    out["lockScreen"] = QJsonObject{{"displayOff", validSeconds(lockDisplay) ? lockDisplay.toInt() : 5}};

    const QJsonObject options = config.value("options").toObject();
    const QJsonValue appsKeepAwake = options.value("appsKeepAwake");
    const QJsonValue restartShell = options.value("restartShell");
    out["options"] = QJsonObject{
        {"appsKeepAwake", appsKeepAwake.isBool() ? appsKeepAwake.toBool() : true},
        {"restartShell", restartShell.isBool() ? restartShell.toBool() : true},
    };
    return out;
}

QJsonObject load(const QString &path, const Machine &machine, QString *error) {
    QFile file(path);
    if (!file.exists()) return defaults(machine);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = file.errorString();
        return defaults(machine);
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QString("%1 isn't valid JSON: %2").arg(path, parseError.errorString());
        return defaults(machine);
    }
    return normalize(doc.object(), machine);
}

bool save(const QString &path, const QJsonObject &config, QString *error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    // A folder that can't take the temporary file fails the save rather than
    // having the config truncated and rewritten in place.
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(config).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

int planIndex(const QJsonObject &config, const QString &planIdOrName) {
    const QJsonArray plans = config.value("plans").toArray();
    for (int i = 0; i < plans.size(); ++i) {
        if (plans[i].toObject().value("id").toString() == planIdOrName) return i;
    }
    for (int i = 0; i < plans.size(); ++i) {
        if (plans[i].toObject().value("name").toString().compare(planIdOrName, Qt::CaseInsensitive) == 0) return i;
    }
    return -1;
}

QJsonObject plan(const QJsonObject &config, const QString &planId) {
    const int index = planIndex(config, planId);
    return index < 0 ? QJsonObject() : config.value("plans").toArray().at(index).toObject();
}

QString effectivePlanId(const QJsonObject &config, const QString &source) {
    const QJsonObject rules = config.value("autoSwitch").toObject();
    if (rules.value("enabled").toBool()) {
        const QString id = rules.value(source).toString();
        if (!id.isEmpty() && plan(config, id).value("id").toString() == id) return id;
    }
    return config.value("activePlan").toString("balanced");
}

void selectManualPlan(QJsonObject &config, const QString &id) {
    QJsonObject rules = config.value("autoSwitch").toObject();
    rules["enabled"] = false;
    config["autoSwitch"] = rules;
    config["activePlan"] = id;
}

QString newPlanId(const QJsonObject &config) {
    for (int n = 1;; ++n) {
        const QString id = QString("custom-%1").arg(n);
        if (planIndex(config, id) < 0) return id;
    }
}

int parseDuration(const QString &input) {
    const QString text = input.trimmed().toLower();
    if (text == "never" || text == "off" || text == "0") return 0;
    bool ok = false;
    const int bare = text.toInt(&ok);
    if (ok) return bare >= 0 && bare <= kMaxSeconds ? bare : -1;

    static const QRegularExpression part("(\\d+)\\s*(h|m|s|min)");
    static const QRegularExpression whole("^(\\s*\\d+\\s*(h|m|s|min)\\s*)+$");
    if (!whole.match(text).hasMatch()) return -1;
    long total = 0;
    auto it = part.globalMatch(text);
    while (it.hasNext()) {
        const auto match = it.next();
        const long n = match.captured(1).toLong();
        const QString unit = match.captured(2);
        total += unit == "h" ? n * 3600 : (unit == "s" ? n : n * 60);
        if (total > kMaxSeconds) return -1;
    }
    return int(total);
}

QString formatDuration(int seconds) {
    if (seconds <= 0) return "never";
    if (seconds < 60) return QString("%1s").arg(seconds);
    const int hours = seconds / 3600;
    const int minutes = (seconds % 3600) / 60;
    const int rest = seconds % 60;
    QString out;
    if (hours) out += QString("%1h").arg(hours);
    if (minutes) out += QString("%1m").arg(minutes);
    if (rest) out += QString("%1s").arg(rest);
    return out;
}

QString summary(const QJsonObject &s) {
    QString sleep = formatDuration(s.value("sleep").toInt());
    if (s.value("sleep").toInt() > 0 && s.value("sleepMode").toString() == "hibernate")
        sleep = "hibernate " + sleep;
    return QString("screensaver %1 · display off %2 · lock %3 · sleep %4 · %5")
        .arg(formatDuration(s.value("screensaver").toInt()),
             formatDuration(s.value("displayOff").toInt()),
             formatDuration(s.value("lock").toInt()),
             sleep,
             s.value("powerMode").toString());
}

}  // namespace PowerConfig
