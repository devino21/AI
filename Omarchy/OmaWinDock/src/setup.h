#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>
#include <functional>

// Switches the desktop between OmaWinDock and Omarchy's own dock, one step
// at a time and off the GUI thread's back: every command runs as an
// asynchronous process, so the window stays responsive and the command line
// waits on the same steps through its event loop.
class Setup : public QObject {
    Q_OBJECT

public:
    enum class Action {
        TurnOn,       // install the plugin, enable it in place of omarchy.dock, add the menu entry
        TurnOff,      // give the desktop back to Omarchy's dock
        Uninstall,    // turn off, then remove the plugin and the menu entry
        RestartShell  // load a newer dock into the running shell
    };

    explicit Setup(QObject *parent = nullptr);

    bool running() const { return m_running; }
    void run(Action action);

signals:
    void progress(const QString &message);
    void finished(bool ok, const QString &error);

private:
    using Step = std::function<void()>;

    void next();
    void fail(const QString &error);
    void command(const QStringList &argv, std::function<void(int code, const QString &output)> done);
    void enablePlugin(int attempt);

    QList<Step> m_steps;
    bool m_running = false;
    bool m_restartAfter = false;
    QTimer m_retry;
};
