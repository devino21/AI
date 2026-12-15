// OmaPower's config, read by the idle service: which plan is active, and what
// it asks for on the current power source, turned into the five idle stages
// the service runs (screensaver, standby, lock, suspend, hibernate).
//
// The config is ~/.config/omapower/config.json, written by the OmaPower app
// (and its CLI). The app owns the format; this file only reads it, and any
// value it does not understand counts as "Never" rather than as a guess.

var MAX_SECONDS = 86400

function isObject(value) {
  return value !== null && typeof value === "object" && !Array.isArray(value)
}

// Seconds from a config value: 0 (Never) for anything that is not a
// non-negative number, the 24 h limit above it.
function seconds(value) {
  var n = Number(value)
  if (!isFinite(n) || n <= 0) return 0
  return Math.min(Math.floor(n), MAX_SECONDS)
}

// The active plan, or the first plan when the active one is gone, or null.
function activePlan(config, onBattery) {
  if (!isObject(config) || !Array.isArray(config.plans) || config.plans.length === 0) return null
  // Re-evaluate on UPower changes. No plan rewrites or GUI process needed.
  var rules = config.autoSwitch
  if (isObject(rules) && rules.enabled === true) {
    var assigned = rules[onBattery ? "battery" : "ac"]
    for (var j = 0; j < config.plans.length; j++) {
      var candidate = config.plans[j]
      if (assigned && isObject(candidate) && candidate.id === assigned) return candidate
    }
  }
  var id = String(config.activePlan || "")
  for (var i = 0; i < config.plans.length; i++) {
    var plan = config.plans[i]
    if (isObject(plan) && String(plan.id || "") === id) return plan
  }
  return isObject(config.plans[0]) ? config.plans[0] : null
}

// A plan's settings for one power source. A machine without a battery has no
// battery settings, and a plan written on one would leave them out, so the
// battery side falls back to plugged in.
function sourceSettings(plan, onBattery) {
  if (!isObject(plan)) return null
  if (onBattery && isObject(plan.battery)) return plan.battery
  return isObject(plan.ac) ? plan.ac : null
}

// The stages for the active plan on this power source:
//   { screensaver, standby, lock, suspend, hibernate }  seconds, 0 = off
//   suspendThenHibernate                                bool
//   appsKeepAwake                                       bool
//   plan, source                                        for status output
// `fallbackIdle` is Omarchy's own idle block from shell.json, used when there
// is no OmaPower config yet, so installing the service changes nothing until
// the app has saved a plan.
function effectiveStages(config, onBattery, fallbackIdle) {
  var plan = activePlan(config, onBattery)
  var settings = sourceSettings(plan, onBattery)
  var source = onBattery ? "battery" : "ac"
  if (!settings) {
    var idle = isObject(fallbackIdle) ? fallbackIdle : {}
    var screensaver = idle.screensaver === undefined ? 150 : seconds(idle.screensaver)
    var lock = idle.lock === undefined ? 300 : seconds(idle.lock)
    return {
      screensaver: screensaver, standby: 0, lock: lock, suspend: 0, hibernate: 0,
      suspendThenHibernate: false, appsKeepAwake: true, plan: "", source: source
    }
  }

  var sleep = seconds(settings.sleep)
  var mode = String(settings.sleepMode || "suspend")
  var options = isObject(config.options) ? config.options : {}
  return {
    screensaver: seconds(settings.screensaver),
    standby: seconds(settings.displayOff),
    lock: seconds(settings.lock),
    // One sleep timeout, and the way it sleeps: hibernate runs the hibernate
    // stage instead of suspend, suspend-then-hibernate is suspend through
    // logind's SuspendThenHibernate.
    suspend: mode === "hibernate" ? 0 : sleep,
    hibernate: mode === "hibernate" ? sleep : 0,
    suspendThenHibernate: mode === "suspend-then-hibernate",
    appsKeepAwake: options.appsKeepAwake !== false,
    plan: String(plan.id || ""),
    source: source
  }
}

if (typeof module !== "undefined") {
  module.exports = {
    seconds: seconds,
    activePlan: activePlan,
    sourceSettings: sourceSettings,
    effectiveStages: effectiveStages
  }
}
