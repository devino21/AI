-- Pure geometry for OmaKeepOnScreen: no Hyprland calls, so it can be tested
-- with plain `lua`. Rectangles are { x, y, width, height } in Hyprland's
-- layout coordinates (logical pixels, after scale).

local M = {}

-- A monitor's rectangle in layout coordinates.
function M.screen(monitor)
  local scale = monitor.scale or 1
  local width = math.floor(monitor.width / scale)
  local height = math.floor(monitor.height / scale)
  if (monitor.transform or 0) % 2 == 1 then
    width, height = height, width
  end
  return { x = monitor.x or 0, y = monitor.y or 0, width = width, height = height }
end

-- The part of a screen left for windows once bars have reserved theirs.
function M.usable(screen, reserved)
  reserved = reserved or {}
  local top, left = reserved.top or 0, reserved.left or 0
  local bottom, right = reserved.bottom or 0, reserved.right or 0
  return {
    x = screen.x + left,
    y = screen.y + top,
    width = screen.width - left - right,
    height = screen.height - top - bottom,
  }
end

function M.overlaps(a, b)
  return a.x < b.x + b.width and b.x < a.x + a.width
    and a.y < b.y + b.height and b.y < a.y + a.height
end

function M.contains_point(rect, x, y)
  return x >= rect.x and x < rect.x + rect.width
    and y >= rect.y and y < rect.y + rect.height
end

local function clamp(value, low, high)
  if high < low then
    return low -- Bigger than the space: keep its top-left (and title bar) in view.
  end
  return math.max(low, math.min(value, high))
end

-- Where a window's frame should go so it sits wholly on its own screen.
--   frame  the window's visible box: border, title bar and contents
--   own    its own screen's rectangle
--   area   the usable part of that screen
--   others the rectangles of every other screen
-- Returns the new top-left of the frame, or nil to leave the window be: it
-- does not reach another screen, or it mostly lies on a screen other than its
-- own (pulling that one back would send it flying across screens).
function M.target(frame, own, area, others)
  local cx, cy = frame.x + frame.width / 2, frame.y + frame.height / 2
  if not M.contains_point(own, cx, cy) then
    return nil
  end

  local crosses = false
  for _, other in ipairs(others) do
    if M.overlaps(frame, other) then
      crosses = true
      break
    end
  end
  if not crosses then
    return nil
  end

  return M.fit(frame, area)
end

-- The nearest top-left that puts a frame wholly inside an area (top-left
-- first when it is too big), or nil when it already fits. A point that was in
-- both the frame and the area stays inside the moved frame, so a window
-- pulled onto the screen under the pointer stays under the pointer.
function M.fit(frame, area)
  local x = clamp(frame.x, area.x, area.x + area.width - frame.width)
  local y = clamp(frame.y, area.y, area.y + area.height - frame.height)
  if x == frame.x and y == frame.y then
    return nil
  end
  return x, y
end

-- Where a window's frame should go so just its title bar is on its own screen,
-- leaving the rest free to hang over. `bar` is the height of the strip along
-- the top of the frame that holds the title bar.
--
-- Only a title bar pushed up onto another screen needs moving, and only down.
-- The window's middle is on its own screen (or it is left alone), so at least
-- half the title bar's width is always there to grab, whatever hangs off the
-- sides or the bottom.
function M.titlebar_target(frame, bar, own, area, others)
  local cx, cy = frame.x + frame.width / 2, frame.y + frame.height / 2
  if not M.contains_point(own, cx, cy) or frame.y >= own.y then
    return nil
  end
  -- Only the portion above the physical edge can be on a screen above.
  -- A side monitor next to the desktop bar must not trigger a vertical move.
  local strip = { x = frame.x, y = frame.y, width = frame.width, height = math.min(bar, own.y - frame.y) }
  for _, other in ipairs(others) do
    if M.overlaps(strip, other) then
      return frame.x, area.y
    end
  end
  return nil
end

return M
