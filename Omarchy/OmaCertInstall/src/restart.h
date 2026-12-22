#pragma once

#include "prewarm.h"

// One entry per browser process, even when several profiles were selected.
struct Restart {
    QString name, launcher;
    QStringList arguments;
    static Restart stop(const Stores &stores, const Prewarm &prewarm, const QVariantMap &reviewed);
    bool reopen() const;
};
