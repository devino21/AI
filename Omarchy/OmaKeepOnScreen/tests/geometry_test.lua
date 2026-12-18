-- Run from the project folder: lua tests/geometry_test.lua
local here = (arg and arg[0] or ""):match("^(.*)/tests/[^/]*$") or "."
local g = dofile(here .. "/geometry.lua")

local failures, count = 0, 0
local function check(name, got, want_x, want_y)
  local got_x, got_y = got[1], got[2]
  count = count + 1
  if got_x ~= want_x or got_y ~= want_y then
    failures = failures + 1
    print(("FAIL %s: got %s,%s want %s,%s"):format(name, tostring(got_x), tostring(got_y),
      tostring(want_x), tostring(want_y)))
  end
end

-- Four 2560x1440 screens: three in a row, one above the middle-right one.
local top    = g.screen({ x = 5120, y = -1440, width = 2560, height = 1440, scale = 1 })
local left   = g.screen({ x = 2560, y = 0, width = 2560, height = 1440, scale = 1 })
local middle = g.screen({ x = 5120, y = 0, width = 2560, height = 1440, scale = 1 })
local right  = g.screen({ x = 7680, y = 0, width = 2560, height = 1440, scale = 1 })
local area = g.usable(middle, { top = 34 })
local others = { top, left, right }

local function frame(x, y, w, h) return { x = x, y = y, width = w or 1104, height = h or 794 } end

-- Title bar up on the screen above: drops to just below the bar.
check("over top edge", { g.target(frame(5848, -22), middle, area, others) }, 5848, 34)
-- Hanging off the right into the next screen: slides back in.
check("over right edge", { g.target(frame(6898, 268), middle, area, others) }, 6576, 268)
-- Hanging off the left: slides back in.
check("over left edge", { g.target(frame(5000, 300), middle, area, others) }, 5120, 300)
-- Over a corner, both ways at once.
check("over corner", { g.target(frame(7000, -100), middle, area, others) }, 6576, 34)
-- Fully on its screen: left alone.
check("inside", { g.target(frame(5848, 300), middle, area, others) }, nil, nil)
-- Only under its own bar, no other screen touched: left alone.
check("under own bar", { g.target(frame(5848, 10), middle, area, others) }, nil, nil)
-- Off the bottom where no screen is: left alone.
check("off into nothing", { g.target(frame(5848, 1000), middle, area, others) }, nil, nil)
-- Mostly on another screen: never sent flying back.
check("mostly elsewhere", { g.target(frame(7398, 268), middle, area, others) }, nil, nil)
-- Bigger than the screen: top-left pinned so the title bar shows.
check("too big", { g.target(frame(5000, -50, 3000, 1600), middle, area, others) }, 5120, 34)

-- Title-bar mode: only a title bar pushed onto the screen above moves, and
-- only down; everything else may hang over.
local BAR_STRIP = 32
local function bar_target(f) return { g.titlebar_target(f, BAR_STRIP, middle, area, others) } end
check("titlebar: over top edge", bar_target(frame(5848, -22)), 5848, 34)
check("titlebar: over corner moves down only", bar_target(frame(7000, -100)), 7000, 34)
check("titlebar: over right edge left alone", bar_target(frame(6898, 268)), nil, nil)
check("titlebar: over left edge left alone", bar_target(frame(5000, 300)), nil, nil)
check("titlebar: under own bar left alone", bar_target(frame(5848, 10)), nil, nil)
check("titlebar: under bar and over right edge", bar_target(frame(6898, 8)), nil, nil)
check("titlebar: no screen above, side only", { g.titlebar_target(frame(6898, -8), BAR_STRIP, middle, area, { right }) }, nil, nil)
check("titlebar: inside left alone", bar_target(frame(5848, 300)), nil, nil)
check("titlebar: mostly elsewhere left alone", bar_target(frame(7398, -50)), nil, nil)
-- Taller than its screen: the title bar still comes down below the bar.
check("titlebar: tall window", bar_target(frame(5848, -100, 1104, 1700)), 5848, 34)

-- Fitting onto the screen under the pointer: the pointer stays inside.
local right_area = g.usable(right, { top = 26 })
local function fit_keeps(name, f, px, py)
  local x, y = g.fit(f, right_area)
  local moved = { x = x or f.x, y = y or f.y, width = f.width, height = f.height }
  check(name .. " keeps the pointer", { g.contains_point(moved, px, py) and g.contains_point(right_area, moved.x, moved.y) }, true, nil)
end
check("fit: mostly on the middle screen, touched from the right", { g.fit(frame(6000, 300, 1800, 794), right_area) }, 7680, 300)
fit_keeps("fit: wide window touched near its right end", frame(6000, 300, 1800, 794), 7790, 700)
fit_keeps("fit: over three screens, touched on the right", frame(4000, -200, 4500, 900), 8400, 600)
check("fit: already inside", { g.fit(frame(7800, 300), right_area) }, nil, nil)
check("fit: too big pins top-left", { g.fit(frame(7000, -50, 3000, 1600), right_area) }, 7680, 26)

-- Scaled and rotated screens use logical sizes.
local scaled = g.screen({ x = 0, y = 0, width = 3840, height = 2160, scale = 1.5 })
check("scaled size", { scaled.width, scaled.height }, 2560, 1440)
local rotated = g.screen({ x = 0, y = 0, width = 2560, height = 1440, scale = 1, transform = 1 })
check("rotated size", { rotated.width, rotated.height }, 1440, 2560)

print(("%d of %d checks passed"):format(count - failures, count))
os.exit(failures == 0 and 0 or 1)
