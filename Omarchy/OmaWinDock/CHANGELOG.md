# Changelog

## 1.1.0 — 2026-12-16

### Added

- **Background styles:**
  - *Glassy*, as before.
  - *Solid*, in the theme's background color.
  - *Tinted with the line color*.
  - *Invisible: icons only*, with no shelf behind the icons.
- **Show the background:** show the shelf once a window is open, as Omarchy
  does, or always.
- **Background opacity:** how much of the desktop shows through a glassy or
  tinted shelf, from 30% to 100%.
- **Honeycomb color picker** for the line under open apps, in the style of
  Office and Paint. It has rings of colors around white, from pastel through
  pure to deep, a row of grays, and a box for an exact `#RRGGBB`. It replaces
  the ten preset circles. Colors apply as you pick them.
- **New hover effects:**
  - *Grow larger*
  - *Magnify*, where the icon and its neighbors grow in a wave, as on macOS
  - *Lift*, where the icon rises from the screen edge
  - *None*
- **Flash color:** apps that need attention can flash in a color you pick from
  the same honeycomb, or in the theme's urgent color.
- **C** opens the line color picker in the settings window.

### Fixed

- The shell now registers the dock as it loads it. Before, a read-only
  property made the registration fail, so every plugin rescan added another
  copy of the dock. The older copies stopped answering the pointer, and the
  Omarchy menu stopped opening.
- Previews now follow the pointer along the dock. Before, they only appeared
  for an app you came onto from outside the dock. Qt reports reaching the next
  app before leaving the last one, and that late leave closed the previews.
- Drop-downs in the settings window show their setting, not their first
  option.
- Q and ? no longer act while you type in the window's text fields.

## 1.0.0 — 2026-12-16

First release.

- A blue line under open apps that stretches under the app in focus.
- Live window previews on hover, for windows on any workspace or monitor and
  for minimized windows.
- Windows 11's tile highlight, click to minimize the app in focus, and
  flashing for apps that need attention.
- The settings window, under Setup › OmaWinDock, with a sample dock.
- The `omawindock` command line: `on`, `off`, `status`, `get`, `set`,
  `reset`, `menu` and `uninstall`.
