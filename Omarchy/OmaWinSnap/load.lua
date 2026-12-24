-- Loaded after the Omarchy defaults, so title bars have already been set up.
local dir = os.getenv("HOME") .. "/.config/hypr/OmaWinSnap/"
local function exists(path)
  local file = io.open(dir .. path, "r")
  if not file then return false end
  file:close()
  return true
end

OmaWinSnap = nil
if exists("disabled") then return end
local hash = (os.getenv("HYPRLAND_INSTANCE_SIGNATURE") or ""):match("^(%x+)_")
if not hash or #hash ~= 40 then return end
local plugin = "build-out/" .. hash .. ".so"
if exists(plugin) then
  hl.plugin.load(dir .. plugin)
elseif exists("control") then
  -- Never compile synchronously on the compositor thread. A new Hyprland
  -- build gets a fresh binary on login, or snapping stays off on failure.
  -- Through bash, as a copy from a network share isn't executable.
  hl.on("hyprland.start", function()
    hl.exec_cmd([[bash "$HOME/.config/hypr/OmaWinSnap/control" auto]])
  end)
end

-- The arrow keys. For other modifiers, or false for none, set this before the
-- require line:
--   omawinsnap_keys = "SUPER + CTRL + ALT"
local mods = omawinsnap_keys
if mods == nil then mods = "SUPER" end
if not mods then return end

local function focus(direction)
  return hl.dsp.focus({ direction = direction:sub(1, 1) })
end

-- The plugin takes the key for a floating window. A tiled one, or any window
-- while the plugin is missing, gets Omarchy's usual move of the focus.
OmaWinSnap = {
  move = function(direction)
    return function()
      local native = hl.plugin.omawinsnap
      if not (native and native.move(direction)) then hl.dispatch(focus(direction)) end
    end
  end,
}

for _, direction in ipairs({ "left", "right", "up", "down" }) do
  local key = " + " .. direction:upper()
  local action = OmaWinSnap.move(direction)
  -- Lets Omarchy's keybindings menu run it too.
  if o and o.bind_expressions then
    o.bind_expressions[action] = ('OmaWinSnap.move("%s")'):format(direction)
  end
  hl.unbind(mods .. key)
  hl.bind(mods .. key, action, { description = "Snap window " .. direction })
  -- Snapping took the place of these. Keep them within reach.
  if mods == "SUPER" then
    hl.bind("SUPER + CTRL + ALT" .. key, focus(direction), { description = "Focus on window " .. direction })
  end
end
