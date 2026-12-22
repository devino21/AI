#pragma once

#include "certificate.h"
#include <QList>

struct Target {
    QString id, name, profile, icon, database;
    // Zero means unlocked, positive values identify the owner. Some locks
    // have no associated PID. Never guess that a failed probe means ready.
    static constexpr int UnknownOwner = -1;
    static constexpr int ProbeFailed = -2;
    int lockPid = 0;
    bool running() const { return lockPid > 0 || lockPid == UnknownOwner; }
    bool shared = false;
    QString reason{};
    bool ready() const;
    QString label() const;
    QString browserLauncher(const QString &executable) const;
    QVariantMap details() const;
};

struct Receipt {
    QString target, label, database;
    Certificate cert;
    QVariantMap details() const;
};

// A record in the local history that can't be used, and what to do about it.
struct DamagedRecord {
    QString file, problem;
    QVariantMap details() const { return {{"file", file}, {"problem", problem}}; }
};

class Stores {
public:
    Stores();
    Stores(QString config, QString home, QString data);
    QList<Target> discover() const;
    QString dataPath() const { return data; }
    static bool compatible(const QString &database);
    static QString rule(const Receipt &receipt, const QList<Target> &targets);
    // The records that can be used. The others go to damaged, so one bad file
    // never hides the rest or blocks removing them.
    QList<Receipt> receipts(QList<DamagedRecord> *damaged = nullptr) const;
    Target target(const QString &id) const;
    void install(const Certificate &cert, const Target &target) const;
    void remove(const QString &sha256, const QString &id) const;

private:
    QString config, home, data;
    bool scanDesktop = false;
    QString receiptFile(const QString &id, const QString &sha256) const;
    void change(const Certificate &cert, const Target &target, bool removing) const;
};
