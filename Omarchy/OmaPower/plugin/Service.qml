import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell.Services.UPower
import Quickshell.Wayland
import "IdleModel.js" as IdleModel
import "OmaModel.js" as OmaModel

// OmaPower's idle service: screensaver, monitors off, lock, sleep and
// hibernate, each on the timeout the active OmaPower plan sets for the power
// source the machine is on right now (plugged in or on battery).
//
// It replaces Omarchy's omarchy.idle: the manifest declares it a clone of
// that service, so enabling it has the host switch the stock one off, and
// removing it brings the stock one back. `omarchy-shell idle …` keeps working.
//
// The idle engine (everything about monitors, the away state, standby,
// sleeping and the screensaver windows) is taken from Kike Ferrater's
// omarchy-power-saving plugin (MIT, see LICENSE.power-saving), itself derived
// from omarchy.idle. What is OmaPower's is where the settings come from:
// ~/.config/omapower/config.json, written by the OmaPower app, read through
// OmaModel.js, and re-read whenever it changes or the power source flips.
// Nothing here writes config; the app does.
//
// NOTE: after editing this file run `omarchy restart shell`. The hot reload
// re-instantiates but keeps the old compiled QML.
Item {
  id: root

  // Injected by omarchy-shell (the service loader).
  property var shell: null

  readonly property string home: Quickshell.env("HOME")
  readonly property string stayAwakeStateDir: home + "/.local/state/omarchy/indicators"
  readonly property string stayAwakeStatePath: stayAwakeStateDir + "/stay-awake"
  readonly property string togglesDir: home + "/.local/state/omarchy/toggles"
  readonly property string configPath: home + "/.config/omapower/config.json"
  // OmaPower's config as read from disk (null until loaded or when there is none).
  property var powerConfig: null
  property bool powerConfigLoaded: false
  // Omarchy's own idle block, shared with clones of omarchy.idle: what runs
  // until OmaPower has a config.
  readonly property var idleConfig: shell && shell.shellConfig && shell.shellConfig.idle ? shell.shellConfig.idle
    : (shell && shell.idleConfig ? shell.idleConfig : ({}))
  // UPower's answer, the same signal Omarchy's battery widget and power
  // profiles use. A desktop is never on battery.
  readonly property bool onBattery: UPower.onBattery === true
  readonly property var stageConfig: OmaModel.effectiveStages(powerConfig, onBattery, idleConfig)
  readonly property int screensaverTimeoutSeconds: stageConfig.screensaver
  readonly property int lockTimeoutSeconds: stageConfig.lock
  readonly property int standbyTimeoutSeconds: stageConfig.standby
  readonly property int suspendTimeoutSeconds: stageConfig.suspend
  readonly property int hibernateTimeoutSeconds: stageConfig.hibernate
  readonly property bool lockEnabled: lockTimeoutSeconds > 0
  readonly property bool standbyEnabled: standbyTimeoutSeconds > 0
  readonly property bool suspendEnabled: suspendTimeoutSeconds > 0
  readonly property bool hibernateEnabled: hibernateTimeoutSeconds > 0
  // Suspend through logind's SuspendThenHibernate: suspend, then hibernate when
  // systemd decides (HibernateDelaySec=, battery level). Plain suspend where
  // logind cannot.
  readonly property bool suspendThenHibernate: stageConfig.suspendThenHibernate === true
  // Apps holding org.freedesktop.ScreenSaver inhibits (video players, calls),
  // reported by Omarchy's own helper. They hold off every stage like stay
  // awake does, unless the plan's options say not to listen to them.
  property var appInhibitors: []
  readonly property bool appInhibited: stageConfig.appsKeepAwake && appInhibitors.length > 0
  // logind's CanHibernate and CanSuspendThenHibernate answers: hibernation set
  // up (swap, resume=) and allowed.
  property bool canHibernate: false
  property bool canSuspendThenHibernate: false
  // systemd's sleep settings, read with the probe: HibernateDelaySec= (""
  // when unset), HibernateOnACPower=, and whether there is a battery.
  // hibernateDelayText says when suspend-then-hibernate hibernates.
  property string hibernateDelay: ""
  property bool hibernateOnAC: true
  property bool hasBattery: false
  readonly property string hibernateDelayText: IdleModel.hibernateDelayText(hibernateDelay, hasBattery)
  readonly property string hibernateDelayHint: IdleModel.hibernateDelayHint(hibernateDelay, hasBattery, hibernateOnAC)
  // Suspend and hibernate are exclusive (IdleModel.EXCLUSIVE). Both on in
  // shell.json by hand: hibernate wins and suspend counts as off.
  readonly property bool suspendOverridden: suspendEnabled && hibernateEnabled && canHibernate
  readonly property bool screensaverEnabled: screensaverTimeoutSeconds > 0 && screensaverToggleLoaded && !screensaverOff
  readonly property int firstIdleTimeoutSeconds: IdleModel.firstTimeout(screensaverEnabled, screensaverTimeoutSeconds, lockEnabled, lockTimeoutSeconds)
  readonly property int screensaverDelaySeconds: Math.max(0, screensaverTimeoutSeconds - firstIdleTimeoutSeconds)
  readonly property int lockDelaySeconds: Math.max(0, lockTimeoutSeconds - firstIdleTimeoutSeconds)
  // Only a host that hands this service the real registry (before Omarchy
  // 4.0.3) can answer this; from 4.0.3 the scoped shell carries no registry and
  // the host itself keeps omarchy.idle off while its clone is enabled, so this
  // stays false there. Re-evaluated on every registry change (registryRevision
  // is the tick).
  readonly property bool stockIdleEnabled: {
    if (!shell || !shell.pluginRegistry) return false
    var revision = shell.pluginRegistry.registryRevision
    return shell.pluginRegistry.isEnabled("omarchy.idle") === true
  }
  readonly property bool idleEnabled: stayAwakeStateLoaded && !stayAwake && !stockIdleEnabled && !appInhibited
  readonly property bool cycleEnabled: idleEnabled && (screensaverEnabled || lockEnabled)
  readonly property bool standbyArmed: idleEnabled && standbyEnabled
  readonly property bool suspendArmed: idleEnabled && suspendEnabled && !suspendOverridden
  readonly property bool hibernateArmed: idleEnabled && hibernateEnabled && canHibernate
  readonly property string screensaverClass: "org.omarchy.screensaver"
  property var cycleMonitor: null
  property var standbyMonitor: null
  property var suspendMonitor: null
  property var hibernateMonitor: null
  property var watchMonitor: null
  readonly property bool cycleIdle: cycleMonitor ? cycleMonitor.isIdle : false
  readonly property bool standbyIdle: standbyMonitor ? standbyMonitor.isIdle : false
  readonly property bool suspendIdle: suspendMonitor ? suspendMonitor.isIdle : false
  readonly property bool hibernateIdle: hibernateMonitor ? hibernateMonitor.isIdle : false
  readonly property bool watchIdle: watchMonitor ? watchMonitor.isIdle : false

  property bool stayAwake: false
  property bool stayAwakeStateLoaded: false
  property bool hasPendingStayAwakePersist: false
  property bool pendingStayAwakePersist: false
  property bool screensaverOff: false
  property bool screensaverToggleLoaded: false
  property bool idledThisCycle: false
  property bool screensaverStartedThisCycle: false
  // "Away": the stretch from the moment the user went idle (awaySince, epoch
  // ms, 0 when they are here) until they touch something again. See the away
  // section below.
  property double awaySince: 0
  readonly property bool away: awaySince > 0
  property bool cycleDoneThisAway: false
  property bool standbyFiredThisAway: false
  property bool suspendFiredThisAway: false
  property bool hibernateFiredThisAway: false
  // A stage came due while an own action held activity off; ownActionTimer
  // schedules it again once that check has run (scheduleAwayStage).
  property bool overdueDeferred: false
  property bool standbyActive: false
  // DPMS requests run one step at a time (requestDisplays): the state last
  // asked for ("off" or "on"), the step in flight ("cleanup", "off", "on" or
  // ""), and whether a request came in while it ran.
  property string displaysWanted: ""
  property string displaysStep: ""
  property bool displaysRequestQueued: false
  // Seconds a helper started by runProcess may run, by its label. At the
  // limit the helper's whole process group ends (TERM, KILL 2 s later, see
  // helperSupervisor), the exit is logged as process-timeout, and an own action
  // stops holding off activity. Each limit is several times what the command
  // takes; the screensaver launch waits up to 5 s per monitor for its window.
  // 0 runs a helper without a limit. This table is the one place to change
  // for a helper meant to stay up, such as a screensaver launcher that runs
  // until the screensaver is dismissed; such a helper must also leave
  // ownActionRunning, or activity is ignored for as long as it runs.
  property var helperSeconds: ({
    "screensaver": 30, "screensaver-stop": 10, "standby-cleanup": 10, "standby-off": 10, "standby-on": 10,
    "lock": 20, "wake": 30, "notify": 20, "disable-stock-idle": 20, "suspend": 120, "hibernate": 120
  })
  readonly property int defaultHelperSeconds: 30
  // runProcess's wrapper: `sh -c helperSupervisor sh <limit> <command>`.
  // `timeout` leads its own process group, so its pid is the group id; it
  // returns as soon as the shell it runs dies, and a descendant that ignores
  // TERM would outlive it. So after a timeout (124, or 137 from its KILL) the
  // group gets up to 2 s more and then KILL, and the helper counts as running
  // until then. The id cannot be reused while a member of the group lives,
  // and KILL is only sent right after `kill -0` found one. POSIX sh only:
  // the group id goes to kill without "--", which dash refuses.
  readonly property string helperSupervisor: "timeout -k 2 \"$1\" bash -lc \"$2\" & p=$!; wait \"$p\"; rc=$?; "
    + "if [ \"$rc\" -eq 124 ] || [ \"$rc\" -eq 137 ]; then i=0; "
    + "while kill -0 \"-$p\" 2>/dev/null; do "
    + "if [ \"$i\" -ge 20 ]; then kill -KILL \"-$p\" 2>/dev/null; break; fi; "
    + "sleep 0.1; i=$((i + 1)); done; fi; exit \"$rc\""
  property bool autoDisabledStockIdle: false
  property string lastEvent: "starting"
  property string lastEventAt: ""
  property string lastStandbyAt: ""
  property string lastSuspendAt: ""
  property var screensaverWindows: ({})
  property int screensaverWindowCount: 0

  // Stage timeouts: above IdleModel.MAX_TIMEOUT_SECONDS (24 h) they read as 24 h.
  function secondsFromConfig(value, fallback) {
    return IdleModel.timeoutFromConfig(value, fallback)
  }

  function nowIso() {
    return new Date().toISOString()
  }

  function logEvent(event, details) {
    var suffix = details === undefined || details === null || details === "" ? "" : ": " + String(details)
    root.lastEventAt = nowIso()
    root.lastEvent = event + suffix
    console.log("omarchy idle " + root.lastEventAt + " " + root.lastEvent)
  }

  function helperLimit(label) {
    var seconds = root.helperSeconds[label]
    return seconds === undefined ? root.defaultHelperSeconds : seconds
  }

  // Every helper runs under its limit from helperSeconds.
  function runProcess(process, label, command) {
    if (process.running) {
      logEvent("process-skip", label + " already running")
      return false
    }
    var limit = helperLimit(label)
    logEvent("process-start", label + " " + command)
    process.command = limit > 0 ? ["sh", "-c", root.helperSupervisor, "sh", String(limit), command] : ["bash", "-lc", command]
    process.running = true
    return true
  }

  // 124 and 137 are `timeout` ending a helper at its limit.
  function processExited(label, exitCode, exitStatus) {
    var limit = helperLimit(label)
    if (limit > 0 && (exitCode === 124 || exitCode === 137))
      logEvent("process-timeout", label + " killed after " + limit + " s (exitCode=" + exitCode + ")")
    else logEvent("process-exit", label + " exitCode=" + exitCode + " status=" + exitStatus)
  }

  // ------------------------------------------------------ screensaver/lock

  // Never onto dark monitors. A DisplayPort monitor in DPMS off can drop its
  // link and be reported unplugged: Hyprland then removes it, so a screensaver
  // started meanwhile opens into a one-monitor layout, and when the monitor
  // returns on input the window is carried back with a stale input box,
  // painted over the whole monitor, clicks falling through to the desktop.
  // Nothing is lost by skipping it: the input that wakes the monitors ends
  // the cycle anyway, and the lock stage keeps its own timer. The state is
  // read from sysfs at launch time (the one honest read, see standby below):
  // standbyActive only remembers this service's last dispatch, and Hyprland
  // wakes the monitors on input without telling anyone.
  // A connector without a readable dpms attribute counts as on, and so does
  // a system that exposes no connected connector at all: when the state
  // cannot be read the screensaver launches as it always did.
  readonly property string displaysOnCheck: "on=0 seen=0; for c in /sys/class/drm/card*-*; do [[ -r $c/status && $(<$c/status) == connected ]] || continue; seen=1; [[ -r $c/dpms && $(<$c/dpms) != On ]] || on=1; done; ((seen && !on)) && exit 3"
  readonly property int screensaverSkippedExitCode: 3

  function launchScreensaver() {
    root.screensaverStartedThisCycle = true
    screensaverLaunchGraceTimer.restart()
    markOwnAction()
    runProcess(screensaverProcess, "screensaver", root.displaysOnCheck
      + "; [[ $(omarchy-shell lock isLocked 2>/dev/null) == \"true\" ]] || omarchy-launch-screensaver")
  }

  // The screensaver on request (panel, IPC), outside any idle cycle: "force"
  // starts it with the stage switched off too. An idle cycle that begins
  // while it is still up adopts it: omarchy-launch-screensaver exits early
  // when one is running, and its windows are already tracked.
  function startScreensaver(reason) {
    logEvent("screensaver-now", reason || "requested")
    markOwnAction()
    runProcess(screensaverProcess, "screensaver", root.displaysOnCheck + "; omarchy-launch-screensaver force")
  }

  function handleScreensaverLaunchExit(exitCode) {
    if (exitCode !== root.screensaverSkippedExitCode) return
    logEvent("screensaver-skip", "displays off")
    screensaverLaunchGraceTimer.stop()
    root.screensaverStartedThisCycle = false
  }

  // Ends the screensaver/lock cycle without treating it as activity: no
  // omarchy-system-wake, and a screensaver window closing afterwards is
  // ignored because idledThisCycle is already false.
  function endIdleCycle() {
    screensaverTimer.stop()
    lockTimer.stop()
    screensaverLaunchGraceTimer.stop()
    root.idledThisCycle = false
    root.screensaverStartedThisCycle = false
    resetScreensaverWindows()
  }

  function lockSystem(reason) {
    logEvent("lock-system", reason || "requested")
    endIdleCycle()
    root.cycleDoneThisAway = root.away
    markOwnAction()
    runProcess(lockProcess, "lock", "omarchy-system-lock")
  }

  function startIdleCycle() {
    if (root.idledThisCycle) {
      logEvent("idle-cycle-already-running")
      return
    }

    logEvent("idle-cycle-start", "screensaver=" + (root.screensaverEnabled ? root.screensaverTimeoutSeconds : "off")
      + " lock=" + (root.lockEnabled ? root.lockTimeoutSeconds : "off"))
    root.idledThisCycle = true
    root.screensaverStartedThisCycle = false
    // The tracked windows are kept: a screensaver started by hand may be up.

    if (root.screensaverEnabled && root.screensaverDelaySeconds === 0) launchScreensaver()
    if (root.lockEnabled && root.lockDelaySeconds === 0) {
      lockSystem("lock-timeout-immediate")
      return
    }
    scheduleCycleStages()
  }

  // The running cycle's screensaver and lock, counted from awaySince like the
  // away stages. Called at the start and again whenever a switch or time of
  // either changes during the cycle, so turning lock on keeps the deadline it
  // would have had. One already past fires on the next tick. Without a cycle
  // (the user is here, the normal case for a panel change) it does nothing.
  function scheduleCycleStages() {
    if (!root.idledThisCycle) return
    scheduleAwayStage(screensaverTimer, root.screensaverEnabled && !root.screensaverStartedThisCycle, root.screensaverTimeoutSeconds)
    scheduleAwayStage(lockTimer, root.lockEnabled, root.lockTimeoutSeconds)
  }

  function cancelIdleCycle(reason) {
    logEvent("idle-cycle-cancel", reason || "requested")
    screensaverTimer.stop()
    lockTimer.stop()
    screensaverLaunchGraceTimer.stop()

    if (root.idledThisCycle) runProcess(wakeProcess, "wake", "omarchy-system-wake")

    root.idledThisCycle = false
    root.screensaverStartedThisCycle = false
    // A screensaver still on screen stays tracked, so the watch monitor ends
    // it on the next input. Stay awake switching on cancels the cycle without
    // closing it; forgetting its windows here left one up that only a key
    // press could close, and the next cycle's launch found it running and
    // added nothing.
  }

  function resetScreensaverWindows() {
    root.screensaverWindows = ({})
    root.screensaverWindowCount = 0
    syncWatchMonitor()
  }

  function setScreensaverWindow(address, visible) {
    var next = IdleModel.screensaverWindowsAfter(root.screensaverWindows, address, visible)
    root.screensaverWindows = next.windows
    root.screensaverWindowCount = next.count
    syncWatchMonitor()
  }

  function handleScreensaverWindowOpened(address) {
    markOwnAction()
    setScreensaverWindow(address, true)
    screensaverLaunchGraceTimer.stop()
  }

  function handleScreensaverWindowClosed(address) {
    setScreensaverWindow(address, false)
    if (root.screensaverWindowCount > 0) return

    // Windows this service closes itself are forgotten before they close, so
    // a tracked window closing is the user's doing (a key press).
    if (root.away) root.userReturned("screensaver-dismissed")
  }

  function eventParts(event, count) {
    return IdleModel.eventParts(event, count)
  }

  // A screensaver already open when the service starts (the shell restarted
  // under it) sent its openwindow before anyone listened. Untracked, input
  // never closed it and the next cycle's launch found it running and added
  // nothing. So the open windows are read once at start and adopted.
  function adoptScreensaverWindows(text) {
    var clients = []
    try {
      clients = JSON.parse(String(text || "[]"))
    } catch (error) {
      return
    }
    if (!Array.isArray(clients)) return
    for (var i = 0; i < clients.length; i++) {
      var client = clients[i]
      if (!client || String(client["class"] || "") !== root.screensaverClass) continue
      // Events name windows without the 0x that hyprctl prints.
      var address = String(client.address || "").replace(/^0x/, "")
      if (!address || root.screensaverWindows[address]) continue
      logEvent("screensaver-adopted", address)
      setScreensaverWindow(address, true)
    }
  }

  function handleHyprlandEvent(event) {
    var name = String(event && event.name ? event.name : "")
    if (name === "openwindow") {
      var open = eventParts(event, 4)
      if (String(open[2] || "") === root.screensaverClass) root.handleScreensaverWindowOpened(open[0])
    } else if (name === "closewindow") {
      var close = eventParts(event, 1)
      var address = String(close[0] || "")
      if (root.screensaverWindows[address]) root.handleScreensaverWindowClosed(address)
    }
  }

  // ------------------------------------------------------------------ away

  // The compositor resets every idle notification on input, and several
  // things this service does count as input there: the screensaver opening
  // (focus hops between monitors), the screensaver closing, the lock screen
  // coming up. Left alone, each stage would push the later ones back by a
  // full timeout, and standby would even wake the monitors again a moment
  // after switching them off, because closing the screensaver looked like the
  // user coming back.
  //
  // So the idle monitors only say when the user went away. From then on the
  // stages run on timers counted from that moment (awaySince), and what the
  // monitors report next is weighed: activity while an own action is under
  // way, or just after it, is that action and is ignored.
  //
  // The user coming back is seen by a watch monitor with a 0.1 s timeout, which
  // ignores idle inhibitors: after any activity, real or not, it goes idle
  // again a moment later and so reports the next input, while the stage
  // monitors would stay silent until their long timeouts ran out again. It
  // is armed while the user is away and while a screensaver is up, which is
  // also what lets a mouse move end the screensaver: omarchy-screensaver
  // itself only exits on a key press or on losing focus.
  readonly property real watchIdleSeconds: 0.1
  readonly property bool ownActionRunning: screensaverProcess.running || screensaverStopProcess.running
    || standbyOffProcess.running || lockProcess.running
  readonly property bool ownActionRecent: ownActionRunning || ownActionTimer.running

  function markOwnAction() {
    ownActionTimer.restart()
  }

  onOwnActionRunningChanged: markOwnAction()

  function syncWatchMonitor() {
    root.watchMonitor = armMonitor(root.watchMonitor, root.away || root.screensaverWindowCount > 0,
      root.watchIdleSeconds, "watch")
  }

  function enterAway(since) {
    root.awaySince = since
    root.cycleDoneThisAway = false
    root.standbyFiredThisAway = false
    root.suspendFiredThisAway = false
    root.hibernateFiredThisAway = false
    logEvent("away", "idle since " + new Date(since).toISOString())
    syncWatchMonitor()
  }

  // Ends the away state without treating it as the user coming back.
  function endAway(reason) {
    if (!root.away) return
    logEvent("away-end", reason || "requested")
    root.awaySince = 0
    root.cycleDoneThisAway = false
    root.standbyFiredThisAway = false
    root.suspendFiredThisAway = false
    root.hibernateFiredThisAway = false
    root.overdueDeferred = false
    standbyAwayTimer.stop()
    suspendAwayTimer.stop()
    hibernateAwayTimer.stop()
    syncWatchMonitor()
  }

  // A stage monitor went idle: `seconds` is its timeout, so the user has been
  // gone that long. Standby, suspend and hibernate are (re)scheduled from
  // awaySince.
  function noteIdle(seconds) {
    if (!root.away) enterAway(Date.now() - seconds * 1000)
    scheduleAwayStages()
  }

  function scheduleAwayStages() {
    scheduleAwayStage(standbyAwayTimer, root.standbyArmed && !root.standbyFiredThisAway, root.standbyTimeoutSeconds)
    scheduleAwayStage(suspendAwayTimer, root.suspendArmed && !root.suspendFiredThisAway, root.suspendTimeoutSeconds)
    scheduleAwayStage(hibernateAwayTimer, root.hibernateArmed && !root.hibernateFiredThisAway, root.hibernateTimeoutSeconds)
  }

  function scheduleAwayStage(timer, wanted, seconds) {
    if (!root.away || !wanted) {
      timer.stop()
      return
    }
    var due = root.awaySince + seconds * 1000 - Date.now()
    // Already due while an own action runs or its grace is pending: input in
    // that window is ignored, so the away state may be stale. The stage waits
    // for ownActionTimer's check, which ends the away state if the user is
    // back and otherwise schedules it again (overdueDeferred).
    if (due <= 0 && root.ownActionRecent) {
      timer.stop()
      if (!root.overdueDeferred) logEvent("stage-deferred", "due during an own action")
      root.overdueDeferred = true
      return
    }
    // A stage that is already due fires on the next tick, not from inside
    // the monitor's signal handler.
    timer.interval = Math.max(1, due)
    timer.restart()
  }

  // Stages that came due during an own action, once ownActionTimer's check
  // has run: gone with the away state if the user is back, due now if not.
  function scheduleDeferredStages() {
    if (!root.overdueDeferred || root.ownActionRecent) return
    root.overdueDeferred = false
    scheduleCycleStages()
    scheduleAwayStages()
  }

  function fireAwayStandby() {
    if (!root.away || !root.standbyArmed || root.standbyFiredThisAway) return
    root.standbyFiredThisAway = true
    standbyDisplays("standby-timeout")
  }

  function fireAwaySuspend() {
    if (!root.away || !root.suspendArmed || root.suspendFiredThisAway) return
    root.suspendFiredThisAway = true
    suspendSystem("suspend-timeout")
  }

  function fireAwayHibernate() {
    if (!root.away || !root.hibernateArmed || root.hibernateFiredThisAway) return
    root.hibernateFiredThisAway = true
    hibernateSystem("hibernate-timeout")
  }

  function stopScreensaver(reason) {
    if (root.screensaverWindowCount === 0) return
    logEvent("screensaver-stop", reason + " (windows=" + root.screensaverWindowCount + ")")
    resetScreensaverWindows()
    runProcess(screensaverStopProcess, "screensaver-stop", root.screensaverStopCommand)
  }

  function userReturned(reason) {
    logEvent("user-returned", reason)
    var hadScreensaver = root.screensaverWindowCount > 0
    if (hadScreensaver) stopScreensaver(reason)
    cancelIdleCycle(reason)
    endAway(reason)
    // Hyprland wakes the monitors on input by itself, but a return seen any
    // other way would leave them dark.
    wakeDisplays(reason)
  }

  function handleInput(reason) {
    if (root.away) userReturned(reason)
    else stopScreensaver(reason)
  }

  // A monitor reported activity: `source` is its stage.
  function handleActivity(source) {
    if (root.ownActionRecent) {
      logEvent("activity-ignored", source + " (own action)")
      return
    }
    if (root.away) {
      userReturned("activity")
      return
    }
    // Not away: a screensaver started by hand, or monitors switched off from
    // the panel.
    if (source === "watch") stopScreensaver("activity")
    else if (source === "standby") wakeDisplays("activity")
  }

  function handleIdleChanged() {
    logEvent("idle-monitor", root.cycleIdle ? "idle" : "active")
    if (!root.cycleIdle) {
      handleActivity("cycle")
      return
    }
    if (!root.cycleEnabled) return
    noteIdle(root.firstIdleTimeoutSeconds)
    // Once the lock has fired there is nothing left for the cycle to do
    // until the user is back.
    if (!root.cycleDoneThisAway) startIdleCycle()
  }

  function handleWatchIdleChanged() {
    if (!root.watchIdle) handleActivity("watch")
  }

  // --------------------------------------------------------------- standby

  // `hyprctl dispatch dpms off` is gone on Hyprland 0.56 (the argument is
  // parsed as Lua), so the dispatcher is reached through hl.dsp. The action
  // MUST be passed as `{action = "off"}`: hl.dsp.dpms("off"), and every other
  // shape tried, builds a valid dispatcher whose argument is then ignored, and
  // the dispatch *toggles*. Verified against /sys/class/drm/*/dpms, which is
  // also the only trustworthy read of the state (`hyprctl monitors` reports
  // dpmsStatus a dispatch behind). A toggle would be silently wrong here: two
  // stages racing, or a lost wake, would leave the desktop dark. With `action`
  // the dispatch is idempotent, so a redundant "on" costs nothing. That is
  // also why neither call is gated on standbyActive: Hyprland wakes the
  // monitors itself on input, and a service that still believed them off
  // would refuse the next standby. standbyActive only records the last
  // dispatch, for the status output.
  //
  // Monitors also come back on their own on key press or mouse move
  // (misc.key_press_enables_dpms and misc.mouse_move_enables_dpms are on in
  // Omarchy's defaults), but a wake from anywhere else would leave a black
  // desktop, so activity turns them on explicitly too. Off and on run one
  // step at a time and the latest request wins (requestDisplays): an "on"
  // dispatched while an older "off" was still in its screensaver cleanup was
  // overtaken by that off, leaving the monitors dark with standbyActive false.
  readonly property string dpmsOffCommand: "hyprctl eval 'hl.dispatch(hl.dsp.dpms({action = \"off\"}))'"
  readonly property string dpmsOnCommand: "hyprctl eval 'hl.dispatch(hl.dsp.dpms({action = \"on\"}))'"

  // The IPC standby is what a Hyprland keybind would call, and binds fire on
  // the key press: with misc.key_press_enables_dpms on, the release that
  // follows would switch the monitors straight back on. A short deferral
  // lets the release land first. (The panel's own "o" key runs on release
  // for the same reason and needs no delay.)
  Timer {
    id: ipcStandbyTimer
    interval: 500
    repeat: false
    onTriggered: root.standbyDisplays("ipc")
  }

  // A running screensaver is closed when the monitors go dark, for the same
  // reason none is started while they are (see launchScreensaver): its windows
  // would ride the monitor that drops out and come back broken. Its windows
  // are forgotten first so the closewindow events that follow do not read as
  // the user dismissing it; the pending lock keeps its timer. The kill is
  // the one omarchy-system-lock does, a no-op when nothing is running, and it
  // runs as the step *ahead of* the DPMS off: omarchy-screensaver's
  // exit handler restores the cursor through a Hyprland config keyword, and a
  // config change has Hyprland re-apply monitor state, which switches DPMS
  // back on. So the service waits for the screensaver scripts to be gone before
  // it turns the monitors off.
  readonly property string screensaverStopCommand: "pkill -x ttfx 2>/dev/null || true; timeout 1s pidwait -x ttfx 2>/dev/null || true; pkill -f '[o]rg.omarchy.screensaver' 2>/dev/null || true; timeout 2s pidwait -f '[o]marchy-screensaver$' 2>/dev/null || true"

  function standbyDisplays(reason) {
    root.standbyActive = true
    root.lastStandbyAt = nowIso()
    logEvent("standby", "displays off (" + (reason || "requested") + ")")
    markOwnAction()
    var tracked = root.screensaverWindowCount
    screensaverLaunchGraceTimer.stop()
    root.screensaverStartedThisCycle = false
    resetScreensaverWindows()
    logEvent("screensaver-stop", "standby (windows=" + tracked + ")")
    requestDisplays("off")
  }

  function wakeDisplays(reason) {
    root.standbyActive = false
    logEvent("standby", "displays on (" + (reason || "requested") + ")")
    requestDisplays("on")
  }

  // One DPMS step in flight, and on its end the state asked for last is
  // applied. Off is two steps in standbyOffProcess, the screensaver cleanup
  // and then the dispatch, so a wake during the cleanup skips the off; on is
  // one step in standbyOnProcess.
  function requestDisplays(state) {
    root.displaysWanted = state
    if (root.displaysStep !== "") {
      root.displaysRequestQueued = true
      logEvent("standby-queued", state + " after " + root.displaysStep)
      return
    }
    runDisplaysStep(state === "off" ? "cleanup" : "on")
  }

  function runDisplaysStep(step) {
    root.displaysStep = step
    var started = step === "on" ? runProcess(standbyOnProcess, "standby-on", root.dpmsOnCommand)
      : runProcess(standbyOffProcess, "standby-" + step, step === "cleanup" ? root.screensaverStopCommand : root.dpmsOffCommand)
    if (!started) root.displaysStep = ""
  }

  // The step's process exited.
  function displaysStepDone() {
    var finished = root.displaysStep
    var queued = root.displaysRequestQueued
    root.displaysStep = ""
    root.displaysRequestQueued = false
    if (finished === "cleanup" && root.displaysWanted === "off") runDisplaysStep("off")
    else if (finished === "cleanup" || queued) runDisplaysStep(root.displaysWanted === "off" ? "cleanup" : "on")
  }

  function handleStandbyIdleChanged() {
    logEvent("standby-monitor", root.standbyIdle ? "idle" : "active")
    if (root.standbyIdle) {
      if (root.standbyArmed) noteIdle(root.standbyTimeoutSeconds)
      return
    }
    handleActivity("standby")
  }

  // --------------------------------------------------------------- suspend

  // Suspend is asked of logind directly: the org.freedesktop.login1 Suspend
  // call, which is what Omarchy's own Suspend menu entry ends up making too.
  // Hibernate is the same path with logind's Hibernate call. With
  // suspendThenHibernate on, suspend calls SuspendThenHibernate, asked again
  // at that moment so a system where it has gone since still suspends.
  readonly property string logindCall: "busctl call org.freedesktop.login1 /org/freedesktop/login1 org.freedesktop.login1.Manager"
  readonly property string suspendCall: root.suspendThenHibernate
    ? "if [ \"$(" + root.logindCall + " CanSuspendThenHibernate)\" = 's \"yes\"' ]; then "
      + root.logindCall + " SuspendThenHibernate b true; else " + root.logindCall + " Suspend b true; fi"
    : root.logindCall + " Suspend b true"

  function suspendSystem(reason) {
    sleepSystem("suspend", root.suspendCall, suspendProcess, reason)
  }

  function hibernateSystem(reason) {
    sleepSystem("hibernate", root.logindCall + " Hibernate b true", hibernateProcess, reason)
  }

  function sleepSystem(label, call, process, reason) {
    logEvent(label + "-system", reason || "requested")
    root.lastSuspendAt = nowIso()
    // Resume must not land on monitors this service left in DPMS off: the
    // machine would look dead until something happened to poke them.
    wakeDisplays("suspend")
    // omarchy-sleep-lock.service locks the session on PrepareForSleep, but
    // that path only locks: it leaves a running screensaver alone, and with
    // the lock stage off the screensaver used to outlive the suspend and greet
    // the user on the desktop after the unlock. So the cycle is ended and
    // omarchy-system-lock (lock + kill the screensaver, as the lock stage
    // does) runs first, in the same shell as the suspend call so the suspend
    // cannot overtake it. logind refuses the call while a sleep inhibitor is
    // held ("Operation denied due to active block inhibitor"); the exit code
    // lands in the log either way.
    endIdleCycle()
    // Whatever idle time there is after the resume counts from scratch.
    endAway(label)
    runProcess(process, label, "omarchy-system-lock; " + call)
  }

  // Asked at start and each time the panel opens, since hibernation can be
  // set up or removed while the shell runs.
  function refreshHibernate() {
    if (!hibernateProbe.running) hibernateProbe.running = true
  }

  function applyHibernateProbe(text) {
    var values = {}
    var lines = String(text || "").split("\n")
    for (var i = 0; i < lines.length; i++) {
      var at = lines[i].indexOf("=")
      if (at > 0) values[lines[i].slice(0, at)] = lines[i].slice(at + 1).trim()
    }
    root.canHibernate = values.hibernate === "s \"yes\""
    root.canSuspendThenHibernate = values.then === "s \"yes\""
    root.hibernateDelay = values.delay || ""
    root.hibernateOnAC = IdleModel.systemdBool(values.onac, true)
    root.hasBattery = values.battery === "yes"
  }

  function handleHibernateIdleChanged() {
    logEvent("hibernate-monitor", root.hibernateIdle ? "idle" : "active")
    if (!root.hibernateIdle) {
      handleActivity("hibernate")
      return
    }
    if (root.hibernateArmed) noteIdle(root.hibernateTimeoutSeconds)
  }

  function handleSuspendIdleChanged() {
    logEvent("suspend-monitor", root.suspendIdle ? "idle" : "active")
    if (!root.suspendIdle) {
      handleActivity("suspend")
      return
    }
    if (root.suspendArmed) noteIdle(root.suspendTimeoutSeconds)
  }

  // ------------------------------------------------------------ status/IPC

  function stageEnabled(name) {
    if (name === "screensaver") return root.screensaverEnabled
    if (name === "standby") return root.standbyEnabled
    if (name === "lock") return root.lockEnabled
    if (name === "suspend") return root.suspendEnabled && !root.suspendOverridden
    if (name === "hibernate") return root.hibernateEnabled && root.canHibernate
    return false
  }

  function stageTimeout(name) {
    if (name === "screensaver") return root.screensaverTimeoutSeconds
    if (name === "standby") return root.standbyTimeoutSeconds
    if (name === "lock") return root.lockTimeoutSeconds
    if (name === "suspend") return root.suspendTimeoutSeconds
    if (name === "hibernate") return root.hibernateTimeoutSeconds
    return 0
  }

  function stageJson(name) {
    return { enabled: stageEnabled(name), timeout: stageTimeout(name) }
  }

  function statusJson() {
    return JSON.stringify({
      service: "omapower",
      plan: root.stageConfig.plan,
      source: root.stageConfig.source,
      configLoaded: root.powerConfigLoaded,
      appsKeepAwake: root.stageConfig.appsKeepAwake,
      appInhibitors: root.appInhibitors,
      enabled: root.idleEnabled,
      stayAwake: root.stayAwake,
      stockIdleEnabled: root.stockIdleEnabled,
      stayAwakeStateLoaded: root.stayAwakeStateLoaded,
      stayAwakeStatePath: root.stayAwakeStatePath,
      stages: {
        screensaver: stageJson("screensaver"),
        standby: stageJson("standby"),
        lock: stageJson("lock"),
        suspend: stageJson("suspend"),
        hibernate: stageJson("hibernate")
      },
      canHibernate: root.canHibernate,
      suspendThenHibernate: {
        enabled: root.suspendThenHibernate,
        available: root.canSuspendThenHibernate,
        hibernateDelay: root.hibernateDelay,
        hibernateOnAC: root.hibernateOnAC,
        battery: root.hasBattery,
        when: root.hibernateDelayText
      },
      idle: root.cycleIdle,
      standbyIdle: root.standbyIdle,
      standbyActive: root.standbyActive,
      suspendIdle: root.suspendIdle,
      away: root.away,
      awaySince: root.away ? new Date(root.awaySince).toISOString() : "",
      ownActionRecent: root.ownActionRecent,
      inIdleCycle: root.idledThisCycle,
      screensaverStarted: root.screensaverStartedThisCycle,
      firstTimeout: root.firstIdleTimeoutSeconds,
      screensaverDelay: root.screensaverDelaySeconds,
      lockDelay: root.lockDelaySeconds,
      screensaverWindows: root.screensaverWindowCount,
      monitors: {
        cycle: root.cycleMonitor !== null,
        cycleTimeout: root.cycleMonitor ? root.cycleMonitor.timeout : null,
        standby: root.standbyMonitor !== null,
        standbyTimeout: root.standbyMonitor ? root.standbyMonitor.timeout : null,
        suspend: root.suspendMonitor !== null,
        suspendTimeout: root.suspendMonitor ? root.suspendMonitor.timeout : null,
        hibernate: root.hibernateMonitor !== null,
        hibernateTimeout: root.hibernateMonitor ? root.hibernateMonitor.timeout : null,
        watch: root.watchMonitor !== null
      },
      timers: {
        screensaver: screensaverTimer.running,
        lock: lockTimer.running,
        screensaverLaunchGrace: screensaverLaunchGraceTimer.running
      },
      processes: {
        screensaver: screensaverProcess.running,
        lock: lockProcess.running,
        wake: wakeProcess.running,
        standbyOff: standbyOffProcess.running,
        standbyOn: standbyOnProcess.running,
        suspend: suspendProcess.running,
        hibernate: hibernateProcess.running
      },
      lastStandbyAt: root.lastStandbyAt,
      lastSuspendAt: root.lastSuspendAt,
      lastEvent: root.lastEvent,
      lastEventAt: root.lastEventAt
    })
  }

  // ---------------------------------------------------------- config

  // The app writes the file atomically (a rename), which the watcher
  // reports as a change like any other.
  function applyPowerConfigText(text) {
    var parsed = null
    try {
      var candidate = JSON.parse(String(text || ""))
      if (OmaModel.isObject(candidate)) parsed = candidate
    } catch (error) {
      if (String(text || "").length > 0) logEvent("config-invalid", String(error))
    }
    root.powerConfig = parsed
    root.powerConfigLoaded = parsed !== null
    logEvent("config", parsed ? "plan=" + root.stageConfig.plan + " source=" + root.stageConfig.source : "none, using Omarchy's idle settings")
  }

  function persistStayAwake(value) {
    var command = value
      ? "mkdir -p \"$HOME/.local/state/omarchy/indicators\" && touch \"$HOME/.local/state/omarchy/indicators/stay-awake\""
      : "rm -f \"$HOME/.local/state/omarchy/indicators/stay-awake\""

    if (stayAwakeStateWriter.running) {
      root.pendingStayAwakePersist = !!value
      root.hasPendingStayAwakePersist = true
      return
    }

    stayAwakeStateWriter.command = ["bash", "-lc", command]
    stayAwakeStateWriter.running = true
  }

  function refreshStayAwakeState() {
    if (!stayAwakeStateProbe.running) stayAwakeStateProbe.running = true
  }

  function refreshScreensaverToggle() {
    if (!screensaverToggleProbe.running) screensaverToggleProbe.running = true
  }

  function applyScreensaverOff(value, reason) {
    var off = !!value
    var changed = !root.screensaverToggleLoaded || root.screensaverOff !== off
    root.screensaverOff = off
    root.screensaverToggleLoaded = true
    if (changed) logEvent("screensaver-toggle", (off ? "off" : "on") + (reason ? " " + reason : ""))
  }

  function applyStayAwake(value, persist, reason) {
    var enabled = !!value
    var changed = !root.stayAwakeStateLoaded || root.stayAwake !== enabled

    if (persist) persistStayAwake(enabled)

    root.stayAwake = enabled
    root.stayAwakeStateLoaded = true

    if (!changed) return enabled ? "disabled" : "enabled"

    logEvent("stay-awake", (enabled ? "enabled" : "disabled") + (reason ? " " + reason : ""))
    if (enabled) {
      cancelIdleCycle("stay-awake")
      endAway("stay-awake")
      wakeDisplays("stay-awake")
    }
    else Qt.callLater(root.handleIdleChanged)

    return enabled ? "disabled" : "enabled"
  }

  // This plugin replaces omarchy.idle, so enabling it is the whole consent
  // needed to switch the stock service off: one `omarchy plugin add … --enable`
  // is the entire installation. Done once per shell session: a user who
  // deliberately re-enables the stock service afterwards gets the notice and
  // this one stays paused instead of fighting them for the setting.
  function handleStockIdle() {
    if (root.autoDisabledStockIdle) {
      logEvent("stock-idle-enabled", "paused until omarchy.idle is disabled")
      runProcess(notifyProcess, "notify",
        "omarchy-notification-send -g 󰒲 'OmaPower is paused' 'The stock idle service is on again: omarchy plugin disable omarchy.idle'")
      return
    }

    root.autoDisabledStockIdle = true
    logEvent("stock-idle-enabled", "disabling omarchy.idle")
    runProcess(stockIdleDisableProcess, "disable-stock-idle",
      "omarchy-shell shell setPluginEnabled omarchy.idle false")
  }

  onStockIdleEnabledChanged: if (stockIdleEnabled) handleStockIdle()

  function applyAppInhibitors(line) {
    var inhibitors
    try {
      inhibitors = JSON.parse(line).inhibitors
    } catch (error) {
      return
    }
    if (!Array.isArray(inhibitors)) return
    logEvent("app-inhibitors", inhibitors.map(function(inhibitor) { return inhibitor.app }).join(", ") || "none")
    root.appInhibitors = inhibitors
  }

  onAppInhibitedChanged: {
    if (appInhibited) {
      stopScreensaver("app-inhibit")
      cancelIdleCycle("app-inhibit")
      endAway("app-inhibit")
      wakeDisplays("app-inhibit")
    } else {
      Qt.callLater(root.handleIdleChanged)
    }
  }

  function setIdleEnabled(value) {
    return applyStayAwake(!value, true, "ipc")
  }

  // ------------------------------------------------------------- monitors

  // Quickshell 0.3.1 bug: when an IdleMonitor's timeout (or enabled) changes
  // it destroys and recreates its ext_idle_notification in place, and when the
  // allocator hands the new one the old address the isIdle binding sees no
  // change and keeps watching the dead object, so the monitor never fires again
  // (verified standalone: Hyprland logs "marked idle", QML isIdle stays
  // false). So a monitor is never reconfigured here: every enabled/timeout
  // combination is a brand-new IdleMonitor with the timeout set at creation,
  // and the previous one is retired and destroyed.
  Component {
    id: monitorComponent

    IdleMonitor {
      // "cycle" (screensaver + lock), "standby", "suspend", "hibernate" or "watch" (the
      // user coming back, see the away section); "retired" once replaced so a
      // signal from a monitor awaiting deletion cannot reach a handler.
      property string stage: ""
      onIsIdleChanged: {
        if (stage === "cycle") root.handleIdleChanged()
        else if (stage === "standby") root.handleStandbyIdleChanged()
        else if (stage === "suspend") root.handleSuspendIdleChanged()
        else if (stage === "hibernate") root.handleHibernateIdleChanged()
        else if (stage === "watch") root.handleWatchIdleChanged()
      }
    }
  }

  function armMonitor(current, wanted, timeoutSeconds, stage) {
    if (current) {
      if (wanted && current.timeout === timeoutSeconds) return current
      current.stage = "retired"
      current.destroy()
      logEvent("monitor-disarm", stage)
    }
    if (!wanted) return null
    var monitor = monitorComponent.createObject(root, { stage: stage, timeout: timeoutSeconds, respectInhibitors: stage !== "watch" && root.stageConfig.appsKeepAwake })
    if (!monitor) {
      logEvent("monitor-arm-failed", stage + " timeout=" + timeoutSeconds)
      return null
    }
    logEvent("monitor-arm", stage + " timeout=" + timeoutSeconds)
    return monitor
  }

  function syncMonitors() {
    var previousCycle = root.cycleMonitor
    var previousStandby = root.standbyMonitor
    var previousSuspend = root.suspendMonitor
    root.cycleMonitor = armMonitor(root.cycleMonitor, root.cycleEnabled, root.firstIdleTimeoutSeconds, "cycle")
    root.standbyMonitor = armMonitor(root.standbyMonitor, root.standbyArmed, root.standbyTimeoutSeconds, "standby")
    root.suspendMonitor = armMonitor(root.suspendMonitor, root.suspendArmed, root.suspendTimeoutSeconds, "suspend")
    var previousHibernate = root.hibernateMonitor
    root.hibernateMonitor = armMonitor(root.hibernateMonitor, root.hibernateArmed, root.hibernateTimeoutSeconds, "hibernate")
    var cycleRearmed = root.cycleMonitor !== previousCycle
    // While away, a re-armed cycle monitor keeps the cycle and the away state:
    // the watch monitor sees the user come back, and the stages are
    // rescheduled from awaySince. Ending them put the lock back by a full
    // cycle, or left a lock turned on mid-cycle unscheduled.
    var keepCycle = root.away && root.cycleMonitor !== null
    if (root.idledThisCycle && cycleRearmed && !keepCycle) cancelIdleCycle("monitor-rearm")
    // The away state ends when the cycle went off, or when nothing is armed
    // any more. A standby, suspend or hibernate change keeps it and
    // reschedules those from awaySince: ending it left a running cycle
    // behind, so input only closed the screensaver and the lock fired on the
    // user later.
    if ((cycleRearmed && !keepCycle)
      || (!root.cycleMonitor && !root.standbyMonitor && !root.suspendMonitor && !root.hibernateMonitor)) {
      endAway("monitor-rearm")
    } else if (root.away && (cycleRearmed || root.standbyMonitor !== previousStandby
      || root.suspendMonitor !== previousSuspend || root.hibernateMonitor !== previousHibernate)) {
      logEvent("away-reschedule", "monitor-rearm")
      scheduleAwayStages()
    }
    scheduleCycleStages()
  }

  onCycleEnabledChanged: syncMonitors()
  onFirstIdleTimeoutSecondsChanged: syncMonitors()
  // Switching standby off (or pausing it) with the monitors already dark would
  // leave nothing armed to wake them: bring them back first.
  onStandbyArmedChanged: {
    if (!standbyArmed) wakeDisplays("standby-disarmed")
    syncMonitors()
  }
  onStandbyTimeoutSecondsChanged: syncMonitors()
  onSuspendArmedChanged: syncMonitors()
  onSuspendTimeoutSecondsChanged: syncMonitors()
  onHibernateArmedChanged: syncMonitors()
  onHibernateTimeoutSecondsChanged: syncMonitors()
  // Screensaver and lock changes that leave the first deadline where it was
  // re-arm nothing, but a running cycle reschedules them (scheduleCycleStages).
  onScreensaverEnabledChanged: syncMonitors()
  onScreensaverTimeoutSecondsChanged: syncMonitors()
  onLockEnabledChanged: syncMonitors()
  onLockTimeoutSecondsChanged: syncMonitors()

  // Interval set by scheduleCycleStages, from awaySince.
  Timer {
    id: screensaverTimer
    repeat: false
    onTriggered: if (root.cycleEnabled && root.screensaverEnabled && root.idledThisCycle) root.launchScreensaver()
  }

  Timer {
    id: lockTimer
    repeat: false
    onTriggered: if (root.cycleEnabled && root.lockEnabled && root.idledThisCycle) root.lockSystem("lock-timeout")
  }

  Timer {
    id: screensaverLaunchGraceTimer
    interval: 3000
    repeat: false
    onTriggered: {
      if (root.cycleEnabled && root.idledThisCycle && root.screensaverStartedThisCycle && root.screensaverWindowCount === 0 && !root.cycleIdle) {
        root.cancelIdleCycle("screensaver-not-running")
      }
    }
  }

  // How long after an own action reported activity is still taken to be that
  // action. The watch monitor only reports the step from idle to active, so
  // input that began meanwhile and has not paused would go unseen: a mouse
  // kept moving while the screensaver came up would never end it. So when
  // the time runs out and the watch monitor is not idle, there is input
  // right now (within its 0.1 s), and it is acted on. A helper still running
  // then is checked again when it exits (onOwnActionRunningChanged): this
  // grace does not follow the helper's lifetime, which helperSeconds bounds.
  Timer {
    id: ownActionTimer
    interval: 1500
    repeat: false
    onTriggered: {
      if (root.ownActionRunning) return
      if ((root.away || root.screensaverWindowCount > 0) && root.watchMonitor && !root.watchIdle)
        root.handleInput("activity")
      // After this handler: the timer counts as running inside it.
      if (root.overdueDeferred) Qt.callLater(root.scheduleDeferredStages)
    }
  }

  Timer {
    id: standbyAwayTimer
    repeat: false
    onTriggered: root.fireAwayStandby()
  }

  Timer {
    id: suspendAwayTimer
    repeat: false
    onTriggered: root.fireAwaySuspend()
  }

  Timer {
    id: hibernateAwayTimer
    repeat: false
    onTriggered: root.fireAwayHibernate()
  }

  Connections {
    target: Hyprland
    function onRawEvent(event) { root.handleHyprlandEvent(event) }
  }

  // ------------------------------------------------------------ processes

  Process {
    id: screensaverProcess
    onExited: function(exitCode, exitStatus) {
      root.processExited("screensaver", exitCode, exitStatus)
      root.handleScreensaverLaunchExit(exitCode)
    }
  }
  Process {
    id: screensaverStopProcess
    onExited: function(exitCode, exitStatus) { root.processExited("screensaver-stop", exitCode, exitStatus) }
  }
  Process {
    id: lockProcess
    onExited: function(exitCode, exitStatus) { root.processExited("lock", exitCode, exitStatus) }
  }
  Process {
    id: wakeProcess
    onExited: function(exitCode, exitStatus) { root.processExited("wake", exitCode, exitStatus) }
  }
  Process {
    id: notifyProcess
  }
  Process {
    id: standbyOffProcess
    onExited: function(exitCode, exitStatus) {
      root.processExited("standby-" + root.displaysStep, exitCode, exitStatus)
      root.displaysStepDone()
    }
  }
  Process {
    id: standbyOnProcess
    onExited: function(exitCode, exitStatus) {
      root.processExited("standby-on", exitCode, exitStatus)
      root.displaysStepDone()
    }
  }
  Process {
    id: stockIdleDisableProcess
    onExited: function(exitCode, exitStatus) {
      root.processExited("disable-stock-idle", exitCode, exitStatus)
      if (exitCode === 0) {
        root.runProcess(notifyProcess, "notify",
          "omarchy-notification-send -g 󰒲 'OmaPower is on' 'The stock idle service (omarchy.idle) was disabled; OmaPower replaces it.'")
      } else {
        root.runProcess(notifyProcess, "notify",
          "omarchy-notification-send -g 󰒲 'OmaPower is paused' 'Could not disable the stock idle service: omarchy plugin disable omarchy.idle'")
      }
    }
  }
  Process {
    id: suspendProcess
    onExited: function(exitCode, exitStatus) { root.processExited("suspend", exitCode, exitStatus) }
  }
  Process {
    id: hibernateProcess
    onExited: function(exitCode, exitStatus) { root.processExited("hibernate", exitCode, exitStatus) }
  }
  Process {
    id: screensaverAdoptProbe
    command: ["hyprctl", "clients", "-j"]
    stdout: StdioCollector {
      onStreamFinished: root.adoptScreensaverWindows(text)
    }
  }
  Process {
    id: hibernateProbe
    // One key=value per line. cat-config prints sleep.conf and its drop-ins
    // in order, so the last assignment wins, as in systemd.
    command: ["bash", "-c", "echo \"hibernate=$(" + root.logindCall + " CanHibernate 2>/dev/null)\"; "
      + "echo \"then=$(" + root.logindCall + " CanSuspendThenHibernate 2>/dev/null)\"; "
      + "conf=$(systemd-analyze cat-config systemd/sleep.conf 2>/dev/null); "
      + "echo \"delay=$(sed -n 's/^[[:space:]]*HibernateDelaySec=[[:space:]]*//p' <<< \"$conf\" | tail -n 1)\"; "
      + "echo \"onac=$(sed -n 's/^[[:space:]]*HibernateOnACPower=[[:space:]]*//p' <<< \"$conf\" | tail -n 1)\"; "
      + "for t in /sys/class/power_supply/*/type; do [ \"$(cat \"$t\" 2>/dev/null)\" = Battery ] && { echo battery=yes; break; }; done; true"]
    stdout: StdioCollector {
      onStreamFinished: root.applyHibernateProbe(this.text)
    }
  }

  Process {
    id: stayAwakeStateProbe
    command: ["bash", "-c", "mkdir -p \"$HOME/.local/state/omarchy/indicators\"; if [[ -f $HOME/.local/state/omarchy/indicators/stay-awake ]]; then echo yes; else echo no; fi"]
    stdout: SplitParser {
      onRead: function(line) { root.applyStayAwake(String(line).trim() === "yes", false, "state-file") }
    }
    onExited: function() { stayAwakeStateDirWatcher.reload() }
  }

  Process {
    id: stayAwakeStateWriter
    onExited: function() {
      if (root.hasPendingStayAwakePersist) {
        var pending = root.pendingStayAwakePersist
        root.hasPendingStayAwakePersist = false
        root.persistStayAwake(pending)
        return
      }

      root.refreshStayAwakeState()
    }
  }

  FileView {
    id: stayAwakeStateDirWatcher
    path: root.stayAwakeStateDir
    watchChanges: true
    printErrors: false
    onFileChanged: root.refreshStayAwakeState()
  }

  // The screensaver switch is Omarchy's own toggle flag, watched so the
  // menu's "Toggle screensaver" and this service never disagree.
  Process {
    id: screensaverToggleProbe
    command: ["bash", "-c", "mkdir -p \"$HOME/.local/state/omarchy/toggles\"; if [[ -f $HOME/.local/state/omarchy/toggles/screensaver-off ]]; then echo yes; else echo no; fi"]
    stdout: SplitParser {
      onRead: function(line) { root.applyScreensaverOff(String(line).trim() === "yes", "toggle-file") }
    }
    onExited: function() { togglesDirWatcher.reload() }
  }

  Process {
    id: screensaverToggleWriter
    onExited: function() { root.refreshScreensaverToggle() }
  }

  FileView {
    id: powerConfigFile
    path: root.configPath
    watchChanges: true
    printErrors: false
    onLoaded: root.applyPowerConfigText(text())
    onLoadFailed: function(error) { root.applyPowerConfigText("") }
    onFileChanged: reload()
  }

  // The directory too: the file may not exist yet when the shell starts,
  // and a watch on a missing file never fires.
  FileView {
    id: powerConfigDirWatcher
    path: root.home + "/.config/omapower"
    watchChanges: true
    printErrors: false
    onFileChanged: powerConfigFile.reload()
  }

  // Omarchy's helper that answers org.freedesktop.ScreenSaver for apps
  // (browsers playing video, calls) and reports who holds an inhibit.
  Process {
    id: screensaverInhibitService
    command: ["/usr/bin/python3", Quickshell.env("OMARCHY_PATH") + "/shell/plugins/services/idle/screensaver.py"]
    // The helper exits when this pipe closes, so it cannot outlive the shell.
    stdinEnabled: true
    running: true
    stdout: SplitParser {
      onRead: function(line) { root.applyAppInhibitors(line) }
    }
    onExited: function(exitCode, exitStatus) {
      root.logEvent("process-exit", "screensaver-inhibit exitCode=" + exitCode + " status=" + exitStatus)
      root.appInhibitors = []
      if (exitCode !== 78) screensaverInhibitRestart.restart()
    }
  }

  Timer {
    id: screensaverInhibitRestart
    interval: 5000
    repeat: false
    onTriggered: screensaverInhibitService.running = true
  }

  FileView {
    id: togglesDirWatcher
    path: root.togglesDir
    watchChanges: true
    printErrors: false
    onFileChanged: root.refreshScreensaverToggle()
  }

  Component.onCompleted: {
    logEvent("service-ready")
    if (stockIdleEnabled) handleStockIdle()
    syncMonitors()
    refreshStayAwakeState()
    refreshScreensaverToggle()
    refreshHibernate()
    screensaverAdoptProbe.running = true
  }

  // Same target as omarchy.idle so `omarchy-shell idle …` keeps working.
  IpcHandler {
    target: "idle"

    function status(): string {
      return root.statusJson()
    }

    function debug(): string {
      return root.statusJson()
    }

    function enable(): string {
      return root.setIdleEnabled(true)
    }

    function disable(): string {
      return root.setIdleEnabled(false)
    }

    function toggle(): string {
      return root.setIdleEnabled(!root.idleEnabled)
    }

    // omarchy-shell idle stage <screensaver|standby|lock|suspend|hibernate>
    // Read-only: OmaPower's plans set the stages (`omapower set …`).
    function stage(name: string, action: string): string {
      if (!IdleModel.isStage(name)) return "unknown stage: " + name
      var act = String(action || "status")
      if (act !== "status") return "set by OmaPower: use the OmaPower app or `omapower set`"
      return root.stageEnabled(name) ? "on" : "off"
    }

    // omarchy-shell idle timeout <screensaver|standby|lock|suspend|hibernate>
    function timeout(name: string, seconds: string): string {
      if (!IdleModel.isStage(name)) return "unknown stage: " + name
      if (String(seconds || "") !== "") return "set by OmaPower: use the OmaPower app or `omapower set`"
      return String(root.stageTimeout(name))
    }

    // omarchy-shell idle screensaver  → screensaver now, even with the stage off
    function screensaver(): string {
      root.startScreensaver("ipc")
      return "ok"
    }

    function suspend(): string {
      root.suspendSystem("ipc")
      return "ok"
    }

    function hibernate(): string {
      if (!root.canHibernate) return "hibernation not available"
      root.hibernateSystem("ipc")
      return "ok"
    }

    // omarchy-shell idle standby  → monitors off now
    // omarchy-shell idle wake     → and back on
    function standby(): string {
      ipcStandbyTimer.restart()
      return "ok"
    }

    function wake(): string {
      root.wakeDisplays("ipc")
      return "ok"
    }
  }
}
