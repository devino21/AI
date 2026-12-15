#include "backend.h"

#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <QProcess>
#include <QStandardPaths>

#include "powerconfig.h"

namespace {

QString stayAwakeDir() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/omarchy/indicators";
}

}  // namespace

Backend::Backend(bool live, QObject *parent) : QObject(parent), m_live(live) {
    m_info = live ? Machine::probe() : Machine::Info{};

    connect(this, &Backend::machineChanged, this, &Backend::draftChanged);
    const QString path = PowerConfig::configPath();
    QJsonObject config = QFile::exists(path) ? PowerConfig::load(path, m_info.kind(), &m_loadError)
                                             : Machine::initialConfig(m_info);
    m_saved = config;
    m_draft = config;

    connect(&m_runner, &StepRunner::progress, this, [this](const QString &label) {
        m_progress = label;
        emit runChanged();
    });
    connect(&m_runner, &StepRunner::finished, this, [this](const QStringList &errors) {
        m_progress.clear();
        m_errors = errors;
        refreshStatus();
        refreshIdle();
        emit runChanged();
        emit applied(errors.isEmpty());
    });

    if (live) {
        // The power source flips when the charger goes in or out; UPower says
        // so, and the window follows without polling.
        QDBusConnection::systemBus().connect("org.freedesktop.UPower", "/org/freedesktop/UPower",
                                             "org.freedesktop.DBus.Properties", "PropertiesChanged", this,
                                             SLOT(onUPowerChanged(QString, QVariantMap, QStringList)));
        // Stay awake, the service's state and the power button binding are
        // all files Omarchy or another OmaPower can change meanwhile.
        QDir().mkpath(stayAwakeDir());
        m_watcher.addPath(stayAwakeDir());
        // A restart left pending by the command line shows here too.
        const QString markers = QFileInfo(Machine::restartMarkerPath()).absolutePath();
        QDir().mkpath(markers);
        m_watcher.addPath(markers);
        const QString plugins = Machine::pluginsDir();
        if (QDir(plugins).exists()) m_watcher.addPath(plugins);
        if (QFile::exists(Machine::shellConfigPath())) m_watcher.addPath(Machine::shellConfigPath());
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &Backend::refreshStatus);
        connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &file) {
            // An atomic save replaces the file, which drops it from the watch.
            if (!m_watcher.files().contains(file) && QFile::exists(file)) m_watcher.addPath(file);
            refreshStatus();
        });
        loadPowerModes();
    }
    refreshStatus();
    refreshIdle();
}

void Backend::setMachine(const Machine::Info &info, const QStringList &powerModes) {
    m_info = info;
    m_powerModes = powerModes;
    setDraft(PowerConfig::normalize(m_draft, m_info.kind()));
    emit machineChanged();
}

void Backend::loadPowerModes() {
    auto *process = new QProcess(this);
    connect(process, &QProcess::finished, this, [this, process](int code, QProcess::ExitStatus) {
        if (code == 0) {
            m_powerModes = QString::fromUtf8(process->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
            emit machineChanged();
        }
        process->deleteLater();
    });
    connect(process, &QProcess::errorOccurred, process, &QObject::deleteLater);
    process->start(Applier::powerProfilesCommand().first(), Applier::powerProfilesCommand().mid(1));
}

void Backend::onUPowerChanged(const QString &, const QVariantMap &, const QStringList &) {
    refresh();
}

void Backend::refresh() {
    if (m_live) {
        m_info = Machine::probe();
        // A command-line edit while the window was away must not replace
        // an unsaved draft.
        if (!dirty() && !busy() && QFile::exists(PowerConfig::configPath())) {
            QString error;
            const auto fresh = PowerConfig::load(PowerConfig::configPath(), m_info.kind(), &error);
            if (error.isEmpty()) m_saved = m_draft = fresh;
        }
        emit machineChanged();
        refreshIdle();
    }
    refreshStatus();
}

void Backend::refreshStatus() {
    m_serviceInstalled = Machine::serviceInstalled();
    m_serviceEnabled = Machine::serviceEnabled();
    m_powerButtonBound = Machine::powerButtonBindingInstalled();
    m_stayAwake = QFile::exists(stayAwakeDir() + "/stay-awake");
    m_restartPending = Machine::shellRestartPending();
    emit statusChanged();
}

QVariantList Backend::plans() const {
    QVariantList out;
    for (const QJsonValue &value : m_draft.value("plans").toArray())
        out << value.toObject().toVariantMap();
    return out;
}

void Backend::setDraft(const QJsonObject &config) {
    if (config == m_draft) return;
    m_draft = config;
    emit draftChanged();
}

void Backend::editPlan(const QString &planId, const std::function<void(QJsonObject &)> &edit) {
    const int index = PowerConfig::planIndex(m_draft, planId);
    if (index < 0) return;
    QJsonObject next = m_draft;
    QJsonArray plans = next.value("plans").toArray();
    QJsonObject plan = plans[index].toObject();
    edit(plan);
    plans[index] = plan;
    next["plans"] = plans;
    setDraft(PowerConfig::normalize(next, m_info.kind()));
}

void Backend::setPlanValue(const QString &planId, const QString &source, const QString &key, const QVariant &value) {
    if (source != "ac" && source != "battery") return;
    editPlan(planId, [&](QJsonObject &plan) {
        QJsonObject side = plan.value(source).toObject();
        side[key] = QJsonValue::fromVariant(value);
        plan[source] = side;
    });
}

void Backend::setButton(const QString &source, const QString &which, const QString &action) {
    if ((source != "ac" && source != "battery") || (which != "power" && which != "lid")) return;
    QJsonObject next = m_draft;
    QJsonObject buttons = next.value("buttons").toObject();
    QJsonObject side = buttons.value(source).toObject();
    side[which] = action;
    buttons[source] = side;
    next["buttons"] = buttons;
    setDraft(PowerConfig::normalize(next, m_info.kind()));
}

void Backend::setLockScreenDisplayOff(int seconds) {
    QJsonObject next = m_draft;
    next["lockScreen"] = QJsonObject{{"displayOff", seconds}};
    setDraft(PowerConfig::normalize(next, m_info.kind()));
}

void Backend::setOption(QJsonObject &config, const QString &key, bool value) const {
    QJsonObject options = config.value("options").toObject();
    options[key] = value;
    config["options"] = options;
}

void Backend::setAppsKeepAwake(bool value) {
    QJsonObject next = m_draft;
    setOption(next, "appsKeepAwake", value);
    setDraft(PowerConfig::normalize(next, m_info.kind()));
}

void Backend::setRestartShell(bool value) {
    if (restartShell() == value) return;
    setOption(m_saved, "restartShell", value);
    setOption(m_draft, "restartShell", value);
    QString error;
    if (!PowerConfig::save(PowerConfig::configPath(), m_saved, &error)) {
        m_errors = {QString("Couldn't save: %1").arg(error)};
        emit runChanged();
    }
    emit draftChanged();
}

void Backend::runNow(const QString &action) {
    static const QStringList allowed{"lock", "display-off", "sleep", "hibernate"};
    if (!m_live || !allowed.contains(action)) return;
    const QStringList command = Applier::powerButtonCommand(action);
    if (!command.isEmpty()) QProcess::startDetached(command.first(), command.mid(1));
}

void Backend::restartShellNow() {
    if (!m_live || busy()) return;
    runSteps(Applier::restartShellNow());
}

void Backend::setAutoSwitch(bool enabled, const QString &ac, const QString &battery) {
    if (busy() || PowerConfig::planIndex(m_draft, ac) < 0 || PowerConfig::planIndex(m_draft, battery) < 0) return;
    auto next = m_draft;
    if (!enabled && m_saved.value("autoSwitch").toObject().value("enabled").toBool())
        next["activePlan"] = activePlan();
    next["autoSwitch"] = QJsonObject{{"enabled", enabled}, {"ac", ac}, {"battery", battery}};
    setDraft(PowerConfig::normalize(next, m_info.kind()));
}

void Backend::activatePlan(const QString &planId) {
    if (PowerConfig::planIndex(m_draft, planId) < 0 || busy()) return;
    QJsonObject draft = m_draft;
    PowerConfig::selectManualPlan(draft, planId);
    if (PowerConfig::planIndex(m_saved, planId) >= 0) {
        // Only the choice of plan is saved; edits still waiting stay a draft.
        QJsonObject saved = m_saved;
        PowerConfig::selectManualPlan(saved, planId);
        setDraft(draft);
        commit(saved);
    } else {
        // A plan made in this draft has to be saved with it to be used.
        setDraft(draft);
        commit(draft);
    }
}

QString Backend::createPlan(const QString &name, const QString &basedOn) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || planNameTaken(trimmed)) return {};
    const int basis = qMax(0, PowerConfig::planIndex(m_draft, basedOn));
    QJsonObject plan = m_draft.value("plans").toArray().at(basis).toObject();
    const QString id = PowerConfig::newPlanId(m_draft);
    plan["id"] = id;
    plan["name"] = trimmed;
    plan["builtin"] = false;
    QJsonObject next = m_draft;
    QJsonArray plans = next.value("plans").toArray();
    plans.append(plan);
    next["plans"] = plans;
    setDraft(PowerConfig::normalize(next, m_info.kind()));
    return id;
}

bool Backend::planNameTaken(const QString &name, const QString &exceptPlanId) const {
    for (const QJsonValue &value : m_draft.value("plans").toArray()) {
        const QJsonObject plan = value.toObject();
        if (plan.value("id").toString() != exceptPlanId
            && plan.value("name").toString().compare(name.trimmed(), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

void Backend::renamePlan(const QString &planId, const QString &name) {
    if (name.trimmed().isEmpty() || planNameTaken(name, planId)) return;
    editPlan(planId, [&](QJsonObject &plan) { plan["name"] = name.trimmed(); });
}

void Backend::deletePlan(const QString &planId) {
    const int index = PowerConfig::planIndex(m_draft, planId);
    if (index < 0) return;
    QJsonObject next = m_draft;
    QJsonArray plans = next.value("plans").toArray();
    if (plans.at(index).toObject().value("builtin").toBool()) return;
    plans.removeAt(index);
    next["plans"] = plans;
    if (next.value("activePlan").toString() == planId) next["activePlan"] = "balanced";
    setDraft(PowerConfig::normalize(next, m_info.kind()));
}

void Backend::resetPlan(const QString &planId) {
    editPlan(planId, [&](QJsonObject &plan) {
        const QString basis = plan.value("builtin").toBool() ? planId : QStringLiteral("balanced");
        plan["ac"] = PowerConfig::planSettings(basis, "ac", m_info.kind());
        plan["battery"] = PowerConfig::planSettings(basis, "battery", m_info.kind());
    });
}

void Backend::save() {
    if (busy()) return;
    commit(m_draft);
}

void Backend::revert() {
    QJsonObject next = m_saved;
    setDraft(next);
}

void Backend::commit(const QJsonObject &config) {
    QString error;
    if (!PowerConfig::save(PowerConfig::configPath(), config, &error)) {
        m_errors = {QString("Couldn't save: %1").arg(error)};
        emit runChanged();
        emit applied(false);
        return;
    }
    m_saved = config;
    emit draftChanged();
    if (!m_live) {
        emit applied(true);
        return;
    }
    runSteps(Applier::changes(m_saved, m_info, m_powerModes, Applier::restartShellWanted(m_saved)));
}

void Backend::runSteps(const QList<Step> &steps) {
    m_errors.clear();
    if (steps.isEmpty()) {
        emit runChanged();
        emit applied(true);
        return;
    }
    m_runner.start(steps);
    emit runChanged();
}

void Backend::installService() {
    if (!m_live || busy()) return;
    // The first save of a config made from defaults happens here too, so the
    // service starts on the plan the window shows.
    if (!QFile::exists(PowerConfig::configPath())) PowerConfig::save(PowerConfig::configPath(), m_saved);
    runSteps(Applier::setup(m_info, false, Applier::restartShellWanted(m_saved)));
}

void Backend::setStayAwake(bool value) {
    if (!m_live) {
        m_stayAwake = value;
        emit statusChanged();
        return;
    }
    QProcess::startDetached("omarchy", {"toggle", "idle", value ? "stay-awake" : "allow-idle"});
}

void Backend::clearErrors() {
    m_errors.clear();
    emit runChanged();
}

// The plugin is the owner of ScreenSaver requests. Query it on focus, on
// entering Awake, and on demand. Don't keep a second inhibition service or
// persist app names / reasons in the config.
void Backend::refreshIdle() {
    if (!m_live) return;
    if (m_readingIdle) {
        m_readAgain = true;
        return;
    }
    m_readingIdle = true;
    emit idleChanged();
    auto *process = new QProcess(this);
    const auto finish = [this, process](bool ok) {
        m_readingIdle = false;
        readIdleStatus(ok ? process->readAllStandardOutput() : QByteArray());
        process->deleteLater();
        if (m_readAgain) {
            m_readAgain = false;
            refreshIdle();
        }
    };
    connect(process, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) {
        finish(status == QProcess::NormalExit && code == 0);
    });
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) finish(false);
    });
    QTimer::singleShot(3500, process, &QProcess::kill);
    process->start("omarchy-shell", {"idle", "status"});
}

void Backend::readIdleStatus(const QByteArray &data) {
    const auto status = QJsonDocument::fromJson(data).object();
    m_idleError.clear();
    m_inhibitors.clear();
    if (status.value("service").toString() != "omapower" || !status.value("appInhibitors").isArray()) {
        m_idleError = tr("Cannot read requests from the OmaPower idle service. Check the service and refresh.");
    } else {
        for (const auto &request : status.value("appInhibitors").toArray()) {
            if (!request.isObject()) continue;
            const auto item = request.toObject();
            const QString name = item.value("app").toString().simplified().left(512);
            const QString reason = item.value("reason").toString().simplified().left(1024);
            m_inhibitors.append(QVariantMap{{"app", name}, {"reason", reason}});
        }
    }
    emit idleChanged();
}
