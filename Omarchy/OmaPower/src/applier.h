#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <functional>

#include "machine.h"

// Puts a saved config into effect on this machine, a step at a time:
//
//   power mode       Omarchy's per-source power profile (omarchy-powerprofiles-set,
//                    or its state file for the source the machine isn't on)
//   lock screen      the delay in the user's clone of omarchy.lock, cloning it
//                    first when there is none; the shell restarts to load it,
//                    or, when restarting is turned off, the restart is left
//                    pending (Machine::shellRestartPending) for the user
//   lid              a logind drop-in, written through pkexec (asks for a password)
//   power button     a binding in hypr/bindings.lua that hands the key to
//                    `omapower press power`
//   service          the idle service plugin, from the copy inside the binary
//
// Idle timeouts need no step: the service reads the config file itself.
// A step is a command or a function; the runner goes on after a failed step
// and reports every failure at the end, so one refused password doesn't undo
// the rest.
struct Step {
    QString label;
    QStringList command;                // run when set
    std::function<QString()> action;    // or this: returns an error, empty on success
    bool restartsShell = false;
};

namespace Applier {

// The steps that take the machine from what it runs now to `config`.
// `availableProfiles` is what omarchy-powerprofiles-list printed; empty skips
// power modes. `restartShell` decides what happens when a change only loads
// with a new shell: restart it now, or leave a pending restart for later.
QList<Step> changes(const QJsonObject &config, const Machine::Info &info, const QStringList &availableProfiles,
                    bool restartShell);

// Installs or updates the service plugin and enables it (`omapower setup`).
// With `powerButton`, also routes the power key through OmaPower.
QList<Step> setup(const Machine::Info &info, bool powerButton, bool restartShell);

// Restarts the shell now, for a restart that was left pending.
QList<Step> restartShellNow();
// The config's choice, on unless it says otherwise.
bool restartShellWanted(const QJsonObject &config);
// Takes it all back out (`omapower uninstall`): the plugin, the binding, the
// logind drop-in. The config file stays.
QList<Step> uninstall();

// Manage our entry in the user’s Omarchy menu without replacing other entries.
QString menuEntry(bool install);

// Writes the service plugin's files from the binary. Returns an error, empty
// on success; `changed` says whether any file was new or different.
QString installServiceFiles(bool *changed);

// The binding block for bindings.lua, and the file with it added or removed.
QString powerButtonBlock(const QString &program);
QString withPowerButtonBlock(const QString &bindings, const QString &program);
QString withoutPowerButtonBlock(const QString &bindings);

// A lock clone's Service.qml with the blank delay set; empty when the file
// doesn't have the lines to change.
QString patchedLockService(const QString &source, int seconds);

// The logind drop-in for these lid actions, or empty when they are Omarchy's
// own and the drop-in should go.
QString logindDropIn(const QJsonObject &buttons);
QString logindValue(const QString &lidAction);

// The command a power button action runs, empty for "nothing".
QStringList powerButtonCommand(const QString &action);

QString omapowerProgram();
QStringList powerProfilesCommand();

}  // namespace Applier

class StepRunner : public QObject {
    Q_OBJECT

public:
    explicit StepRunner(QObject *parent = nullptr) : QObject(parent) {}

    void start(const QList<Step> &steps);
    bool running() const { return m_running; }
    // Runs the steps and returns when they're done (for the CLI).
    QStringList runAndWait(const QList<Step> &steps);

signals:
    void progress(const QString &label);
    void finished(const QStringList &errors);

private:
    void next();

    QList<Step> m_steps;
    QStringList m_errors;
    QProcess *m_process = nullptr;
    bool m_running = false;
};
