#pragma once

#include "health.h"
#include "profilewatch.h"
#include "prewarm.h"
#include <QObject>
#include <functional>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList targets READ targets NOTIFY changed)
    Q_PROPERTY(QVariantList records READ records NOTIFY changed)
    Q_PROPERTY(QVariantList damaged READ damaged NOTIFY changed)
    Q_PROPERTY(QVariantMap details READ details NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString notice READ notice NOTIFY changed)
    Q_PROPERTY(QString operation READ operation NOTIFY changed)
    Q_PROPERTY(int alertMode READ alertMode NOTIFY changed)
    Q_PROPERTY(bool startDashboard READ startDashboard CONSTANT)
    Q_PROPERTY(QString initialUrl READ initialUrl CONSTANT)

public:
    explicit Backend(const QString &url = {}, Stores stores = {}, Prewarm prewarm = {}, Alerts alerts = {},
                     const QString &downloads = {});
    QVariantList targets() const { return m_targets; }
    QVariantList records() const { return m_records; }
    // Records that can't be used, each with its file and problem.
    QVariantList damaged() const { return m_damaged; }
    QVariantMap details() const { return m_details; }
    QString error() const { return m_error; }
    QString notice() const { return m_notice; }
    QString operation() const { return m_operation; }
    QString initialUrl() const { return m_initial; }

    int alertMode() const { return m_alertMode; }
    bool startDashboard() const { return m_dashboard; }
    Q_INVOKABLE void audit();
    Q_INVOKABLE void setAlerts(int mode);
    Q_INVOKABLE void testAlert();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void pausePrewarm(const QString &id, int pid);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void dismiss();
    Q_INVOKABLE void fetch(const QString &url, const QString &previous = {});
    Q_INVOKABLE void install(const QStringList &ids, const QString &verifiedHash, bool restart);
    Q_INVOKABLE void remove(const QString &id, const QString &hash);
    Q_INVOKABLE void copy(const QString &text);
    Q_INVOKABLE void copyPem();
    Q_INVOKABLE void download(const QString &hash, const QString &target, const QString &format);
    Q_INVOKABLE bool openDownloads() const;

signals:
    void changed();
    void installed();
    void downloadFinished(const QString &path, const QString &error);

private:
    struct Result {
        Certificate cert;
        QJsonObject observation;
        QString checkedOrigin;
        bool removed = false;
        QString error, notice;
        QVariantList targets, records, damaged;
        int alertMode = 0;
        bool installed = false;
    };
    void run(const QString &operation, std::function<void(Result &)> job);

    ProfileWatch m_profiles;
    bool m_refreshPending = false;
    Stores m_stores;
    Prewarm m_prewarm;
    Alerts m_alerts;
    QString m_downloads;
    int m_alertMode = 0;
    bool m_dashboard = false;
    Certificate m_cert;
    QJsonObject m_observation;
    QVariantMap m_details;
    QVariantList m_targets, m_records, m_damaged;
    QString m_error, m_notice, m_operation, m_initial;
};
