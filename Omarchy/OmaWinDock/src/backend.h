#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "rules.h"
#include "setup.h"

// The settings window's state and work: OmaWinDock's own settings, the
// settings it shares with Omarchy's dock, and whether OmaWinDock is the dock
// the desktop runs. Files are watched and the shell is asked again when the
// window comes back to the front, so nothing polls.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap defaults READ defaults CONSTANT)
    Q_PROPERTY(QString position READ position NOTIFY dockChanged)
    Q_PROPERTY(QString visibility READ visibility NOTIFY dockChanged)
    Q_PROPERTY(QString background READ background NOTIFY dockChanged)
    Q_PROPERTY(QString barEdge READ barEdge NOTIFY dockChanged)
    Q_PROPERTY(QVariantList previewApps READ previewApps NOTIFY dockChanged)
    Q_PROPERTY(QStringList monitors READ monitors NOTIFY monitorsChanged)
    Q_PROPERTY(bool installed READ installed NOTIFY statusChanged)
    Q_PROPERTY(bool enabled READ enabled NOTIFY statusChanged)
    Q_PROPERTY(bool running READ running NOTIFY statusChanged)
    Q_PROPERTY(bool restartNeeded READ restartNeeded NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString progress READ progress NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(int iconSizeMin READ iconSizeMin CONSTANT)
    Q_PROPERTY(int iconSizeMax READ iconSizeMax CONSTANT)

public:
    explicit Backend(QObject *parent = nullptr);

    QVariantMap settings() const { return m_settings; }
    QVariantMap defaults() const { return m_rules.defaults(); }
    QString position() const { return m_position; }
    QString visibility() const { return m_visibility; }
    QString background() const { return m_background; }
    QString barEdge() const { return m_barEdge; }
    QVariantList previewApps() const { return m_previewApps; }
    QStringList monitors() const { return m_monitors; }
    bool installed() const { return m_installed; }
    bool enabled() const { return m_enabled; }
    bool running() const { return m_running; }
    bool restartNeeded() const;
    bool busy() const { return m_setup.running(); }
    QString progress() const { return m_progress; }
    QString error() const { return m_error; }
    QString version() const { return m_rules.release(); }
    int iconSizeMin() const { return m_rules.iconSizeMin(); }
    int iconSizeMax() const { return m_rules.iconSizeMax(); }

    // Changes one of OmaWinDock's settings; the dock follows at once.
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    // Changes a setting shared with Omarchy's dock: position, visibility or
    // background, through `omarchy-dock`, which also keeps Hyprland's blur in
    // step.
    Q_INVOKABLE void setDock(const QString &key, const QString &value);
    Q_INVOKABLE int iconSizePreset(const QString &name) const { return m_rules.iconSizePreset(name); }
    Q_INVOKABLE void resetDefaults();
    Q_INVOKABLE void turnOn();
    Q_INVOKABLE void turnOff();
    Q_INVOKABLE void restartShell();
    Q_INVOKABLE void dismissError();
    // Reads the files again and asks the shell which dock it runs.
    Q_INVOKABLE void refresh();

    // Writes any setting still waiting, as the window closes.
    void flush();

signals:
    void settingsChanged();
    void dockChanged();
    void monitorsChanged();
    void statusChanged();
    void busyChanged();
    void errorChanged();

private:
    void readSettings();
    void readShellConfig();
    void writeSettings();
    void queryShell();
    void queryMonitors();
    void watch();
    void setError(const QString &error);
    void start(Setup::Action action);
    void updatePluginFiles();

    Rules m_rules;
    Setup m_setup;
    QVariantMap m_settings;
    QString m_position = "bottom";
    QString m_visibility = "first-app";
    QString m_background = "auto";
    QString m_barEdge;
    QVariantList m_previewApps;
    QStringList m_monitors;
    bool m_installed = false;
    bool m_enabled = false;
    bool m_running = false;
    bool m_statusKnown = false;
    QString m_runningVersion;
    QString m_progress;
    QString m_error;
    QFileSystemWatcher m_watcher;
    QTimer m_writeTimer;
    QTimer m_reloadTimer;
    int m_queries = 0;
};
