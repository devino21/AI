// OmaWinDock's own settings and the geometry of its Windows 11 touches: the
// line under an open app, the window previews, and which displays show the
// dock. Kept free of Quickshell, so the settings app and the tests run this
// very file rather than a copy of its rules.

// The release of the dock this file ships with, which the settings app
// compares with the one the shell is running to tell when a restart would
// load a newer dock. It is the app's version too.
var RELEASE = "1.1.0"

// Every setting with the value a new installation starts from. Position,
// visibility, background and the pinned apps are Omarchy's own dock settings
// in shell.json, shared with `omarchy dock`, so they are not repeated here.
var DEFAULTS = {
  alignment: "center",
  iconSize: 36,
  indicatorColor: "blue",
  customColor: "#4CC2FF",
  dimUnfocused: false,
  previews: true,
  previewSize: "medium",
  previewDelay: 400,
  flashUrgent: true,
  clickToMinimize: true,
  hoverEffect: "highlight",
  showAppsButton: true,
  displays: "all",
  shelfStyle: "glass",
  shelfOpacity: 35,
  urgentColor: ""
}

var ALIGNMENTS = ["center", "start"]
var INDICATOR_COLORS = ["blue", "accent", "custom"]
var PREVIEW_SIZES = ["small", "medium", "large"]
// Pointing at an app: Windows 11's tile, Omarchy's grow and a larger one,
// macOS's magnifying wave across the neighbours, a lift away from the edge,
// or nothing.
var HOVER_EFFECTS = ["highlight", "grow", "grow-large", "magnify", "lift", "none"]

// How the dock's background shelf is drawn when it shows: frosted glass,
// solid in the theme's background, or glass tinted with the line's color.
// Whether it shows at all is Omarchy's background setting (auto, glassy, or
// none for icons only).
var SHELF_STYLES = ["glass", "solid", "tinted"]
var SHELF_OPACITY_MIN = 30
var SHELF_OPACITY_MAX = 100

// The icon sizes the settings app offers by name; any whole number between
// the limits is accepted, as the slider sets it.
var ICON_SIZE_MIN = 24
var ICON_SIZE_MAX = 64
var ICON_SIZE_PRESETS = { small: 28, medium: 36, large: 48 }

var PREVIEW_DELAY_MIN = 0
var PREVIEW_DELAY_MAX = 1500

// A thumbnail's width for each preview size, before the desktop's text scale.
// Windows 11 draws them a little over 200 pixels wide.
var PREVIEW_WIDTHS = { small: 168, medium: 228, large: 312 }
// The shape of a thumbnail's frame: a little wider than 16:10, so most
// windows fill it without much letterboxing.
var PREVIEW_ASPECT = 0.625
// The narrowest a thumbnail is made to fit many windows in the room there is.
var PREVIEW_MIN_WIDTH = 112

function clampInt(value, min, max, fallback) {
  var number = Number(value)
  if (typeof value === "boolean" || value === null || value === "" || !isFinite(number)) return fallback
  return Math.max(min, Math.min(max, Math.round(number)))
}

function pick(value, choices, fallback) {
  var text = String(value === undefined || value === null ? "" : value).trim().toLowerCase()
  return choices.indexOf(text) >= 0 ? text : fallback
}

function bool(value, fallback) {
  return typeof value === "boolean" ? value : fallback
}

// #RGB or #RRGGBB, given back as #RRGGBB in capitals; anything else is not a
// color the dock draws.
function normalizeHex(value) {
  var text = String(value || "").trim()
  var short = /^#([0-9a-f])([0-9a-f])([0-9a-f])$/i.exec(text)
  if (short) text = "#" + short[1] + short[1] + short[2] + short[2] + short[3] + short[3]
  return /^#[0-9a-f]{6}$/i.test(text) ? text.toUpperCase() : ""
}

// A display name as Hyprland reports it (DP-1, eDP-1, HDMI-A-2): kept to the
// characters connector names use, so a hand-edited file can't smuggle anything
// odd into the dock.
function normalizeDisplays(value) {
  var text = String(value === undefined || value === null ? "" : value).trim()
  if (text.toLowerCase() === "all" || text.toLowerCase() === "focused") return text.toLowerCase()
  return /^[A-Za-z0-9._-]{1,64}$/.test(text) ? text : DEFAULTS.displays
}

// Whatever the file holds, the dock gets a complete set of valid settings:
// a missing or broken value takes its default and the rest are kept.
function normalizeSettings(raw) {
  var source = raw && typeof raw === "object" && !Array.isArray(raw) ? raw : {}
  return {
    alignment: pick(source.alignment, ALIGNMENTS, DEFAULTS.alignment),
    iconSize: clampInt(source.iconSize, ICON_SIZE_MIN, ICON_SIZE_MAX, DEFAULTS.iconSize),
    indicatorColor: pick(source.indicatorColor, INDICATOR_COLORS, DEFAULTS.indicatorColor),
    customColor: normalizeHex(source.customColor) || DEFAULTS.customColor,
    dimUnfocused: bool(source.dimUnfocused, DEFAULTS.dimUnfocused),
    previews: bool(source.previews, DEFAULTS.previews),
    previewSize: pick(source.previewSize, PREVIEW_SIZES, DEFAULTS.previewSize),
    previewDelay: clampInt(source.previewDelay, PREVIEW_DELAY_MIN, PREVIEW_DELAY_MAX, DEFAULTS.previewDelay),
    flashUrgent: bool(source.flashUrgent, DEFAULTS.flashUrgent),
    clickToMinimize: bool(source.clickToMinimize, DEFAULTS.clickToMinimize),
    hoverEffect: pick(source.hoverEffect, HOVER_EFFECTS, DEFAULTS.hoverEffect),
    showAppsButton: bool(source.showAppsButton, DEFAULTS.showAppsButton),
    displays: normalizeDisplays(source.displays),
    shelfStyle: pick(source.shelfStyle, SHELF_STYLES, DEFAULTS.shelfStyle),
    shelfOpacity: clampInt(source.shelfOpacity, SHELF_OPACITY_MIN, SHELF_OPACITY_MAX, DEFAULTS.shelfOpacity),
    // Empty for the theme's urgent color.
    urgentColor: normalizeHex(source.urgentColor)
  }
}

// The file's text, parsed as leniently as the shell reads its own config: a
// file that is empty, missing or not JSON gives the defaults.
function parseSettings(text) {
  var raw = {}
  try {
    raw = JSON.parse(String(text || "").trim() || "{}")
  } catch (error) {
    raw = {}
  }
  return normalizeSettings(raw)
}

// Windows 11's blue for the line under an open app: its default accent, the
// deeper shade on a light theme and the brighter one on a dark theme.
var WINDOWS_BLUE_LIGHT = "#005FB8"
var WINDOWS_BLUE_DARK = "#4CC2FF"

function windowsBlue(lightTheme) {
  return lightTheme ? WINDOWS_BLUE_LIGHT : WINDOWS_BLUE_DARK
}

// The color of the line: Windows blue, the theme's accent, or the user's own.
function indicatorColor(settings, accent, lightTheme) {
  var chosen = settings ? settings.indicatorColor : DEFAULTS.indicatorColor
  if (chosen === "accent") return String(accent || windowsBlue(lightTheme))
  if (chosen === "custom") return normalizeHex(settings.customColor) || windowsBlue(lightTheme)
  return windowsBlue(lightTheme)
}

// The color an app asking for attention flashes in: the user's, or the
// theme's urgent color.
function urgentColor(settings, themeUrgent) {
  return (settings && normalizeHex(settings.urgentColor)) || String(themeUrgent || "#E81123")
}

// The shelf's fill as [red, green, blue, alpha] from 0 to 1: the theme's
// background as glass or solid, or mixed a third of the way to the line's
// color when tinted. Glass below 30% opacity loses Hyprland's blur, which
// ignores pixels that faint, so the setting starts there.
function shelfFill(settings, background, line) {
  var style = settings ? settings.shelfStyle : DEFAULTS.shelfStyle
  var opacity = (settings ? settings.shelfOpacity : DEFAULTS.shelfOpacity) / 100
  var base = rgb(background) || [0, 0, 0]
  if (style === "solid") return [base[0], base[1], base[2], 1]
  if (style === "tinted") {
    var tint = rgb(line) || base
    return [mixChannel(base[0], tint[0], 0.35), mixChannel(base[1], tint[1], 0.35), mixChannel(base[2], tint[2], 0.35), Math.max(opacity, 0.45)]
  }
  return [base[0], base[1], base[2], opacity]
}

function mixChannel(a, b, t) {
  return a + (b - a) * t
}

// #RRGGBB or #AARRGGBB (as Qt writes colors) as [red, green, blue] from 0 to 1.
function rgb(value) {
  var text = String(value || "").trim()
  var match = /^#(?:[0-9a-f]{2})?([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})$/i.exec(text)
  if (!match) return null
  return [parseInt(match[1], 16) / 255, parseInt(match[2], 16) / 255, parseInt(match[3], 16) / 255]
}

// How much an icon grows for each hover effect, by how many slots it is from
// the one the pointer is on (0 for that one, -1 when the pointer is on none).
function hoverScale(effect, distance) {
  if (distance < 0) return 1
  if (effect === "grow") return distance === 0 ? 1.15 : 1
  if (effect === "grow-large") return distance === 0 ? 1.35 : 1
  if (effect === "magnify") return distance === 0 ? 1.45 : distance === 1 ? 1.2 : distance === 2 ? 1.07 : 1
  return 1
}

// How far a lifted icon rises away from the screen edge.
function hoverLift(effect, distance, iconSize) {
  return effect === "lift" && distance === 0 ? Math.round((Number(iconSize) || DEFAULTS.iconSize) * 0.22) : 0
}

// The honeycomb of colors in the color picker, like Office's and Paint's:
// rings of hexagons around white, the hue going round and each ring darker,
// from pastel through pure to deep. Cells are { q, r, ring, color } in axial
// coordinates.
function honeycomb(rings) {
  var count = Math.max(1, Math.min(9, Math.floor(Number(rings) || 7)))
  var cells = [{ q: 0, r: 0, ring: 0, color: "#FFFFFF" }]
  for (var ring = 1; ring <= count; ring++) {
    // Walk the ring: start at one corner, then step along each of six sides.
    var q = -ring, r = ring
    var directions = [[1, 0], [1, -1], [0, -1], [-1, 0], [-1, 1], [0, 1]]
    for (var side = 0; side < 6; side++) {
      for (var step = 0; step < ring; step++) {
        cells.push({ q: q, r: r, ring: ring, color: honeycombColor(q, r, ring, count) })
        q += directions[side][0]
        r += directions[side][1]
      }
    }
  }
  return cells
}

function honeycombColor(q, r, ring, rings) {
  // The cell's angle around the center sets its hue.
  var x = Math.sqrt(3) * (q + r / 2)
  var y = 1.5 * r
  var hue = (Math.atan2(-y, x) * 180 / Math.PI + 360 + 90) % 360
  var lightness = 0.94 - 0.6 * (ring - 1) / Math.max(1, rings - 1)
  return hslHex(hue, 1, lightness)
}

// Grays from white to black, for the row under the honeycomb.
function grays(count) {
  var n = Math.max(2, Math.floor(Number(count) || 11))
  var out = []
  for (var i = 0; i < n; i++) out.push(hslHex(0, 0, 1 - i / (n - 1)))
  return out
}

function hslHex(hue, saturation, lightness) {
  var c = (1 - Math.abs(2 * lightness - 1)) * saturation
  var h = hue / 60
  var x = c * (1 - Math.abs(h % 2 - 1))
  var rgbValues = h < 1 ? [c, x, 0] : h < 2 ? [x, c, 0] : h < 3 ? [0, c, x] : h < 4 ? [0, x, c] : h < 5 ? [x, 0, c] : [c, 0, x]
  var m = lightness - c / 2
  var hex = "#"
  for (var i = 0; i < 3; i++) {
    var channel = Math.round((rgbValues[i] + m) * 255)
    hex += (channel < 16 ? "0" : "") + Math.max(0, Math.min(255, channel)).toString(16)
  }
  return hex.toUpperCase()
}

// The line under an app is short while the app is open and stretches when
// one of its windows has focus, as on the Windows 11 taskbar. Never shorter
// than a dash the eye can find, and always an even number of pixels, so it
// stays centered under the icon.
function indicatorLength(iconSize, focused) {
  var size = Math.max(1, Number(iconSize) || DEFAULTS.iconSize)
  var length = focused ? Math.round(size * 0.44) : Math.round(size * 0.17)
  length = Math.max(focused ? 12 : 6, length)
  return length % 2 === 0 ? length : length + 1
}

function indicatorThickness(iconSize) {
  var size = Math.max(1, Number(iconSize) || DEFAULTS.iconSize)
  return Math.max(3, Math.round(size / 12))
}

// Room around an icon in its slot: enough for the line beneath it and for
// the highlight behind it to frame the icon, as a Windows 11 button does.
function iconInset(iconSize, minimum) {
  var size = Math.max(1, Number(iconSize) || DEFAULTS.iconSize)
  return Math.max(Number(minimum) || 0, Math.round(size * 0.2))
}

function previewWidth(size, scale) {
  var width = PREVIEW_WIDTHS[pick(size, PREVIEW_SIZES, DEFAULTS.previewSize)]
  return Math.round(width * (Number(scale) > 0 ? Number(scale) : 1))
}

function previewHeight(width) {
  return Math.round(width * PREVIEW_ASPECT)
}

// How wide each of count thumbnails can be to fit in the room along the
// dock: the chosen width while they fit, then narrower, down to a minimum.
// Gives back { width, shown }: past the minimum, only as many as fit are
// shown, and the rest stay one click away on the dock.
function fitPreviews(count, preferred, available, spacing) {
  var n = Math.max(0, Math.floor(Number(count) || 0))
  var gap = Math.max(0, Number(spacing) || 0)
  var room = Math.max(0, Number(available) || 0)
  var want = Math.max(1, Math.round(Number(preferred) || PREVIEW_WIDTHS.medium))
  if (n === 0) return { width: want, shown: 0 }
  var fitted = Math.floor((room - gap * (n - 1)) / n)
  if (fitted >= want) return { width: want, shown: n }
  var floor = Math.min(want, PREVIEW_MIN_WIDTH)
  if (fitted >= floor) return { width: fitted, shown: n }
  var shown = Math.max(1, Math.floor((room + gap) / (floor + gap)))
  return { width: floor, shown: Math.min(n, shown) }
}

// Whether the dock shows on a display: on all of them, on the one with focus,
// or on the one named. A named display that is not connected leaves the dock
// on all of them rather than on none.
function showsOnDisplay(displays, monitorName, focusedName, connectedNames) {
  var mode = normalizeDisplays(displays)
  if (mode === "all") return true
  if (mode === "focused") return !!monitorName && monitorName === focusedName
  var names = connectedNames || []
  if (names.indexOf(mode) < 0) return true
  return monitorName === mode
}

// Hyprland names a window by its address, which its events give bare and its
// IPC gives with 0x. The dock keeps them bare and in lower case.
function bareAddress(value) {
  var text = String(value || "").trim().toLowerCase()
  if (text.indexOf("0x") === 0) text = text.slice(2)
  return /^[0-9a-f]+$/.test(text) ? text : ""
}

// A window asking for attention, from Hyprland's urgent event, until it gets
// focus or closes. urgent maps bare addresses to when they asked.
function withUrgent(urgent, address) {
  var key = bareAddress(address)
  var next = Object.assign({}, urgent || {})
  if (key) next[key] = Date.now()
  return next
}

function withoutUrgent(urgent, address) {
  var key = bareAddress(address)
  if (!key || !urgent || urgent[key] === undefined) return urgent || {}
  var next = Object.assign({}, urgent)
  delete next[key]
  return next
}

function anyUrgent(urgent, windows) {
  if (!urgent) return false
  var list = windows || []
  for (var i = 0; i < list.length; i++) {
    if (urgent[bareAddress(list[i].address)] !== undefined) return true
  }
  return false
}

// The window a click on an app should minimize, Windows-style: the app's only
// window on the workspace in front of the user, while it has focus. Anything
// else (a minimized window, several windows, one elsewhere) is left to the
// dock's usual pick. Windows are { workspaceId, minimized, activated }.
function minimizeTarget(windows, workspaceId) {
  var list = windows || []
  var here = []
  for (var i = 0; i < list.length; i++) {
    if (!list[i].minimized && list[i].workspaceId === workspaceId) here.push(i)
  }
  if (here.length !== 1) return -1
  return list[here[0]].activated ? here[0] : -1
}

// Which app the pointer is on, for the previews. Qt can report the app the
// pointer has reached before the one it has left, so leaving only counts for
// the app the pointer is still recorded on: otherwise the late leave of the
// last app would close the previews of the one it is on now.
function hoverEnter(state, key) {
  return { hovered: String(key || "") }
}

function hoverLeave(state, key) {
  var current = state && state.hovered ? String(state.hovered) : ""
  return current === String(key || "") ? { hovered: "" } : { hovered: current }
}

// The previews close only once the pointer is on neither an app nor them.
function previewsMayClose(state, cardHovered) {
  return !cardHovered && !(state && state.hovered)
}

if (typeof module !== "undefined") {
  module.exports = {
    RELEASE: RELEASE,
    DEFAULTS: DEFAULTS,
    ICON_SIZE_MIN: ICON_SIZE_MIN,
    ICON_SIZE_MAX: ICON_SIZE_MAX,
    ICON_SIZE_PRESETS: ICON_SIZE_PRESETS,
    PREVIEW_DELAY_MIN: PREVIEW_DELAY_MIN,
    PREVIEW_DELAY_MAX: PREVIEW_DELAY_MAX,
    normalizeHex: normalizeHex,
    normalizeSettings: normalizeSettings,
    parseSettings: parseSettings,
    windowsBlue: windowsBlue,
    indicatorColor: indicatorColor,
    indicatorLength: indicatorLength,
    indicatorThickness: indicatorThickness,
    iconInset: iconInset,
    previewWidth: previewWidth,
    previewHeight: previewHeight,
    fitPreviews: fitPreviews,
    showsOnDisplay: showsOnDisplay,
    bareAddress: bareAddress,
    withUrgent: withUrgent,
    withoutUrgent: withoutUrgent,
    anyUrgent: anyUrgent,
    minimizeTarget: minimizeTarget,
    urgentColor: urgentColor,
    shelfFill: shelfFill,
    hoverScale: hoverScale,
    hoverLift: hoverLift,
    honeycomb: honeycomb,
    grays: grays,
    hslHex: hslHex,
    hoverEnter: hoverEnter,
    hoverLeave: hoverLeave,
    previewsMayClose: previewsMayClose
  }
}
