# OmaWinSnap

Drag a floating window freely. Hold **Super** (the Windows key) when you want it to snap. OmaWinSnap is a native Hyprland plugin with edge previews, a layout picker and drag-to-restore.

![A title-bar drag reaches the left edge. The preview appears, disappears, and returns. The window snaps left, then restores when pulled away.](docs/snap-and-restore.gif)

## Try your first snap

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

On multiple monitors the preview follows the pointer, even at shared edges. Keep dragging through an edge to cross to the next screen. Existing shortcuts, tiled windows and right-button resizing keep their usual behavior.

## Install

If you already use the earlier Floating Snap build, disable it before loading OmaWinSnap. Both versions listen for the same window drags.

Tested with **Omarchy 4.6.1 and Hyprland 0.57.2** using the Lua configuration. This plugin runs inside the compositor. Review the source before loading it. You need Git, g++ with C++26 support, pkg-config, jq and the Hyprland development headers matching your running build.

1. Clone the AI repository and open `Omarchy/OmaWinSnap`. Build and check the plugin locally.

   ```sh
   ./build
   g++ -std=c++26 tests/zones.cpp -lhyprutils -o test-zones
   ./test-zones
   ```

2. For a first install, copy the plugin to a new user directory. If the directory already exists, see **Update** below.

   ```sh
   dest="$HOME/.config/hypr/OmaWinSnap"
   mkdir "$dest" && cp -R build control load.lua snap.cpp zones.hpp build-out "$dest/"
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
   ~/.config/hypr/OmaWinSnap/control status
   ```

   Expect an empty error list and `OmaWinSnap is on`. Try dragging a floating window to the left edge, then press Super to see the preview.

## Controls

```sh
~/.config/hypr/OmaWinSnap/control off
~/.config/hypr/OmaWinSnap/control on
~/.config/hypr/OmaWinSnap/control status
~/.config/hypr/OmaWinSnap/control rebuild
```

The on/off setting persists across logins. For removal, turn the plugin off, remove the `require` line, run `hyprctl reload` and check `hyprctl configerrors`. You can then remove the plugin's directory.

## Update

After pulling and reviewing new source, run these commands from the directory containing this README. Rebuilding enables the plugin.

```sh
dest="$HOME/.config/hypr/OmaWinSnap"
cp build control load.lua snap.cpp zones.hpp "$dest/" && "$dest/control" rebuild
```

A compiled plugin is specific to a Hyprland build. On login after a Hyprland update, the loader attempts a local rebuild if it cannot find a binary for the current commit. An incompatible release may require source changes. Check `~/.config/hypr/OmaWinSnap/build.log` if snapping stays off.

## Limits

The plugin skips pinned windows, groups, modal dialogs, special workspaces and forced aspect ratios. A preview is unavailable when an app's size limits prevent it from fitting the target. If a custom app header handles dragging itself, use Super and left-drag inside the window.
