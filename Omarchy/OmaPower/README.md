# <img src="docs/icon.png" width="40" align="top"> OmaPower 2

OmaPower manages power plans for [Omarchy](https://omarchy.org). Compare plans,
choose one for each power source and see when the screensaver, lock, display and
sleep timers take effect. Each machine keeps its own settings.

![Tour of Plans, Plan settings, System and Awake, followed by automatic switching between High performance and Power saver.](docs/auto-switch.gif)

The demo uses a simulated laptop and sample app requests. It visits all four
tabs, then shows how unplugging and reconnecting the charger changes the active
plan. New installations start on **Balanced** with automatic switching off.

| Plans | Plan settings |
| --- | --- |
| ![Balanced selected alongside Power saver and High performance](docs/default-plans.png) | ![Default Balanced timers and power modes for AC and battery](docs/default-settings.png) |
| Compare plans and see when each idle timer fires. | Adjust each power source and preview the timing before saving. |

## Automatic plan switching

Open **Plans → Auto-switch** or press **A**. Turn on **Switch plans when power
changes**, choose the plans, then select **Done → Save changes**. The suggested
pair is **High performance** when plugged in and **Power saver** on battery.
You can assign any built-in or custom plan to either source.

The default is manual selection. An upgrade keeps your current plan and timers.
In manual mode, one plan supplies both the plugged-in and battery settings.
Automatic mode uses the plugged-in settings from one plan and the battery settings
from the other. A desktop without a battery uses the plugged-in plan.

[View the switching dialog](docs/auto-switch.png) · [See High performance on AC](docs/plans.png)

- The OmaPower idle service follows UPower changes while the window is closed.
  Omarchy’s battery service restores the saved power profile for each source.
  Available performance modes depend on your hardware.
- **Use plan** switches immediately. If automatic switching is on, OmaPower
  asks before turning it off. Disabling automatic switching keeps the plan
  in use. Deleting an assigned plan restores the suggested plan for that source.
- Plan edits wait for **Save changes**. **Cancel** discards them. Selecting a
  newly created plan also saves its pending edits after confirmation.

## The window

1. **Plans** compares the timers and power modes in a table. The rounded skyline
   changes with the active plan. The timeline groups actions that share a deadline.
   The bottom row lets you lock, blank the screen, sleep or hibernate immediately.
2. **Plan settings** previews edits for each power source. Changed fields have an
   accent border. The Plans timeline continues to show the saved configuration.
3. **System** controls the power button, laptop lid, lock screen delay, app
   requests, artwork and idle service. **Device details** lists capabilities.
4. **Awake** shows which apps have asked the screensaver service to pause idle
   timers, their reasons and whether those requests are honored. The list scrolls
   inside the page. It refreshes when you open the tab or return to the window.
   Use **Refresh** to check again. The list covers the requests reported by
   OmaPower’s idle service. Other system sleep blockers may have separate owners.

The **Stay awake** switch in the header pauses idle timers on this machine.
Turning it off restores normal behavior, including any app requests still active.

[Battery settings](docs/plan-settings.png) · [System preferences](docs/system.png) · [Awake with example app requests](docs/awake.png)

## Install or upgrade

From the [AI repository](https://github.com/devino21/AI), open `Omarchy/OmaPower`.
On Omarchy, make sure CMake, a C++ compiler, rsync and the Qt 6 development
packages are installed. The build script mirrors the source by
content to `~/.cache/omapower/source` so changes on a CIFS share build reliably.

```bash
bash bin/test
cmake --install ~/.cache/omapower/build --prefix ~/.local
omapower setup
```

Launch from **Omarchy Menu → Setup → OmaPower** or search for **OmaPower**
in the app launcher with **Super + Space**. The local installer and
`omapower setup` register the menu entry in
`~/.config/omarchy/extensions/omarchy-menu.jsonc`. Existing entries and
comments are preserved. Use `omapower menu install` or `omapower menu remove`
to manage only this entry.

Run `omapower setup` on upgrades too. It updates `omapower.idle` in
`~/.config/omarchy/plugins/omapower.idle/`, replacing Omarchy’s stock idle
service. The first setup inherits Omarchy’s screensaver, lock, power profile and
lock screen delay. Upgrades read version 1 plans and write the version 2 format
the next time you save.

A service update or lock screen display delay change requires a shell restart.
By default OmaPower restarts it for you. Disable **Restart the shell when needed**
in System or uncheck **Restart shell if needed** when saving to defer it.
The footer offers **Restart shell now** while a restart is pending.

`omapower uninstall` restores Omarchy’s idle service and removes the managed
menu entry, power key binding and lid override. Your plans and app installation
remain available.

## What it controls

| Setting | Scope | Mechanism |
|---|---|---|
| Screensaver, screen off, lock and sleep timers | Plan and power source | OmaPower idle service |
| Sleep, hibernate or sleep then hibernate | Plan and power source | Idle service and logind |
| Power mode | Plan and power source | Omarchy power profiles |
| Power button | Power source | Binding in `~/.config/hypr/bindings.lua` |
| Laptop lid | Power source | `/etc/systemd/logind.conf.d/90-omapower.conf`, requires authorization |
| Lock screen display timeout | Machine | User copy of Omarchy’s lock screen |
| Let apps keep this machine awake | Machine | Idle service |
| Stay awake | Machine | Omarchy’s **Super + Ctrl + I** toggle |
| Plan artwork | User | `~/.config/omapower/appearance.ini` |

## Command line

The CLI works without a display, including over SSH. Refer to plans by ID or
name. Quote names that contain spaces.

```bash
omapower status --json
omapower plans
omapower show balanced
omapower auto-switch                            # show both assignments and their enabled state
omapower auto-switch on high-performance power-saver
omapower auto-switch off                        # keep the plan in use
omapower plan balanced                          # select manually
omapower set balanced battery sleep 15m
omapower set balanced ac power-mode performance
omapower create "Travel" --from power-saver
omapower auto-switch on balanced "Travel"
omarchy-shell idle status                       # includes app requests
```

`omapower --help` lists all commands, including `buttons`, `lock-screen`,
`apps-keep-awake`, `auto-restart`, `rename`, `delete`, `reset` and `apply`.
`--restart` or `--no-restart` overrides the restart preference for one command.
Use `omapower export plans.json` and `omapower import plans.json` to copy a
configuration between machines. Import replaces the destination settings.

## Shortcuts

| Key | Action |
|---|---|
| 1 – 4 | Plans, Plan settings, System, Awake |
| A | Automatic plan switching |
| D | Device details |
| N | Create a power plan |
| Ctrl+S | Save changes |
| Tab / Space | Move between settings / open a drop-down |
| ? or F1 | Show shortcuts |
| Q or Ctrl+Q | Quit, prompting if there are unsaved edits |

## Development

The app and CLI share `~/.config/omapower/config.json`. The idle service watches
the file and resolves the current plan whenever power changes. Its idle engine
comes from Kike Ferrater’s [omarchy-power-saving](https://github.com/selfcrypto/omarchy-power-saving)
(MIT, `plugin/LICENSE.power-saving`), derived from Omarchy’s idle service.
The Qt Quick interface uses Material Dense, bundled neon illustrations and
Lucide icons (ISC and MIT, `share/LICENSE.lucide`).

- `bash bin/test` builds and runs tests offscreen using temporary settings.
- `python3 scripts/i18n-en.py` refreshes the English catalog.
- `/usr/lib/qt6/bin/qmllint --unqualified disable src/*.qml` checks QML.
- `omarchy agent look app -- ~/.cache/omapower/build/omapower` captures the
  window. The screenshots here use a simulated battery and example app requests.
- `omarchy plugin validate ./plugin` validates the service manifest.

## License

OmaPower is distributed under the [MIT license](LICENSE). See the bundled
[Lucide](share/LICENSE.lucide) and [idle service](plugin/LICENSE.power-saving) notices.
