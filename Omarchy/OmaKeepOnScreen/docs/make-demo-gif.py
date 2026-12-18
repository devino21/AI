#!/usr/bin/env python3
"""Draw docs/keep-on-screen.gif: the stuck title bar, then the fix.

An illustration, not a screen capture: two stacked screens and a floating
window. Three scenes: without OmaKeepOnScreen a window dragged up over the
edge is left with its title bar stuck on the screen above; with it, the
dropped window lands on that screen; and a window spread over both screens,
covered on one, comes to the screen you touch it on. Needs pycairo and
ffmpeg. Run from anywhere: python3 docs/make-demo-gif.py
"""
import math
import os
import subprocess
import sys
import tempfile

import cairo

W, H = 960, 540
FPS = 14

# Screens: 16:9, stacked, the upper one directly above the lower one.
SW, SH = 432, 243
BEZEL, GAP = 7, 6
UX, UY = 30 + BEZEL, 10 + BEZEL                  # upper screen, inner top-left
LX, LY = UX, UY + SH + BEZEL + GAP + BEZEL       # lower screen, inner top-left
BAR, TITLEBAR, BORDER = 13, 15, 2
WIN_W, WIN_H = 250, 150

SANS = "Liberation Sans"
MONO = "JetBrainsMono Nerd Font"

BG = "#0f1019"
BAR_BG = "#11111b"
CARD_BG = "#222738"
TEXT = "#c0caf5"
DIM = "#565f89"
MUTED = "#8a93b5"
BLUE = "#7aa2f7"
GREEN = "#9ece6a"
RED = "#f7768e"
TITLE_BG = "#3b3f4c"
WIN_BG = "#24283b"
INACTIVE = "#565f89"


def rgb(hex_color, alpha=1.0):
    h = hex_color.lstrip("#")
    return tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)) + (alpha,)


def ease(x):
    x = max(0.0, min(1.0, x))
    return x * x * (3 - 2 * x)


def lerp(a, b, x):
    return a + (b - a) * x


def span(t, start, end):
    """0 before start, 1 after end, eased in between."""
    return ease((t - start) / (end - start))


def rounded(ctx, x, y, w, h, r):
    ctx.new_sub_path()
    ctx.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    ctx.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    ctx.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    ctx.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
    ctx.close_path()


def text(ctx, s, x, y, size, color, font=SANS, bold=False, align="left"):
    ctx.select_font_face(font, cairo.FONT_SLANT_NORMAL,
                         cairo.FONT_WEIGHT_BOLD if bold else cairo.FONT_WEIGHT_NORMAL)
    ctx.set_font_size(size)
    ext = ctx.text_extents(s)
    if align == "center":
        x -= ext.x_advance / 2
    elif align == "right":
        x -= ext.x_advance
    ctx.set_source_rgba(*rgb(color) if isinstance(color, str) else color)
    ctx.move_to(x, y)
    ctx.show_text(s)


# Screens, in "layout" coordinates: the lower screen spans y 0..SH, the upper
# one y -SH..0, both x 0..SW. Each knows where its inside sits on the canvas.
SCREENS = [
    {"name": "upper", "top": -SH, "px": UX, "py": UY},
    {"name": "lower", "top": 0, "px": LX, "py": LY},
]


def to_canvas(screen, lx, ly):
    return screen["px"] + lx, screen["py"] + (ly - screen["top"])


def screen_of(ly):
    return SCREENS[0] if ly < 0 else SCREENS[1]


STARS = [((i * 97) % SW, (i * 53) % (SH - 30) + 18, 0.4 + (i % 3) * 0.2) for i in range(1, 40)]


def draw_wallpaper(ctx, screen):
    x, y = screen["px"], screen["py"]
    grad = cairo.LinearGradient(0, y, 0, y + SH)
    grad.add_color_stop_rgb(0, *rgb("#1b1d3a")[:3])
    grad.add_color_stop_rgb(0.65, *rgb("#3b3266")[:3])
    grad.add_color_stop_rgb(1, *rgb("#6a3f74")[:3])
    ctx.set_source(grad)
    ctx.rectangle(x, y, SW, SH)
    ctx.fill()
    for sx, sy, a in STARS:
        ctx.set_source_rgba(1, 1, 1, a * 0.6)
        ctx.rectangle(x + sx, y + sy, 1.3, 1.3)
        ctx.fill()
    # Hills along the bottom.
    ctx.set_source_rgba(*rgb("#1f1a3a"))
    ctx.move_to(x, y + SH)
    for i in range(0, SW + 1, 8):
        ctx.line_to(x + i, y + SH - 26 - 14 * math.sin(i / 37.0) - 8 * math.sin(i / 13.0))
    ctx.line_to(x + SW, y + SH)
    ctx.close_path()
    ctx.fill()


def draw_bar(ctx, screen):
    x, y = screen["px"], screen["py"]
    ctx.set_source_rgba(*rgb(BAR_BG))
    ctx.rectangle(x, y, SW, BAR)
    ctx.fill()
    ctx.set_source_rgba(*rgb(BLUE))
    cx, cy = x + 9, y + BAR / 2
    ctx.move_to(cx, cy - 3.5)
    ctx.line_to(cx + 3.5, cy)
    ctx.line_to(cx, cy + 3.5)
    ctx.line_to(cx - 3.5, cy)
    ctx.close_path()
    ctx.fill()
    for i, n in enumerate("1234"):
        text(ctx, n, x + 20 + i * 11, y + 9.5, 8, MUTED, MONO)
    text(ctx, "10:24", x + SW - 8, y + 9.5, 8, TEXT, MONO, align="right")


def draw_window(ctx, wx, wy, w, h, title, active, fail=0.0, lines=5):
    """Draw a floating window whose contents start at layout (wx, wy), on
    every screen it touches, clipped to each screen."""
    for screen in SCREENS:
        ctx.save()
        ctx.rectangle(screen["px"], screen["py"], SW, SH)
        ctx.clip()
        x, y = to_canvas(screen, wx, wy)
        top = y - TITLEBAR
        # Frame
        ctx.set_source_rgba(*rgb(BLUE if active else INACTIVE))
        rounded(ctx, x - BORDER, top - BORDER, w + 2 * BORDER, h + TITLEBAR + 2 * BORDER, 4)
        ctx.fill()
        ctx.set_source_rgba(*rgb(WIN_BG))
        ctx.rectangle(x, y, w, h)
        ctx.fill()
        ctx.set_source_rgba(*rgb(TITLE_BG))
        ctx.rectangle(x, top, w, TITLEBAR)
        ctx.fill()
        text(ctx, title, x + w / 2, top + 10.5, 8.5, TEXT, align="center")
        # Placeholder content
        for i in range(lines):
            lw = [0.62, 0.8, 0.45, 0.7, 0.55, 0.66][i % 6] * (w - 28)
            ctx.set_source_rgba(*rgb(GREEN if i == 0 else MUTED, 0.9 if i == 0 else 0.45))
            rounded(ctx, x + 14, y + 16 + i * 18, lw, 6, 3)
            ctx.fill()
        if fail > 0:
            ctx.set_source_rgba(*rgb(RED, fail))
            ctx.set_line_width(2)
            ctx.set_dash([5, 3])
            ctx.rectangle(x - 1, top - 1, w + 2, TITLEBAR + 2)
            ctx.stroke()
            ctx.set_dash([])
        ctx.restore()


def draw_monitors(ctx):
    for screen in SCREENS:
        x, y = screen["px"], screen["py"]
        ctx.set_source_rgba(*rgb("#05050a"))
        rounded(ctx, x - BEZEL, y - BEZEL, SW + 2 * BEZEL, SH + 2 * BEZEL, 8)
        ctx.fill()
        ctx.set_source_rgba(*rgb("#2c2d3f"))
        ctx.set_line_width(1)
        rounded(ctx, x - BEZEL + 0.5, y - BEZEL + 0.5, SW + 2 * BEZEL - 1, SH + 2 * BEZEL - 1, 8)
        ctx.stroke()


def draw_cursor(ctx, lx, ly, pressed, fail):
    screen = screen_of(ly)
    x, y = to_canvas(screen, lx, ly)
    if pressed > 0:
        ctx.set_source_rgba(*rgb(RED if fail else "#ffffff", 0.75 * pressed))
        ctx.set_line_width(2)
        ctx.new_path()
        ctx.arc(x, y, 6 + 6 * pressed, 0, 2 * math.pi)
        ctx.stroke()
    pts = [(0, 0), (0, 17), (4.5, 13), (7.5, 20), (10, 19), (7, 12.5), (12.5, 12.5)]
    ctx.move_to(x + pts[0][0], y + pts[0][1])
    for px, py in pts[1:]:
        ctx.line_to(x + px, y + py)
    ctx.close_path()
    ctx.set_source_rgba(1, 1, 1, 1)
    ctx.fill_preserve()
    ctx.set_source_rgba(0, 0, 0, 1)
    ctx.set_line_width(1.2)
    ctx.stroke()


def draw_toast(ctx, lx, ly, alpha):
    if alpha <= 0:
        return
    screen = screen_of(ly)
    x, y = to_canvas(screen, lx, ly)
    label = "Can't grab it here"
    ctx.select_font_face(SANS, cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD)
    ctx.set_font_size(11)
    w = ctx.text_extents(label).x_advance + 32
    bx, by = x + 18, y + 18
    ctx.set_source_rgba(*rgb(RED, alpha))
    rounded(ctx, bx, by, w, 20, 10)
    ctx.fill()
    dark = (0.07, 0.07, 0.1, alpha)
    ctx.set_source_rgba(*dark)
    ctx.set_line_width(1.8)
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    ctx.move_to(bx + 9, by + 6.5)
    ctx.line_to(bx + 16, by + 13.5)
    ctx.move_to(bx + 16, by + 6.5)
    ctx.line_to(bx + 9, by + 13.5)
    ctx.stroke()
    text(ctx, label, bx + 23, by + 14, 11, dark, bold=True)


CARD = {"x": 500, "y": 42, "w": 432, "h": 456}
SECTIONS = [
    ("WITHOUT", ["Drag a window up over the edge", "Its title bar is stuck up there"]),
    ("WITH OMAKEEPONSCREEN", ["Drop it: it lands on that screen", "Spread out? Touch it where you see it",
                              "It comes to you, ready to drag"]),
]


def draw_card(ctx, active_section, active_step):
    x, y, w, h = CARD["x"], CARD["y"], CARD["w"], CARD["h"]
    ctx.set_source_rgba(*rgb(CARD_BG))
    rounded(ctx, x, y, w, h, 10)
    ctx.fill_preserve()
    ctx.set_source_rgba(*rgb(BLUE, 0.9))
    ctx.set_line_width(1.5)
    ctx.stroke()

    cx, cy = x + 30, y + 44
    ctx.set_source_rgba(*rgb(BLUE))
    ctx.move_to(cx, cy - 13)
    ctx.line_to(cx + 6, cy - 7)
    ctx.line_to(cx, cy - 1)
    ctx.line_to(cx - 6, cy - 7)
    ctx.close_path()
    ctx.fill()
    text(ctx, "OmaKeepOnScreen", x + 46, cy, 20, BLUE, MONO, bold=True)
    text(ctx, "Never lose a title bar to the screen next door", x + 24, cy + 26, 12.5, MUTED)

    yy = cy + 70
    for si, (heading, steps) in enumerate(SECTIONS):
        on = si == active_section
        text(ctx, heading, x + 24, yy, 13, (RED if si == 0 else GREEN) if on else DIM, MONO, bold=True)
        yy += 32
        for i, step in enumerate(steps):
            current = on and i == active_step
            done = on and i < active_step
            if current:
                ctx.set_source_rgba(*rgb(BLUE, 0.16))
                rounded(ctx, x + 14, yy - 21, w - 28, 31, 6)
                ctx.fill()
                ctx.set_source_rgba(*rgb(BLUE))
                ctx.rectangle(x + 14, yy - 21, 3, 31)
                ctx.fill()
            color = TEXT if (current or done) else DIM
            text(ctx, f"{i + 1:02d}", x + 28, yy, 14, GREEN if (current or done) else DIM, MONO)
            text(ctx, step, x + 64, yy, 14, color, MONO)
            yy += 36
        yy += 18

    # Where the modes live.
    ctx.set_source_rgba(*rgb(DIM, 0.6))
    ctx.rectangle(x + 24, y + h - 62, w - 48, 1)
    ctx.fill()
    text(ctx, "Modes in Setup \u203a OmaKeepOnScreen", x + 24, y + h - 38, 12.5, MUTED)
    text(ctx, "Snap Back \u00b7 Title Bar Only \u00b7 Leave In Place", x + 24, y + h - 18, 12.5, TEXT)


# Positions are layout coordinates (see SCREENS): the lower screen spans y
# 0..SH, the upper one -SH..0. A window's position is its contents' top-left;
# its title bar sits TITLEBAR above that.
FRAME_H = WIN_H + TITLEBAR + 2 * BORDER
ON_UPPER_Y = -FRAME_H + TITLEBAR + BORDER     # wholly on the upper screen, at its bottom
LIFT = 85                                     # how far each drag pulls the window up


def base(section, step):
    return {"win": [90.0, 70.0], "cursor": [330.0, 200.0], "pressed": 0.0, "fail": 0.0,
            "toast": 0.0, "active": True, "overlay": False, "section": section, "step": step}


def go(s, start, end, t, t0, t1, key="cursor"):
    k = span(t, t0, t1)
    s[key] = [lerp(start[0], end[0], k), lerp(start[1], end[1], k)]
    return k


def press(t, down, up, ramp=0.15):
    if t < down or t >= up:
        return 0.0
    return min(1.0, (t - down) / ramp)


def scene_without(t):
    """Drag a window up over the edge and drop it: its title bar is stuck."""
    s = base(0, 0 if t < 2.5 else 1)
    grab = (215.0, 70.0 - TITLEBAR / 2)
    go(s, s["cursor"], grab, t, 0.5, 1.2)
    s["pressed"] = press(t, 1.2, 2.45)
    if t >= 1.2:
        k = span(t, 1.35, 2.35)
        s["win"][1] = 70.0 - LIFT * k
        s["cursor"] = [grab[0], grab[1] - LIFT * k]
    stuck = (grab[0], grab[1] - LIFT)
    if t >= 2.5:
        go(s, stuck, (250.0, -60.0), t, 2.5, 2.9)
    if t >= 2.9:
        go(s, (250.0, -60.0), stuck, t, 2.9, 3.3)
    if t >= 3.4:
        s["pressed"] = press(t, 3.4, 4.3)
        go(s, stuck, (305.0, -95.0), t, 3.55, 4.3)
    s["fail"] = span(t, 3.55, 3.8) * (1 - span(t, 4.4, 4.8))
    s["toast"] = s["fail"]
    return s


def scene_drop(t):
    """The same drag with OmaKeepOnScreen: dropped, it lands on that screen."""
    s = base(1, 0)
    grab = (215.0, 70.0 - TITLEBAR / 2)
    go(s, s["cursor"], grab, t, 0.3, 1.0)
    s["pressed"] = press(t, 1.0, 2.1)
    if t >= 1.0:
        k = span(t, 1.15, 2.0)
        s["win"][1] = 70.0 - LIFT * k
        s["cursor"] = [grab[0], grab[1] - LIFT * k]
    if t >= 2.15:
        s["win"][1] = lerp(70.0 - LIFT, ON_UPPER_Y, span(t, 2.15, 2.9))
    return s


def scene_touch(t):
    """Spread over two screens and covered on its own: touch it where you see
    it and it comes to that screen, under the pointer."""
    s = base(1, 1 if t < 2.5 else 2)
    s["overlay"] = True
    s["win"] = [150.0, -40.0]
    s["active"] = t >= 1.45
    touch = (250.0, -25.0)
    go(s, s["cursor"], touch, t, 0.4, 1.4)
    if t >= 1.5:
        s["win"][1] = lerp(-40.0, ON_UPPER_Y, span(t, 1.5, 2.3))
    grab = (250.0, ON_UPPER_Y - TITLEBAR / 2)
    if t >= 2.5:
        go(s, touch, grab, t, 2.5, 3.1)
    if t >= 3.1:
        s["pressed"] = press(t, 3.1, 4.3)
        k = span(t, 3.25, 4.2)
        s["win"] = [150.0 - 90 * k, ON_UPPER_Y]
        s["cursor"] = [grab[0] - 90 * k, grab[1]]
    return s


SCENES = [(scene_without, 4.9), (scene_drop, 3.8), (scene_touch, 5.4)]
FADE_FRAMES = 5


def render(s):
    surface = cairo.ImageSurface(cairo.FORMAT_RGB24, W, H)
    ctx = cairo.Context(surface)
    ctx.set_source_rgba(*rgb(BG))
    ctx.paint()

    draw_monitors(ctx)
    for screen in SCREENS:
        draw_wallpaper(ctx, screen)

    # Something of its own on the screen above.
    draw_window(ctx, 20, -SH + BAR + TITLEBAR + 18, 150, 95, "Terminal", False, lines=3)
    draw_window(ctx, s["win"][0], s["win"][1], WIN_W, WIN_H, "Notes", s["active"], s["fail"])
    if s["overlay"]:
        # A big window on the lower screen, in front of the one we want.
        draw_window(ctx, 16, BAR + TITLEBAR + 8, SW - 32, SH - BAR - TITLEBAR - 18, "Browser", False, lines=6)
    for screen in SCREENS:
        draw_bar(ctx, screen)
    draw_cursor(ctx, s["cursor"][0], s["cursor"][1], s["pressed"], s["fail"] > 0)
    draw_toast(ctx, s["cursor"][0], s["cursor"][1], s["toast"])
    draw_card(ctx, s["section"], s["step"])
    return surface


def blend(a, b, alpha):
    out = cairo.ImageSurface(cairo.FORMAT_RGB24, W, H)
    ctx = cairo.Context(out)
    ctx.set_source_surface(a)
    ctx.paint()
    ctx.set_source_surface(b)
    ctx.paint_with_alpha(alpha)
    return out


def frames():
    """Every frame in order: each scene, a short cross-fade into the next, and
    one back to the start so the loop doesn't jump."""
    out = []
    firsts = [render(scene(0)) for scene, _ in SCENES]
    for n, (scene, length) in enumerate(SCENES):
        count = int(length * FPS)
        for i in range(count):
            out.append(render(scene(i / FPS)))
        last = out[-1]
        nxt = firsts[(n + 1) % len(SCENES)]
        for i in range(1, FADE_FRAMES + 1):
            out.append(blend(last, nxt, i / (FADE_FRAMES + 1)))
    return out


def main():
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "keep-on-screen.gif")
    with tempfile.TemporaryDirectory() as tmp:
        all_frames = frames()
        for i, surface in enumerate(all_frames):
            surface.write_to_png(os.path.join(tmp, f"{i:04d}.png"))
        pattern = os.path.join(tmp, "%04d.png")
        palette = os.path.join(tmp, "palette.png")
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-framerate", str(FPS), "-i", pattern,
                        "-vf", "palettegen=max_colors=128:stats_mode=full", palette], check=True)
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-framerate", str(FPS), "-i", pattern, "-i", palette,
                        "-lavfi", "paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle",
                        "-loop", "0", out], check=True)
    print(f"Wrote {out} ({len(all_frames)} frames, {len(all_frames) / FPS:.1f} s, "
          f"{os.path.getsize(out) // 1024} KiB)")


if __name__ == "__main__":
    sys.exit(main())
