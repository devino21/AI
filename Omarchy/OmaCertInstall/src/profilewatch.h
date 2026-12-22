#pragma once

#include <QObject>
#include <QSocketNotifier>
#include <QTimer>
#include <QVariantList>

// Linux file notifications tell us when to recheck the database lock. No
// browser process, window or file name alone decides whether a write is safe.
class ProfileWatch : public QObject {
    Q_OBJECT

public:
    ProfileWatch();
    ~ProfileWatch() override;
    void follow(const QVariantList &targets, const QString &data);

signals:
    void activity();

private:
    void drain();
    int m_fd = -1;
    QSocketNotifier m_notifier{QSocketNotifier::Read};
    QTimer m_debounce;
    QStringList m_dirs;
};
