# OmaKeepOnScreen

**v0.4 · Testing preview** — This build is still being tested. Window placement may vary across monitor layouts. To pause it, choose **Setup → OmaKeepOnScreen → Off**.

Keep floating windows within reach on a multi-monitor Omarchy desktop. When you drop a window across two screens, **Snap Back** moves it onto the screen under your pointer and keeps the title bar clear of the desktop bar.

![A window gets stuck between stacked monitors. With Snap Back on, the same drop moves the window onto the upper monitor. Selecting a partly covered window brings it onto the screen under the pointer.](docs/keep-on-screen.gif)

*Illustrated demo · 15 seconds.* The first scene shows what can happen with OmaKeepOnScreen off. The next two show Snap Back on a pair of stacked monitors.

[Install](#install) · [Choose a mode](#modes) · [Settings](#settings) · [Remove](#remove)

## Install

Tested on **Omarchy 4.6.1 with Hyprland 0.57.2** and the Lua configuration. The module runs inside Hyprland. There’s nothing to compile.

From a checkout of [devino21/AI](https://github.com/devino21/AI), run these commands in your Hyprland session.

```sh
cd Omarchy/OmaKeepOnScreen
bash install
```

If you’re already in the app folder, just run `bash install`. Run it again after pulling updates. The installer copies the module to `~/.config/hypr/OmaKeepOnScreen/`, so the checkout can live on a network share.

The installer backs up your configuration before editing it. It adds a loader to `~/.config/hypr/hyprland.lua`, adds the settings to the standard Omarchy menu file at `~/.config/omarchy/extensions/omarchy-menu.jsonc`, and reloads Hyprland.

A fresh install reports `OmaKeepOnScreen is on: Mode: Snap Back (v0.4)`. Updates preserve your choices. If Hyprland fails to reload or reports a different mode, the installer restores the previous files.

**Try it.** In Snap Back mode, hold **Super** and left-drag a floating window until part of it crosses onto another screen. Release the button with your pointer still on the first screen. The window should slide back onto that screen. Repeat with the pointer over the second screen to bring it there instead.

## Modes

Imagine dropping a window across the top and right edges of screen 1, with the pointer still on screen 1. Here’s where the window lands in each mode.

![Snap Back brings the whole window onto screen 1. Title Bar Only brings the top down while the right side still crosses the edge. Leave In Place keeps the original position until you select the window again.](docs/modes.svg)

| Mode | What moves | When |
| --- | --- | --- |
| **Snap Back** (`snap`, default) | The whole window moves onto one screen. | After a drop, resize, open or selection. |
| **Title Bar Only** (`titlebar`) | A title bar on the screen above moves down onto the window’s own screen. The window can still hang over the sides or bottom. | At the same times as Snap Back. |
| **Leave In Place** (`leave`) | The whole window moves onto one screen. | When you switch away and select the window again. |

## Settings

Open the Omarchy menu and choose **Setup → OmaKeepOnScreen**. You can also open this menu directly with `omarchy menu summon setup.omakeeponscreen`.

![Omarchy settings menu with check marks beside On and Leave In Place. Off, Snap Back and Title Bar Only are also available.](docs/settings.png)

The check marks show the current state and mode. This example has **On** and **Leave In Place** selected. Pick **Snap Back** to match the demo. The menu confirms changes with a notification. You can choose a mode while the module is off and it will take effect when you switch it back on.

### Terminal controls

```sh
~/.config/hypr/OmaKeepOnScreen/control status
~/.config/hypr/OmaKeepOnScreen/control off
~/.config/hypr/OmaKeepOnScreen/control on
~/.config/hypr/OmaKeepOnScreen/control mode            # print the saved mode
~/.config/hypr/OmaKeepOnScreen/control mode titlebar   # snap, titlebar or leave
```

Add `--notify` to a change or status command for a desktop notification.

## Which screen gets the window?

Hyprland assigns each floating window to one monitor. A title bar that extends onto another monitor can be visible there but difficult to grab. OmaKeepOnScreen checks the window frame, including the border and Omarchy title bar, when it reaches another monitor.

- **Pointer selection or drop.** Snap Back uses the screen under the pointer if the pointer is on the window, or if you drop the window and it reaches that screen. Selecting by hover works with focus-follows-mouse. Leave In Place uses the same selection rule when you return to the window.
- **Other cases.** The module uses the window’s own screen if the center of its frame is there. Otherwise it leaves the window alone. Title Bar Only always uses the window’s own screen.
- **Oversized windows.** If the window can’t fit along an axis, Snap Back aligns it to the left or top of the usable area on that axis. It never resizes the window.
- **Unchanged windows.** Tiled, pinned, fullscreen and maximized windows are skipped, as are special workspaces such as the scratchpad. A window extending into empty space beyond the last monitor stays where it is.

## Remove

Run this from the app folder.

```sh
bash install --uninstall
```

The installer backs up both configuration files before removing its marked entries, reloads Hyprland and removes the installed module and its saved settings. It leaves unrelated files in place. If the installer reports damaged markers, check the `>>> OmaKeepOnScreen >>>` and `<<< OmaKeepOnScreen <<<` comments against your backups before retrying.

## How it works

[load.lua](load.lua) listens for Hyprland’s `window.active` and `window.open` signals and left or right mouse-button releases. The release bindings let the original click through, including **Super + left-drag** to move and **Super + right-drag** to resize. Leave In Place listens only for a change of active window.

The module waits 60 ms for Hyprland to finish positioning the window. It skips the check if the window moved or changed size. If you switch windows during the delay, it cancels the pending selection or drop. [geometry.lua](geometry.lua) computes the nearest position inside the target monitor’s usable area. For a cross-monitor move, the module moves the window to the workspace showing on that monitor, positions it and restores focus if needed.

## Tests

Run these from the app folder. The geometry tests use plain Lua. The installer tests use a temporary home directory, a stand-in for `hyprctl` and simulated Hyprland events to check all three modes.

```sh
lua tests/geometry_test.lua
bash tests/install_test.sh
```

The demo is drawn with Pycairo and FFmpeg. To regenerate it, run `python3 docs/make-demo-gif.py`.

## License

[MIT](LICENSE)
