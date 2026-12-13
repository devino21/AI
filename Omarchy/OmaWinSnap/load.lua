-- Loaded after the Omarchy defaults, so title bars have already been set up.
local dir = os.getenv("HOME") .. "/.config/hypr/OmaWinSnap/"
local function exists(path)
  local file = io.open(dir .. path, "r")
  if not file then return false end
  file:close()
  return true
end

if exists("disabled") then return end
local hash = (os.getenv("HYPRLAND_INSTANCE_SIGNATURE") or ""):match("^(%x+)_")
if not hash or #hash ~= 40 then return end
local plugin = "build-out/" .. hash .. ".so"
if exists(plugin) then
  hl.plugin.load(dir .. plugin)
elseif exists("control") then
  -- Never compile synchronously on the compositor thread. A new Hyprland
  -- build gets a fresh binary on login, or snapping stays off on failure.
  hl.on("hyprland.start", function()
    hl.exec_cmd([["$HOME/.config/hypr/OmaWinSnap/control" auto]])
  end)
end
