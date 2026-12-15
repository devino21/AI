.pragma library

// Keep text and controls legible on both kinds of Omarchy palette. Dark
// surfaces borrow their hue from the desktop and push towards midnight.
function alpha(value, amount) {
    const c = Qt.darker(value, 1)
    return Qt.rgba(c.r, c.g, c.b, amount)
}

function mix(a, b, t) {
    return Qt.tint(a, alpha(b, t))
}

function color(theme, name, fallback) {
    return theme.colors[name] || fallback
}

function base(t) { return t.light ? t.background : mix(t.background, "#04071a", 0.80) }
function sunken(t) { return t.light ? mix(t.background,"white",0.62) : mix(t.background, "#040715", 0.86) }
function card(t) { return t.light ? mix(t.background, "white", 0.86) : mix(t.background, "#0c1230", 0.80) }
function field(t) { return t.light ? mix(t.background,"white",0.23) : mix(t.background, "#171e40", 0.81) }
function ink(t) { return t.light ? mix(t.foreground,"#10152b",0.65) : mix(t.foreground,"#f8faff",0.91) }
function dim(t) { return t.light ? mix(t.foreground,"#525675",0.44) : mix(t.foreground,"#aab9e0",0.64) }
function line(t) { return t.light ? "#ccd3e1" : "#283458" }
function edge(t) { return t.light ? "#a4afc8" : "#3b4d77" }
function accent(t) { return t.light ? mix(t.accent,"#0030a3",0.57) : mix(t.accent,"#10faff",0.85) }
function onAccent(t) { return t.light ? "#ffffff" : "#04101d" }
function green(t) { return t.light ? "#117043" : "#29f6a8" }
function hint(t) { return t.light ? "#884509" : "#ffbd54" }
function danger(t) { return t.light ? "#b41449" : "#ff609a" }

function tint(t, name) {
    if (name === "power-saver" || name === "speed") return green(t)
    if (name === "high-performance" || name === "sleep") return t.light ? "#b52d4c" : "#ff5593"
    if (name === "lock" || name === "custom") return t.light ? "#7134a6" : "#c780ff"
    if (name === "displayOff" || name === "lid") return t.light ? "#1d52be" : "#649aff"
    if (name === "power") return danger(t)
    return accent(t)
}

function neon(kind) {
    return kind === "power-saver" ? "#29f6a8" : kind === "high-performance" ? "#ff589c"
        : kind === "custom" ? "#d595ff" : "#20f4ff"
}
