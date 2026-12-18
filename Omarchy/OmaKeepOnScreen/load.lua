-- OmaKeepOnScreen: keep floating windows on one screen.
--
-- A floating window belongs to a single monitor. The part of it that hangs
-- over onto a neighbouring screen can't be clicked there, so a title bar left
-- on the screen above can't be grabbed. Whenever a window ends up like that,
-- slide it back onto its own monitor, clear of the bar. The mode, set with
-- `control mode`, says how far and when:
--   snap      (default) the whole window, as soon as it lands there: when a
--             drag or resize ends, when it opens, or when it is selected;
--   titlebar  just enough to bring a title bar down off the screen above, at
--             the same moments; the rest may hang over;
--   leave     the whole window, but only when you select it again, so a
--             window stays where you drop it until you come back to it.
-- Each check runs a moment after its event, once Hyprland has finished with
-- the window, and never while the window is still being dragged.
--
-- Which screen: when you select or drop a window with the pointer on a part of
-- it over another screen, it goes wholly onto that screen and stays under the
-- pointer, rather than sliding away to the screen it belonged to (which would
-- leave the next click landing on whatever was behind it). Otherwise it goes
-- onto its own screen. Title-bar mode always uses the window's own screen.
--
-- Load it last in ~/.config/hypr/hyprland.lua:
--   require("hypr.OmaKeepOnScreen.load")
-- and switch it with ~/.config/hypr/OmaKeepOnScreen/control.

local VERSION = "v0.4"
local SETTLE_MS = 60 -- Let Hyprland finish a drag or placement first.
local DEFAULT_TITLEBAR = 30
local MODES = { snap = true, titlebar = true, leave = true }
local DEFAULT_MODE = "snap"

local dir = os.getenv("HOME") .. "/.config/hypr/OmaKeepOnScreen/"

local function exists(path)
  local file = io.open(dir .. path, "r")
  if not file then return false end
  file:close()
  return true
end

local function read_mode()
  local file = io.open(dir .. "mode", "r")
  if not file then return DEFAULT_MODE end
  local mode = (file:read("*l") or ""):match("^%s*(%a+)%s*$")
  file:close()
  return MODES[mode] and mode or DEFAULT_MODE
end

OmaKeepOnScreen = nil
if exists("disabled") then return end

local geometry = dofile(dir .. "geometry.lua")
local mode = read_mode()

local function has_tag(window, name)
  for _, tag in ipairs(window.tags or {}) do
    if tag == name or tag == name .. "*" then return true end
  end
  return false
end

local function monitor_named(name)
  for _, monitor in ipairs(hl.get_monitors()) do
    if monitor.name == name then return monitor end
  end
end

-- Where the pointer is right now, and on which screen.
local function pointer_now()
  local position, monitor = hl.get_cursor_pos(), hl.get_monitor_at_cursor()
  if not position or not monitor then return nil end
  return { x = position.x, y = position.y, monitor = monitor.name }
end

-- Move a window onto another monitor (and so onto the workspace showing
-- there), then to an exact spot, and keep it the active window.
local function move_to_monitor(window, monitor, x, y)
  local target = "address:" .. window.address
  hl.dispatch(hl.dsp.window.move({ monitor = monitor.name, window = target }))
  hl.dispatch(hl.dsp.window.move({ x = x, y = y, relative = false, window = target }))
  local active = hl.get_active_window()
  if not active or active.address ~= window.address then
    hl.dispatch(hl.dsp.focus({ window = target }))
  end
end

-- `pointer` is where the pointer was when the window was selected or dropped
-- (nil for a window that just opened). On a selection it counts only when it
-- was on the window itself. On a drop it counts whenever the window reaches
-- that screen: Hyprland can stop a window short of the pointer at an edge.
local function keep_on_screen(window, pointer, dropped)
  if not window or not window.floating or window.pinned then return end
  if (window.fullscreen or 0) ~= 0 then return end -- Fullscreen or maximized.
  local workspace = window.workspace
  if not workspace or (workspace.id or 0) < 0 then return end -- Special workspace.
  local monitor = window.monitor
  if not monitor or not monitor.width or not window.at or not window.size then return end

  local border = hl.get_config("general.border_size") or 0
  local titlebar = 0
  if has_tag(window, "omarchy-titlebar") then
    titlebar = hl.get_config("plugin.hyprbars.bar_height") or DEFAULT_TITLEBAR
  end

  local frame = {
    x = window.at.x - border,
    y = window.at.y - titlebar - border,
    width = window.size.x + border * 2,
    height = window.size.y + titlebar + border * 2,
  }

  -- Touched from another screen: take it there, under the pointer.
  local touched = mode ~= "titlebar" and pointer and pointer.monitor ~= monitor.name
    and monitor_named(pointer.monitor)
  if touched and touched.width and (geometry.contains_point(frame, pointer.x, pointer.y)
      or (dropped and geometry.overlaps(frame, geometry.screen(touched)))) then
    local area = geometry.usable(geometry.screen(touched), touched.reserved)
    local x, y = geometry.fit(frame, area)
    x, y = x or frame.x, y or frame.y
    move_to_monitor(window, touched, math.floor(x + border), math.floor(y + titlebar + border))
    return
  end

  local own = geometry.screen(monitor)
  local area = geometry.usable(own, monitor.reserved)
  local others = {}
  for _, other in ipairs(hl.get_monitors()) do
    if other.name ~= monitor.name then
      others[#others + 1] = geometry.screen(other)
    end
  end

  local x, y
  if mode == "titlebar" then
    x, y = geometry.titlebar_target(frame, titlebar + border, own, area, others)
  else
    x, y = geometry.target(frame, own, area, others)
  end
  if not x then return end

  hl.dispatch(hl.dsp.window.move({
    x = math.floor(x + border),
    y = math.floor(y + titlebar + border),
    relative = false,
    window = window,
  }))
end

-- Check a window shortly, once Hyprland is done with it. Moving it while
-- Hyprland is still ending a drag gets overridden, and moving it while the
-- user is dragging would fight the drag. A window that moved in the meantime
-- is still being dragged: leave it, and check again when the drag ends.
local function check_later(window, event)
  if not window or not window.address or not window.at or not window.size then return end
  local address, x, y = window.address, window.at.x, window.at.y
  local width, height = window.size.x, window.size.y
  local pointer
  if event ~= "open" then pointer = pointer_now() end
  hl.timer(function()
    -- A stale drag or selection must never steal focus from a newer one.
    -- Background windows can still be placed on open, on their own monitor.
    if event ~= "open" then
      local active = hl.get_active_window()
      if not active or active.address ~= address then return end
    end
    local now = hl.get_window("address:" .. address)
    if not now or not now.at or now.at.x ~= x or now.at.y ~= y then return end
    if not now.size or now.size.x ~= width or now.size.y ~= height then return end
    keep_on_screen(now, pointer, event == "drop")
  end, { timeout = SETTLE_MS, type = "oneshot" })
end

-- Fires when a window is selected, and again for the same window when a
-- title-bar drag ends. "leave" acts on the first only: a window that was
-- already the active one has just been dropped, not selected.
local last_active = nil
hl.on("window.active", function(window)
  local address = window and window.address
  local reselected = address ~= nil and address == last_active
  last_active = address
  if mode == "leave" and reselected then return end
  -- The window that was already active has just been dropped.
  check_later(window, reselected and "drop" or "select")
end)

if mode ~= "leave" then
  hl.on("window.open", function(window) check_later(window, "open") end)

  -- The end of a Super + left-drag move or Super + right-drag resize. These
  -- binds only watch: they are transparent and non-consuming, so every click
  -- still reaches apps and Hyprland's own drag binds, whatever modifiers are held.
  for _, button in ipairs({ "mouse:272", "mouse:273" }) do
    hl.bind(button, function() check_later(hl.get_active_window(), "drop") end, {
      release = true,
      transparent = true,
      ignore_mods = true,
      non_consuming = true,
    })
  end
end

OmaKeepOnScreen = { version = VERSION, mode = mode }
