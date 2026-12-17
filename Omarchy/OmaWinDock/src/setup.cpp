#include "setup.h"

#include "plugin.h"

#include <QJsonDocument>
#include <QJsonObject>


Setup::Setup(QObject *parent) : QObject(parent) {
    m_retry.setSingleShot(true);
}

void Setup::run(Action action) {
    if (m_running) return;
    m_running = true;
    m_steps.clear();
    m_restartAfter = false;

    switch (action) {
    case Action::TurnOn:
        m_steps << [this] {
            emit progress(tr("Installing the dock"));
            // New files in a dock the shell already runs only load with a
            // restart; a dock that isn't running yet loads them as it starts.
            const bool wasEnabled = Plugin::enabled(Plugin::readShellConfig());
            bool changed = false;
            if (const QString error = Plugin::install(&changed); !error.isEmpty()) return fail(error);
            m_restartAfter = changed && wasEnabled;
            next();
        };
        // The shell learns of a new plugin folder by scanning for it.
        m_steps << [this] { command({"omarchy-shell", "-q", "shell", "rescanPlugins"}, [this](int, const QString &) { next(); }); };
        m_steps << [this] {
            emit progress(tr("Switching to OmaWinDock"));
            enablePlugin(1);
        };
        m_steps << [this] {
            if (const QString error = Plugin::menuEntry(true); !error.isEmpty()) return fail(error);
            next();
        };
        // The files may already be new, written by the window as it opened,
        // while the shell still runs an older dock: it says which it runs.
        m_steps << [this] {
            if (m_restartAfter) return next();
            command({"omarchy-shell", "omarchy.dock", "status"}, [this](int code, const QString &output) {
                const QJsonObject reply = QJsonDocument::fromJson(output.toUtf8()).object();
                if (code == 0 && reply.value("dock").toString() == "omawindock"
                    && reply.value("version").toString() != Plugin::bundledVersion())
                    m_restartAfter = true;
                next();
            });
        };
        m_steps << [this] {
            if (!m_restartAfter) return next();
            emit progress(tr("Restarting the Omarchy shell"));
            command({"omarchy-restart-shell"}, [this](int code, const QString &output) {
                if (code != 0) return fail(output.trimmed().isEmpty() ? tr("The Omarchy shell could not restart") : output.trimmed());
                next();
            });
        };
        break;

    case Action::TurnOff:
    case Action::Uninstall:
        m_steps << [this] {
            if (!Plugin::enabled(Plugin::readShellConfig())) return next();
            emit progress(tr("Switching back to Omarchy's dock"));
            command({"omarchy-plugin-disable", Plugin::id}, [this](int code, const QString &output) {
                if (code != 0) return fail(output.trimmed().isEmpty() ? tr("Omarchy's dock could not be turned back on") : output.trimmed());
                next();
            });
        };
        if (action == Action::Uninstall) {
            m_steps << [this] {
                emit progress(tr("Removing the dock"));
                if (const QString error = Plugin::remove(); !error.isEmpty()) return fail(error);
                if (const QString error = Plugin::menuEntry(false); !error.isEmpty()) return fail(error);
                next();
            };
            m_steps << [this] { command({"omarchy-shell", "-q", "shell", "rescanPlugins"}, [this](int, const QString &) { next(); }); };
        }
        break;

    case Action::RestartShell:
        m_steps << [this] {
            emit progress(tr("Restarting the Omarchy shell"));
            command({"omarchy-restart-shell"}, [this](int code, const QString &output) {
                if (code != 0) return fail(output.trimmed().isEmpty() ? tr("The Omarchy shell could not restart") : output.trimmed());
                next();
            });
        };
        break;
    }
    next();
}

// The shell may not have finished scanning for the new folder when it is
// asked to enable it, and says it doesn't know the plugin; it is asked again
// a moment later, a few times.
void Setup::enablePlugin(int attempt) {
    command({"omarchy-plugin-enable", Plugin::id}, [this, attempt](int code, const QString &output) {
        if (code == 0) return next();
        if (output.contains("not known") && attempt < 5) {
            m_retry.disconnect(this);
            connect(&m_retry, &QTimer::timeout, this, [this, attempt] { enablePlugin(attempt + 1); });
            m_retry.start(400 * attempt);
            return;
        }
        fail(output.trimmed().isEmpty() ? tr("The Omarchy shell would not turn OmaWinDock on") : output.trimmed());
    });
}

void Setup::next() {
    if (m_steps.isEmpty()) {
        m_running = false;
        emit finished(true, {});
        return;
    }
    const Step step = m_steps.takeFirst();
    step();
}

void Setup::fail(const QString &error) {
    m_steps.clear();
    m_running = false;
    emit finished(false, error);
}

void Setup::command(const QStringList &argv, std::function<void(int, const QString &)> done) {
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::finished, this, [process, done](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(process->readAll());
        process->deleteLater();
        done(status == QProcess::NormalExit ? code : 1, output);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, done, argv](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        process->deleteLater();
        done(127, tr("%1 is not installed").arg(argv.first()));
    });
    process->start(argv.first(), argv.mid(1));
}
