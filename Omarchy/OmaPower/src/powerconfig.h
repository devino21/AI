#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

// OmaPower's settings for one machine, as ~/.config/omapower/config.json holds
// them. Every machine keeps its own file, so a laptop and a desktop are set up
// independently; `omapower export` and `import` move plans between them.
//
//   version        2
//   activePlan     the manual plan id
//   autoSwitch     { enabled, ac, battery }   plan IDs per source when enabled
//   plans          [{ id, name, builtin, ac: {…}, battery: {…} }]
//                  each side: screensaver, displayOff, lock, sleep  (seconds, 0 = never)
//                             sleepMode   suspend | hibernate | suspend-then-hibernate
//                             powerMode   power-saver | balanced | performance
//   buttons        { ac: { power, lid }, battery: { power, lid } }
//   lockScreen     { displayOff }  seconds on the lock screen before the display goes dark, 0 = never
//   options        { appsKeepAwake, restartShell }   restartShell: may OmaPower restart
//                  the shell when a change needs it, or leave that to the user
//
// The idle service in plugin/ reads the same file (OmaModel.js), so the two
// must agree on these names.
namespace PowerConfig {

inline constexpr int kVersion = 2;
inline constexpr int kMaxSeconds = 86400;

// The timed settings of a plan, in the order the window shows them.
const QStringList &timedKeys();
const QStringList &sleepModes();
const QStringList &powerModes();
const QStringList &powerButtonActions();
const QStringList &lidActions();
const QStringList &builtinPlanIds();

struct Machine {
    bool laptop = false;
    bool hasBattery = false;
};

QString configPath();

// A plan's defaults for a built-in id ("balanced", "power-saver",
// "high-performance"), different for a laptop and a desktop: a desktop never
// sleeps on its own in the balanced plan. Unknown ids get balanced.
QJsonObject planSettings(const QString &planId, const QString &source, const Machine &machine);
QJsonObject builtinPlan(const QString &planId, const Machine &machine);
QJsonObject defaults(const Machine &machine);

// A config with every key present and every value valid, whatever was read:
// missing plans are put back, unknown values replaced by the plan's default.
// Plans the user made are kept.
QJsonObject normalize(const QJsonObject &config, const Machine &machine);

QJsonObject load(const QString &path, const Machine &machine, QString *error = nullptr);
bool save(const QString &path, const QJsonObject &config, QString *error = nullptr);

int planIndex(const QJsonObject &config, const QString &planIdOrName);
QJsonObject plan(const QJsonObject &config, const QString &planId);
QString effectivePlanId(const QJsonObject &config, const QString &source);
void selectManualPlan(QJsonObject &config, const QString &id);
QString newPlanId(const QJsonObject &config);

// "10m", "1h", "90s", "1h30m", "never", "0", a bare number of seconds.
// Returns -1 when it can't be read.
int parseDuration(const QString &text);
// The short English form the CLI prints: "never", "45s", "10m", "1h", "1h30m".
QString formatDuration(int seconds);

// One line about a plan on a source, for the plan list and the CLI.
QString summary(const QJsonObject &sourceSettings);

}  // namespace PowerConfig
