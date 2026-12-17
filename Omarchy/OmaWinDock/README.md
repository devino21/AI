# OmaWinDock

OmaWinDock brings Windows 11 taskbar features to the [Omarchy](https://omarchy.org) dock.

![Hover over Terminal to preview it, click to focus and minimize it, respond to a flashing Discord icon, and try the Magnify effect.](docs/dock.gif)

*This demo uses the interactive sample dock in OmaWinDock Settings. Try the same gestures there with your own pinned apps.*

## Features

- **A blue line under open apps.** The line is short for an open app and
  stretches under the app that has focus. Windows 11 animates it the same way.
- **Live window previews.** Point at an open app to see a live thumbnail of
  each of its windows, with the window's title. The previews include windows
  on other workspaces and monitors, and minimized windows. Click a thumbnail to
  switch to that window. Middle-click it or use its ✕ to close the window.
- **Windows 11 hover and click behavior.** Pointing at an app highlights a tile
  behind it. You can also choose grow, grow larger, a macOS-style magnifying
  wave, lift, or no effect. Clicking an app whose only window has focus
  minimizes that window. Shift-click or middle-click opens a new window.
- **Attention flashing.** An app that asks for attention flashes until you
  switch to it, in the theme's color or one you pick. If the dock is hidden,
  it appears for a few seconds.
- **Background styles.** The icons can stand on a glassy, solid or tinted
  shelf with adjustable opacity, or on nothing at all.
- **Taskbar settings.** You can set alignment, icon size, auto-hide, the line
  color, preview size and delay, and which displays show the dock. They are in
  their own window under **Setup › OmaWinDock** in the Omarchy menu.

![The OmaWinDock settings window, with a sample dock that follows the settings](docs/settings.png)

Everything else works as it does in Omarchy's own dock: pinned apps, drag to
reorder, right-click menus, the app grid, moving the dock to another edge and
the glassy shelf.

## Install

If you already have the AI repository, open `Omarchy/OmaWinDock`. For a fresh checkout of just this app, run these commands in a directory without an existing `AI` folder.

```bash
git clone --filter=blob:none --sparse https://github.com/devino21/AI.git
cd AI
git sparse-checkout set Omarchy/OmaWinDock
cd Omarchy/OmaWinDock
```

Build and test the app, install it for your user, then enable the dock.

```bash
bin/test
cmake --install ~/.cache/omawindock/build --prefix ~/.local
omawindock on
```

The `cmake --install` step installs:

- the `omawindock` binary
- its launcher entry and icon, so it appears under **Super + Space**
- the **Setup › OmaWinDock** entry in the Omarchy menu

`omawindock on` writes the dock plugin to
`~/.config/omarchy/plugins/omawindock.dock` and turns it on in place of
Omarchy's dock. You can also open the app and use the switch at the top of the
window.

The build works from a local copy under `~/.cache/omawindock`, because this
source can live on a network share that can't hold executables.
`OMAWINDOCK_BUILD_DIR` moves that copy.

## The settings

| Setting | Choices | Default |
| --- | --- | --- |
| Position | bottom, top, left, right | bottom |
| Alignment | center, start (Windows 11's left alignment) | center |
| Automatically hide the dock | never, when a window is open, always, turn the dock off | when a window is open |
| Icon size | 24–64 px, with Small / Medium / Large presets | 36 px |
| Background | glassy, solid, tinted with the line color, invisible (icons only) | glassy |
| Show the background | once a window is open, always | once a window is open |
| Background opacity | 30–100% | 35% |
| Show the apps button | on, off | on |
| Line under open apps | Windows blue, theme accent, custom (honeycomb picker or `#RRGGBB`) | Windows blue |
| Dim the line for apps not in focus | on, off | off |
| Pointing at an app | highlight (Windows 11), grow, grow larger, magnify (macOS), lift, none | highlight |
| Click the app in focus to minimize it | on, off | on |
| Flash apps that need attention | on, off, with the theme's color or your own | on, theme color |
| Show window previews | on, off | on |
| Preview size | small, medium, large | medium |
| Delay before showing | 0–1500 ms | 400 ms |
| Show the dock on | all displays, the display in focus, one named display | all displays |

Position, auto-hide, whether the background shows, and the pinned apps are
Omarchy's own dock settings. They are stored in `~/.config/omarchy/shell.json` and changed through
`omarchy dock`, so they still apply when you switch back. The rest are
OmaWinDock's own settings, stored in `~/.config/omawindock/settings.json`. The
dock follows changes to either file immediately.

See [CHANGELOG.md](CHANGELOG.md) for what changed in each release.

## Command line

```text
omawindock                  open the settings window
omawindock on | off         use OmaWinDock, or go back to Omarchy's dock
omawindock status [--json]  which dock runs, and how OmaWinDock is installed
omawindock get [key]        print the settings, or one of them
omawindock set <key> <value>
omawindock reset            put every setting back to its default
omawindock restart-shell    load a newer dock into the running shell
omawindock menu install|remove
omawindock uninstall        go back to Omarchy's dock and remove the plugin and menu entry
```

For example, `omawindock set alignment start` and
`omawindock set indicatorColor accent`. `omawindock --help` lists every key.

The dock answers two shell calls. `omarchy-shell omarchy.dock status` reports
the dock's state as JSON. `omarchy-shell omarchy.dock peek <desktop-id>` opens
an app's previews without the pointer.

## Shortcuts

| Key | Action |
| --- | --- |
| Tab | Move between settings |
| Space | Flip a switch or open a list |
| C | Pick the line color |
| Ctrl+R | Check which dock is running |
| ? or F1 | Show or hide the shortcuts |
| Q or Ctrl+Q | Quit |

## How it fits into Omarchy

The dock is a shell plugin forked from Omarchy's own dock (`omarchy.dock`, MIT;
see `plugin/LICENSE.omarchy`). Its manifest marks it as a clone of
`omarchy.dock`. Because of this, enabling it turns Omarchy's dock off, and
disabling it with `omawindock off` brings Omarchy's dock back.

The settings app is built with Qt Quick like Omarchy's other apps. It follows
the Omarchy theme and language live. It runs the plugin's own
`WinDockModel.js` for every default and limit, so the app and the dock can't
disagree.

The shell keeps a running dock until it restarts. When a newer OmaWinDock is
installed, the app updates the plugin files and offers to restart the shell to
load them. `omawindock on` restarts the shell by itself when it needs to.

## Uninstall

```bash
omawindock uninstall
xargs rm < ~/.cache/omawindock/build/install_manifest.txt
```

The settings stay in `~/.config/omawindock` until you delete that folder.
