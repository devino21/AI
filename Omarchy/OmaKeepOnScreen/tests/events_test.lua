-- Invoked by install_test.sh against its temporary installation.
local dir = os.getenv("HOME") .. "/.config/hypr/OmaKeepOnScreen/"
local mode = assert(arg[1])
local primary = { name = "primary", x = 0, y = 0, width = 212, height = 142, reserved = { top = 14 } }
local right = { name = "right", x = 212, y = 0, width = 212, height = 142 }
local above = { name = "above", x = 0, y = -142, width = 212, height = 142 }
-- The corner drop in docs/modes.svg, with the frame starting at (104, -32).
local window = {
  address = "0x1", floating = true, monitor = primary, workspace = { id = 1 },
  at = { x = 106, y = -10 }, size = { x = 156, y = 76 }, tags = { "omarchy-titlebar*" },
}
local pointer, screen = { x = 159, y = 47 }, primary
local focused = window
local events, buttons, moves, pending = {}, {}, {}, nil
hl = {
  on = function(event, fn) events[event] = fn end,
  bind = function(button, fn, opts)
    assert(opts.release and opts.transparent and opts.non_consuming and opts.ignore_mods)
    buttons[button] = fn
  end,
  timer = function(fn, opts)
    assert(opts.timeout == 60 and opts.type == "oneshot")
    pending = fn
  end,
  get_window = function(address) assert(address == "address:0x1"); return window end,
  get_active_window = function() return focused end,
  get_cursor_pos = function() return pointer end,
  get_monitor_at_cursor = function() return screen end,
  get_monitors = function() return { primary, above, right } end,
  get_config = function(key)
    return ({ ["general.border_size"] = 2, ["plugin.hyprbars.bar_height"] = 20 })[key]
  end,
  dsp = { window = { move = function(args) return args end } },
  dispatch = function(args) moves[#moves + 1] = args end,
}
dofile(dir .. "load.lua")
if mode == "off" then
  assert(not OmaKeepOnScreen and not next(events) and not next(buttons))
  return
end
assert(OmaKeepOnScreen.mode == mode)
assert(OmaKeepOnScreen.version == "v0.4")
local function run(event)
  moves, pending = {}, nil
  event(window)
  if pending then pending() end
  return moves
end
local function position(move, x, y)
  assert(move and move.x == x and move.y == y and move.relative == false, "unexpected " .. mode .. " placement")
end
local active = events["window.active"]
if mode == "leave" then
  assert(not events["window.open"] and not next(buttons))
  position(run(active)[1], 54, 36)
  assert(#run(active) == 0) -- Same window dropped.
  active(nil)
  position(run(active)[1], 54, 36) -- Selected again.
else
  local x = mode == "snap" and 54 or 106
  position(run(events["window.open"])[1], x, 36)
  position(run(buttons["mouse:272"])[1], x, 36)
  position(run(buttons["mouse:273"])[1], x, 36)
  for _, field in ipairs({ "pinned", "fullscreen", "floating", "workspace" }) do
    local old = window[field]
    window[field] = ({ pinned = true, fullscreen = 1, floating = false, workspace = { id = -1 } })[field]
    assert(#run(active) == 0, field)
    window[field] = old
  end
  moves = {}
  active(window)
  window.at.x = window.at.x + 1
  pending()
  assert(#moves == 0, "moving window must stay put")
  window.at.x = window.at.x - 1
  active(window)
  window.size.x = window.size.x + 1
  pending()
  assert(#moves == 0, "resize in progress must stay put")
  window.size.x = window.size.x - 1
  pointer, screen = { x = 150, y = -10 }, above
  run(active)
  if mode == "snap" then
    assert(moves[1].monitor == "above")
    position(moves[2], 54, -78)
  else
    position(moves[1], 106, 36)
  end
end

-- Change focus before the timer fires, with the pointer on the other monitor.
pointer, screen, moves, pending = { x = 150, y = -10 }, above, {}, nil
active(nil)
active(window)
focused = { address = "0x2" }
assert(pending)()
assert(#moves == 0, "a delayed selection must not reclaim focus")
if mode ~= "leave" then
  position(run(events["window.open"])[1], mode == "snap" and 54 or 106, 36)
end
