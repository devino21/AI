#pragma once

#include "stores.h"

// Only the fixed Omarchy user service may be paused. Paths are injectable so
// the workflow test cannot start or stop a real service.
struct Prewarm {
    QString systemctl = "/usr/bin/systemctl";
    QString hyprctl = "/usr/bin/hyprctl";

    int backgroundOwner() const;
    int owner() const;
    void pause(const Stores &stores, const QString &target, int expectedPid) const;
};
