# OmaWinSnap

## Now with keyboard snapping

Hold **Super** (the Windows key), press an arrow, and the window snaps. Keep pressing and it jumps across every screen you have.

![Super and the arrow keys light up as they are pressed. A window snaps to the left half, the right half, then the next screen. It becomes a quarter, fills the screen, moves to the screen above, returns to its own size and travels back to where it started.](docs/keyboard-snapping.gif)

*OmaWinSnap 2.0 on three screens. Twelve key presses, no mouse.*

Prefer the mouse? Drag a window and hold **Super** when you want it to snap. OmaWinSnap is a native Hyprland plugin for Omarchy with arrow keys, edge previews, a layout picker and drag-to-restore.

[Arrow keys](#arrow-keys) · [Mouse](#snap-with-the-mouse) · [Install](#install) · [Update from 1.0](#update)

## Arrow keys

Hold **Super** and press an arrow. The focused floating window moves one step each time.

| Key | Each press moves the window one step along |
| --- | --- |
| **Super + Left** | Left half → right half of the next screen → its left half → and so on |
| **Super + Right** | Right half → left half of the next screen → its right half → and so on |
| **Super + Up** | Maximized → maximized on the screen above |
| **Super + Down** | Back to its own size → the screen below |

From a half, **Up** and **Down** also reach the quarters. Going up: bottom quarter, half, top quarter, maximized. Going down: top quarter, half, bottom quarter, its own size. Left and Right keep a quarter a quarter.

- **Every screen is in reach.** Left and Right wrap around at the ends of a row. If no screen is directly beside this one, the window goes to the nearest one diagonally in that direction.
- **Its own size comes back.** The window remembers its size and place from before the first snap, whether you used the mouse or the keys. Pulling it away with the mouse restores it too.
- **Games are safe.** A fullscreen app never moves, and a screen showing one is passed over.
- **Maximized apps stay maximized.** Another window can pass over one, or fill the same screen, without shrinking it.
- **Fixed-size apps**, such as a calculator, keep their size and sit against the edge or corner.

### What happened to Super + arrow focus?

Omarchy uses these keys to move the focus between windows. They still do that for **tiled** windows. From a floating window, use **Super + Ctrl + Alt + arrow** to move the focus instead.

To put snapping on other keys and leave Omarchy's alone, set this above the `require` line in `~/.config/hypr/hyprland.lua`. Use `false` for mouse snapping only.

```lua
omawinsnap_keys = "SUPER + CTRL + ALT"
```

## Snap with the mouse

![A title-bar drag reaches the left edge. The preview appears, disappears, and returns. The window snaps left, then restores when pulled away.](docs/snap-and-restore.gif)

1. Drag a floating window by its title bar. You can also hold **Super** from the start and left-drag anywhere inside the window.
2. With **Super** held, move the pointer to an edge or corner. The blue outline shows where the window will land.
3. **Release the mouse first** to snap. **Release Super first** to cancel the preview and keep dragging.

Pull a snapped window away to restore its previous size.

### Edges and corners

| Hold Super to preview | Release the mouse to snap |
| --- | --- |
| ![The pointer at the left edge previews the left half](docs/preview.png) | ![The window fills the left half below the desktop bar](docs/half.png) |
| **Left or right edge** | Fill that half of the screen |
| ![The pointer at the upper-left corner previews one quarter](docs/corner-preview.png) | ![The window fills the upper-left quarter](docs/quarter.png) |
| **Any corner** | Fill that quarter of the screen |

### Top edge and layout picker

Release at the **top edge** to maximize while keeping the desktop bar visible. For more choices, touch the **top center**, then drag down into a small pane while still holding Super and the mouse button.

![The highlighted middle pane in the fourth layout previews the center third of the desktop](docs/layout-picker.png)

Here the middle pane of the fourth layout selects the center third. The six diagrams offer halves, two unequal splits, thirds, a half next to two quarters, and four quarters. Each drop places one window.

On multiple monitors the preview follows the pointer, even at shared edges. Keep dragging through an edge to cross to the next screen. Tiled windows and right-button resizing keep their usual behavior.

## Install

If you already use the earlier Floating Snap build, disable it before loading OmaWinSnap. Both versions listen for the same window drags.

Tested with **Omarchy 4.6.1 and Hyprland 0.57.2** using the Lua configuration. This plugin runs inside the compositor. Review the source before loading it. You need Git, g++ with C++26 support, pkg-config, jq and the Hyprland development headers matching your running build.

1. Clone the AI repository and open `Omarchy/OmaWinSnap`. Build and check the plugin locally. The commands start each script with `bash` and keep the test programs in a temporary folder, so they also work on a network share.

   ```sh
   bash build
   out="$(mktemp -d)"
   for t in zones moves; do g++ -std=c++26 "tests/$t.cpp" -lhyprutils -o "$out/$t" && "$out/$t"; done
   ```

2. For a first install, copy the plugin to a new user directory. If the directory already exists, see **Update** below.

   ```sh
   dest="$HOME/.config/hypr/OmaWinSnap"
   mkdir "$dest" && cp -R build control load.lua snap.cpp moves.hpp zones.hpp LICENSE build-out "$dest/"
   cp -p ~/.config/hypr/hyprland.lua ~/.config/hypr/hyprland.lua.bak.$(date +%s)
   ```

3. Add this line **once** at the end of `~/.config/hypr/hyprland.lua`, after the Omarchy defaults.

   ```lua
   require("hypr.OmaWinSnap.load")
   ```

4. Reload and check the result.

   ```sh
   hyprctl reload
   hyprctl configerrors
   bash ~/.config/hypr/OmaWinSnap/control status
   ```

   Expect an empty error list and `OmaWinSnap is on`. Click a floating window and press **Super + Left**. Then drag one to the left edge and press Super to see the preview.

## Controls

```sh
bash ~/.config/hypr/OmaWinSnap/control off
bash ~/.config/hypr/OmaWinSnap/control on
bash ~/.config/hypr/OmaWinSnap/control status
bash ~/.config/hypr/OmaWinSnap/control rebuild
```

The on/off setting persists across logins. For removal, turn the plugin off, remove the `require` line, run `hyprctl reload` and check `hyprctl configerrors`. You can then remove the plugin's directory.

## Update

After pulling and reviewing new source, run these commands from the directory containing this README. Rebuilding enables the plugin. Version 2.0 adds the file `moves.hpp` and takes over Super + arrow for floating windows.

```sh
dest="$HOME/.config/hypr/OmaWinSnap"
cp build control load.lua snap.cpp moves.hpp zones.hpp LICENSE "$dest/" && bash "$dest/control" rebuild
```

A compiled plugin is specific to a Hyprland build. On login after a Hyprland update, the loader attempts a local rebuild if it cannot find a binary for the current commit. An incompatible release may require source changes. Check `~/.config/hypr/OmaWinSnap/build.log` if snapping stays off.

## Limits

The plugin skips pinned windows, groups, modal dialogs, special workspaces and forced aspect ratios. On those, Super + arrow moves the focus as usual. A mouse preview is unavailable when an app's size limits prevent it from fitting the target. If a custom app header handles dragging itself, use Super and left-drag inside the window.

## License

[MIT](LICENSE)
