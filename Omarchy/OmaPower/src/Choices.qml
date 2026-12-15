import QtQuick

// The words for every value the window shows, and the lists its drop-downs
// offer. One place, so the plan list, the settings and the buttons page say
// the same thing for the same value.
QtObject {
    id: choices

    // The same steps Windows offers, Never last.
    readonly property var timeoutSteps: [60, 120, 180, 300, 600, 900, 1200, 1500, 1800, 2700, 3600, 7200, 10800, 14400, 18000]
    readonly property var lockScreenSteps: [5, 10, 15, 30, 60, 120, 300, 600]

    function durationText(seconds) {
        // Reading the language makes every binding that shows a duration
        // follow a switch.
        var language = translator.language
        var s = Math.floor(Number(seconds) || 0)
        if (s <= 0) return qsTr("Never")
        if (s < 60) return qsTr("%Ln seconds", "", s)
        if (s % 3600 === 0) return qsTr("%Ln hours", "", s / 3600)
        if (s < 3600 && s % 60 === 0) return qsTr("%Ln minutes", "", s / 60)
        var hours = Math.floor(s / 3600)
        var minutes = Math.floor((s % 3600) / 60)
        var rest = s % 60
        if (rest === 0) return qsTr("%1 h %2 min").arg(hours).arg(minutes)
        return qsTr("%1 min %2 s").arg(hours * 60 + minutes).arg(rest)
    }

    // [{ value, text }] for a drop-down: the steps, the current value when it
    // isn't one of them (set by hand or with the command line), then Never.
    function durations(steps, current) {
        var values = steps.slice()
        var now = Math.floor(Number(current) || 0)
        if (now > 0 && values.indexOf(now) < 0) {
            values.push(now)
            values.sort(function(a, b) { return a - b })
        }
        var out = []
        for (let i = 0; i < values.length; i++)
            out.push({ value: values[i], text: durationText(values[i]) })
        out.push({ value: 0, text: durationText(0) })
        return out
    }

    function powerModeText(mode) {
        var language = translator.language
        if (mode === "power-saver") return qsTr("Power saver")
        if (mode === "performance") return qsTr("Performance")
        return qsTr("Balanced")
    }

    // The modes power-profiles-daemon offers here, and the current one in
    // case the plan came from a machine that has more.
    function powerModes(available, current) {
        var out = []
        var all = ["power-saver", "balanced", "performance"]
        for (let i = 0; i < all.length; i++) {
            if (available.indexOf(all[i]) >= 0 || all[i] === current)
                out.push({ value: all[i], text: powerModeText(all[i]) })
        }
        return out
    }

    function sleepModeText(mode) {
        var language = translator.language
        if (mode === "hibernate") return qsTr("Hibernate")
        if (mode === "suspend-then-hibernate") return qsTr("Sleep, then hibernate")
        return qsTr("Sleep")
    }

    function sleepModes(canHibernate, canSuspendThenHibernate, current) {
        var out = [{ value: "suspend", text: sleepModeText("suspend") }]
        if (canHibernate || current === "hibernate")
            out.push({ value: "hibernate", text: sleepModeText("hibernate") })
        if (canSuspendThenHibernate || current === "suspend-then-hibernate")
            out.push({ value: "suspend-then-hibernate", text: sleepModeText("suspend-then-hibernate") })
        return out
    }

    function powerButtonText(action) {
        var language = translator.language
        if (action === "sleep") return qsTr("Sleep")
        if (action === "hibernate") return qsTr("Hibernate")
        if (action === "shutdown") return qsTr("Shut down")
        if (action === "lock") return qsTr("Lock the screen")
        if (action === "display-off") return qsTr("Turn off the display")
        if (action === "nothing") return qsTr("Do nothing")
        return qsTr("Power menu")
    }

    function powerButtonActions(canHibernate, current) {
        var all = ["menu", "sleep", "hibernate", "shutdown", "lock", "display-off", "nothing"]
        var out = []
        for (let i = 0; i < all.length; i++) {
            if (all[i] === "hibernate" && !canHibernate && current !== "hibernate") continue
            out.push({ value: all[i], text: powerButtonText(all[i]) })
        }
        return out
    }

    function lidText(action) {
        var language = translator.language
        if (action === "sleep") return qsTr("Sleep")
        if (action === "hibernate") return qsTr("Hibernate")
        if (action === "shutdown") return qsTr("Shut down")
        return qsTr("Lock only")
    }

    function lidActions(canHibernate, current) {
        var all = ["sleep", "hibernate", "shutdown", "lock"]
        var out = []
        for (let i = 0; i < all.length; i++) {
            if (all[i] === "hibernate" && !canHibernate && current !== "hibernate") continue
            out.push({ value: all[i], text: lidText(all[i]) })
        }
        return out
    }

    // A built-in plan still called by its English name is shown in the
    // user's language; a name the user gave is theirs.
    function planName(plan) {
        var language = translator.language
        if (!plan) return ""
        if (plan.builtin && plan.id === "balanced" && plan.name === "Balanced") return qsTr("Balanced")
        if (plan.builtin && plan.id === "power-saver" && plan.name === "Power saver") return qsTr("Power saver")
        if (plan.builtin && plan.id === "high-performance" && plan.name === "High performance") return qsTr("High performance")
        return plan.name
    }

    // The short form the comparison table and timeline use: "15 min", "2 min 30 s", "1 h".
    function shortDuration(seconds) {
        var language = translator.language
        var s = Math.floor(Number(seconds) || 0)
        if (s <= 0) return qsTr("never")
        if (s < 60) return qsTr("%1 s").arg(s)
        if (s >= 3600 && s % 60 !== 0) return durationText(s)
        if (s < 3600) {
            const minutes = Math.floor(s / 60)
            return s % 60 === 0 ? qsTr("%1 min").arg(minutes) : qsTr("%1 min %2 s").arg(minutes).arg(s % 60)
        }
        var hours = Math.floor(s / 3600)
        var rest = Math.floor((s % 3600) / 60)
        return rest === 0 ? qsTr("%1 h").arg(hours) : qsTr("%1 h %2 min").arg(hours).arg(rest)
    }

    // The icon and color family of a plan: the built-in ones have their own.
    function planIcon(plan) {
        if (!plan || !plan.builtin) return "custom"
        if (plan.id === "power-saver") return "saver"
        if (plan.id === "high-performance") return "performance"
        return "balanced"
    }

    function planKind(plan) {
        return plan && plan.builtin ? plan.id : "custom"
    }

    function powerModeIcon(mode) {
        if (mode === "power-saver") return "saver"
        if (mode === "performance") return "performance"
        return "balanced"
    }

    function planOptions(list) {
        return list.map(function(p) { return { value: p.id, text: choices.planName(p) } })
    }

    function sourceName(source) {
        return source === "battery" ? qsTr("On battery") : qsTr("Plugged in")
    }

    // An ordered sequence of deadlines. Timers with the same value share
    // one position, including when all four actions are simultaneous.
    function steps(side, preview) {
        if (!side) return []
        const actions = [
            { key: "screensaver", icon: "screensaver", label: qsTr("Screensaver") },
            { key: "lock", icon: "lock", label: qsTr("Lock") },
            { key: "displayOff", icon: "monitorOff", label: qsTr("Screen off") },
            { key: "sleep", icon: side.sleepMode === "hibernate" ? "snowflake" : "sleep",
              label: side.sleepMode === "hibernate" ? qsTr("Hibernate") : qsTr("Sleep") }
        ]
        const order = actions.map(function(action) { return action.key })
        actions.sort(function(a, b) {
            return side[a.key] - side[b.key] || order.indexOf(a.key) - order.indexOf(b.key)
        })
        const result = []
        for (const action of actions) {
            const seconds = side[action.key]
            if (!seconds) continue
            const last = result[result.length - 1]
            if (last && last.seconds === seconds) {
                last.label = last.key === "lock" && action.key === "displayOff" ? qsTr("Lock & screen off")
                    : qsTr("%1 + %2").arg(last.label).arg(action.label)
            } else {
                result.push({ key: action.key, icon: action.icon, label: action.label,
                              seconds: seconds, time: shortDuration(seconds) })
            }
        }
        if (result.length === 0) {
            result.push({ key: "timer", icon: "timer", label: qsTr("No idle timers"), time: "" })
        } else if (preview && !side.sleep) {
            result.push({ key: "sleep", icon: "sleep", label: qsTr("Never sleeps"), time: "" })
        } else if (!preview && result.length < 4) {
            result.unshift({ key: "timer", icon: "timer", label: qsTr("Idle begins"), time: qsTr("0 min") })
        }
        return result
    }
}
