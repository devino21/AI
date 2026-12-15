#pragma once

#include <QFileSystemWatcher>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

#include "applier.h"
#include "machine.h"

// The window's state: this machine, the config as saved, and a draft that the
// window edits. Save writes the draft and puts it into effect; Cancel drops
// it. Choosing the active plan takes effect at once, as in Windows.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString hostname READ hostname NOTIFY machineChanged)
    Q_PROPERTY(bool laptop READ laptop NOTIFY machineChanged)
    Q_PROPERTY(bool hasBattery READ hasBattery NOTIFY machineChanged)
    Q_PROPERTY(bool onBattery READ onBattery NOTIFY machineChanged)
    Q_PROPERTY(int batteryPercent READ batteryPercent NOTIFY machineChanged)
    Q_PROPERTY(bool canHibernate READ canHibernate NOTIFY machineChanged)
    Q_PROPERTY(bool canSuspendThenHibernate READ canSuspendThenHibernate NOTIFY machineChanged)
    Q_PROPERTY(QStringList powerModes READ powerModes NOTIFY machineChanged)

    Q_PROPERTY(QVariantMap saved READ saved NOTIFY draftChanged)
    Q_PROPERTY(QVariantMap draft READ draft NOTIFY draftChanged)
    Q_PROPERTY(QVariantList plans READ plans NOTIFY draftChanged)
    Q_PROPERTY(QString activePlan READ activePlan NOTIFY draftChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY draftChanged)

    Q_PROPERTY(bool serviceInstalled READ serviceInstalled NOTIFY statusChanged)
    Q_PROPERTY(bool serviceEnabled READ serviceEnabled NOTIFY statusChanged)
    Q_PROPERTY(bool powerButtonBound READ powerButtonBound NOTIFY statusChanged)
    Q_PROPERTY(bool stayAwake READ stayAwake NOTIFY statusChanged)
    Q_PROPERTY(bool restartPending READ restartPending NOTIFY statusChanged)
    Q_PROPERTY(bool restartShell READ restartShell NOTIFY draftChanged)

    Q_PROPERTY(QVariantList inhibitors READ inhibitors NOTIFY idleChanged)
    Q_PROPERTY(QString idleError READ idleError NOTIFY idleChanged)
    Q_PROPERTY(bool readingIdle READ readingIdle NOTIFY idleChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY runChanged)
    Q_PROPERTY(QString progress READ progress NOTIFY runChanged)
    Q_PROPERTY(QStringList errors READ errors NOTIFY runChanged)
    Q_PROPERTY(QString loadError READ loadError CONSTANT)

public:
    // `live` lets the backend touch the system: D-Bus, Omarchy's commands, the
    // steps a save runs. The tests make one without, against a temp config.
    explicit Backend(bool live = true, QObject *parent = nullptr);
    // For tests: the machine to show instead of this one.
    void setMachine(const Machine::Info &info, const QStringList &powerModes);

    QString hostname() const { return m_info.hostname; }
    bool laptop() const { return m_info.laptop; }
    bool hasBattery() const { return m_info.hasBattery; }
    bool onBattery() const { return m_info.onBattery; }
    int batteryPercent() const { return m_info.batteryPercent; }
    bool canHibernate() const { return m_info.canHibernate; }
    bool canSuspendThenHibernate() const { return m_info.canSuspendThenHibernate; }
    QStringList powerModes() const { return m_powerModes; }

    QVariantMap saved() const { return m_saved.toVariantMap(); }
    QVariantMap draft() const { return m_draft.toVariantMap(); }
    QVariantList plans() const;
    QString activePlan() const { return PowerConfig::effectivePlanId(m_saved, m_info.source()); }
    QVariantList inhibitors() const { return m_inhibitors; }
    bool readingIdle() const { return m_readingIdle; }
    QString idleError() const { return m_idleError; }
    void readIdleStatus(const QByteArray &data);
    bool dirty() const { return m_draft != m_saved; }

    bool serviceInstalled() const { return m_serviceInstalled; }
    bool serviceEnabled() const { return m_serviceEnabled; }
    bool powerButtonBound() const { return m_powerButtonBound; }
    bool stayAwake() const { return m_stayAwake; }
    bool restartPending() const { return m_restartPending; }
    bool restartShell() const { return Applier::restartShellWanted(m_saved); }

    bool busy() const { return m_runner.running(); }
    QString progress() const { return m_progress; }
    QStringList errors() const { return m_errors; }
    QString loadError() const { return m_loadError; }

    QJsonObject savedConfig() const { return m_saved; }
    QJsonObject draftConfig() const { return m_draft; }

    Q_INVOKABLE void setPlanValue(const QString &planId, const QString &source, const QString &key, const QVariant &value);
    Q_INVOKABLE void setButton(const QString &source, const QString &which, const QString &action);
    Q_INVOKABLE void setLockScreenDisplayOff(int seconds);
    Q_INVOKABLE void setAppsKeepAwake(bool value);
    // Whether a save may restart the shell. A preference about saving, not a
    // setting of the machine, so it's stored at once and never makes a draft.
    Q_INVOKABLE void setRestartShell(bool value);
    Q_INVOKABLE void restartShellNow();
    // Lock, turn the display off, sleep or hibernate right away: the same
    // commands the power button runs.
    Q_INVOKABLE void runNow(const QString &action);

    Q_INVOKABLE void refreshIdle();
    Q_INVOKABLE void setAutoSwitch(bool enabled, const QString &ac, const QString &battery);
    Q_INVOKABLE void activatePlan(const QString &planId);
    Q_INVOKABLE QString createPlan(const QString &name, const QString &basedOn);
    Q_INVOKABLE void renamePlan(const QString &planId, const QString &name);
    Q_INVOKABLE void deletePlan(const QString &planId);
    Q_INVOKABLE void resetPlan(const QString &planId);
    Q_INVOKABLE bool planNameTaken(const QString &name, const QString &exceptPlanId = QString()) const;

    Q_INVOKABLE void save();
    Q_INVOKABLE void revert();
    Q_INVOKABLE void installService();
    Q_INVOKABLE void setStayAwake(bool value);
    Q_INVOKABLE void clearErrors();
    Q_INVOKABLE void refresh();

signals:
    void machineChanged();
    void idleChanged();
    void draftChanged();
    void statusChanged();
    void runChanged();
    // A save, plan switch or install finished; `ok` when nothing failed.
    void applied(bool ok);

private slots:
    void onUPowerChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void setDraft(const QJsonObject &config);
    void setOption(QJsonObject &config, const QString &key, bool value) const;
    void editPlan(const QString &planId, const std::function<void(QJsonObject &)> &edit);
    void commit(const QJsonObject &config);
    void runSteps(const QList<Step> &steps);
    void refreshStatus();
    void loadPowerModes();

    QVariantList m_inhibitors;
    QString m_idleError;
    bool m_readingIdle = false;
    bool m_readAgain = false;
    bool m_live;
    Machine::Info m_info;
    QStringList m_powerModes;
    QJsonObject m_saved;
    QJsonObject m_draft;
    QString m_loadError;

    bool m_serviceInstalled = false;
    bool m_serviceEnabled = false;
    bool m_powerButtonBound = false;
    bool m_stayAwake = false;
    bool m_restartPending = false;

    StepRunner m_runner;
    QString m_progress;
    QStringList m_errors;
    QFileSystemWatcher m_watcher;
};
