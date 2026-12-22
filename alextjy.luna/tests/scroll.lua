-- Real Hyprland Lua bindings, with an isolated home supplied by tools/check.
package.path = os.getenv("OMARCHY_PATH") .. "/?.lua;" .. package.path
require("default.hypr.helpers")
omarchy_default_bindings = false

local original = assert(tonumber(os.getenv("LUNA_TEST_SCROLL")))
hl.config({ input = { touchpad = { scroll_factor = original, natural_scroll = true } } })
local mouse = hl.get_config("input.scroll_factor")
hl.env("QT_PLUGIN_PATH", "/existing")
hl.env("QT_QPA_GENERIC_PLUGINS", "existing")
local path = os.getenv("PATH")
local hold = hl.get_config("misc.startup_hold_layer") ~= nil
if hold then hl.config({ misc = { startup_hold_layer = "overlay:omarchy-background" } }) end
local unload = {}
local on = hl.on
hl.on = function(name, callback)
  if name == "config.unload" then table.insert(unload, callback) end
  return on(name, callback)
end
dofile(os.getenv("LUNA_TEST_TOGGLE"))
if hold then assert(hl.get_config("misc.startup_hold_layer") == "") end
assert(os.getenv("PATH") == os.getenv("HOME") .. "/.config/omarchy/plugins/alextjy.luna/session:" .. path)
local qt = os.getenv("HOME") .. "/.config/omarchy/plugins/alextjy.luna/capture/qt"
assert(os.getenv("QT_PLUGIN_PATH") == "/existing:" .. qt)
assert(os.getenv("QT_QPA_GENERIC_PLUGINS") == "existing,luna-scroll")
assert(math.abs(hl.get_config("input.touchpad.scroll_factor") - original) < 0.00001)
assert(hl.get_config("input.scroll_factor") == mouse)
assert(hl.get_config("input.touchpad.natural_scroll"))
for _, callback in ipairs(unload) do callback() end
assert(os.getenv("PATH") == path)
assert(os.getenv("QT_PLUGIN_PATH") == "/existing")
assert(os.getenv("QT_QPA_GENERIC_PLUGINS") == "existing")
