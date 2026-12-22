#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QNetworkAccessManager>
#include <QProcess>
#include <QHash>
#include <QTimer>
#include <QVariantMap>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap stats MEMBER stats NOTIFY updated)
    Q_PROPERTY(QVariantMap schema MEMBER schema CONSTANT)
    Q_PROPERTY(QVariantMap options MEMBER options NOTIFY edited)
    Q_PROPERTY(bool dirty READ dirty NOTIFY edited)
    Q_PROPERTY(bool pending READ pending NOTIFY updated)
    Q_PROPERTY(QString clientKey READ clientKey NOTIFY updated)
    Q_PROPERTY(QString action MEMBER action NOTIFY updated)
    Q_PROPERTY(QString componentMessage MEMBER componentMessage NOTIFY updated)
    Q_PROPERTY(QString error MEMBER error NOTIFY updated)
    Q_PROPERTY(QVariantMap activity MEMBER activity NOTIFY activityChanged)
    Q_PROPERTY(QVariantMap hostNames MEMBER hostNames NOTIFY namesChanged)
    // What uses the GPU's memory, read while its view is open, and the program being ended.
    Q_PROPERTY(QVariantMap vram MEMBER vram NOTIFY vramChanged)
    Q_PROPERTY(QString ending MEMBER ending NOTIFY vramChanged)
    Q_PROPERTY(int textSize MEMBER textSize NOTIFY updated)
    Q_PROPERTY(bool undoable READ undoable NOTIFY edited)
    Q_PROPERTY(bool redoable READ redoable NOTIFY edited)
  public:
    explicit Backend(QString folder = {}, QString program = {});
    ~Backend() override;
    int textSize = 12;
    QVariantMap stats, schema, options, activity, hostNames, vram;
    QString action, error, componentMessage, ending;
    bool dirty() const { return options != saved; }
    bool pending() const;
    // The API key clients need now, empty when the server takes anyone.
    QString clientKey() const;
    Q_INVOKABLE bool valid(QString key, QVariant value) const;
    bool undoable() const { return !past.isEmpty(); }
    bool redoable() const { return !future.isEmpty(); }
    Q_INVOKABLE void change(QString key, QVariant value);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void reset(bool defaults);
    Q_INVOKABLE bool save();
    Q_INVOKABLE void run(QString command);
    Q_INVOKABLE void monitor(bool active);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void watchVram(bool on);
    Q_INVOKABLE void endProgram(QString key);
    Q_INVOKABLE void copy(QString value);
    Q_INVOKABLE void browse(bool chat);
    Q_INVOKABLE void dismiss() {
        error.clear();
        emit updated();
    }
  signals:
    void updated();
    void activityChanged();
    void namesChanged();
    void edited();
    void line(QString time, QString message);
    void completed(QString command, bool ok);
    void vramChanged();
    void programEnded(QString key, bool ok, QString message);

  private:
    QVariantMap saved, defaults;
    QList<QVariantMap> past, future;
    QString folder, program;
    // The key the running server started with. A newer saved one waits for a restart.
    QString serverKey;
    bool storeKey(const QString &key);
    // Ending a program has a process of its own, so it never looks like a server command.
    QProcess probe, control, journal, meter, ender;
    QTimer timer, throttle, sample;
    QNetworkAccessManager network;
    QNetworkReply *request = nullptr;
    QHash<QString, qint64> lookupAfter;
    void resolvePeers(const QVariantMap &data);
    void readActivity();
    void setActivity(const QVariantMap &data);
    bool running = false, watching = false;
    void readVram();
    void ended(bool ok, QString message);
    void replace(QVariantMap values);
    void append(QString msg, qint64 when = 0);
    void fail(QString msg);
};
