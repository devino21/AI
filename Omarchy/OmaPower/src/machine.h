#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "powerconfig.h"

// What this machine is and how Omarchy is set up on it, read from sysfs,
// D-Bus and config files. Every read is quick (no processes), so the window
// can take it on start; the power profile list, which needs a process, is
// read apart (Machine::powerProfilesCommand).
namespace Machine {

struct Info {
    QString hostname;
    bool laptop = false;
    bool hasBattery = false;
    bool onBattery = false;
    int batteryPercent = -1;
    bool canHibernate = false;
    bool canSuspendThenHibernate = false;

    PowerConfig::Machine kind() const { return {laptop, hasBattery}; }
    QString source() const { return onBattery ? QStringLiteral("battery") : QStringLiteral("ac"); }
};

// Paths are taken from the environment each time, so tests can point HOME
// and XDG_* at a temp dir. OMAPOWER_SYSFS and OMAPOWER_LOGIND_DIRS do the same
// for /sys/class and the logind config directories.
Info probe();

QString pluginsDir();
QString servicePluginDir();
QString shellConfigPath();
QString hyprBindingsPath();
QString powerProfileStateDir();

// The service plugin: its files are in place / it's in shell.json's plugins.
bool serviceInstalled();
bool serviceEnabled();

// Omarchy's lock screen: the user's clone of omarchy.lock that is enabled,
// if any, and how long it waits before turning the display off.
QString lockCloneDir();
int lockScreenDisplayOffSeconds();  // 5 (Omarchy's) when there is no clone

// logind's lid settings as they are in effect now, after every drop-in:
// { battery: <HandleLidSwitch>, ac: <HandleLidSwitchExternalPower> }.
QJsonObject logindLid();
QString logindDropInPath();

bool powerButtonBindingInstalled();

// The running Omarchy shell (Quickshell) as "pid:start", empty when none runs.
// The start is the kernel's, so a restarted shell never matches an old one.
// OMAPOWER_PROC points at another /proc, for tests.
QString shellIdentity();

// A change that only loads when the shell restarts (the lock screen's delay,
// an updated service) and was saved without restarting it. The marker holds
// the shell it was made under; once that shell is gone, nothing is pending.
QString restartMarkerPath();
bool shellRestartPending();
QString markShellRestartPending();  // returns an error, empty on success

// Omarchy's idle block from shell.json, for a first config that keeps what
// the machine does today.
QJsonObject shellIdle();

// The config the app starts from when there is none yet: the built-in plans
// for this kind of machine, with the balanced plan's screensaver and lock
// taken from what Omarchy runs today and the lock screen's current delay.
QJsonObject initialConfig(const Info &info);

}  // namespace Machine
