#pragma once

#include "stores.h"
#include <QJsonObject>

namespace Health {
// One snapshot per HTTPS origin, even when several profiles share the device.
QJsonObject check(const QList<Receipt> &records);
QJsonObject observation(const Certificate &cert);
QVariantList describe(const QList<Receipt> &records, const QList<Target> &targets,
                      const QJsonObject &checks);
QJsonObject read(const QString &file);
void write(const QString &file, const QJsonObject &data);
}

struct Alerts {
    QString systemctl = "/usr/bin/systemctl";
    QString omarchy = "/usr/bin/omarchy";
    int mode(const Stores &stores) const;
    void configure(const Stores &stores, int mode) const;
    void send(const QString &message) const;
    QVariantMap run(const Stores &stores) const;
};
