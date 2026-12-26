-- Luna's frame sits just inside the work area, above the taskbar.
hl.config({
  -- Crossing the maximized window on the way back from the taskbar
  -- must not activate it and cover the window we just raised.
  input = { follow_mouse = 0, float_switch_override_focus = 0 },
  general = {
    gaps_out = 4,
    gaps_in = 2,
    border_size = 3,
  },
  decoration = {
    rounding = 5,
    shadow = { enabled = false },
  },
})

-- The native frame projects the fully laid-out window in one pass. Avoid
-- stacking compositor resize or opacity transitions on top of that motion.
-- Leave animations.enabled as the user's master switch.
for _, leaf in ipairs({
  "windows", "windowsIn", "windowsOut", "windowsMove", "border", "borderangle",
  "fade", "fadeIn", "fadeOut", "fadeSwitch", "fadeDim", "workspaces", "specialWorkspace",
  "layers", "layersIn", "layersOut", "fadeLayersIn", "fadeLayersOut",
}) do
  hl.animation({ leaf = leaf, enabled = false })
end

-- Keep touchpad overrides in this configuration's lifetime. Capture each
-- value on first edit, after Omarchy and the user's input.lua have run.
do
  local keys = {
    "tap_to_click", "clickfinger_behavior", "disable_while_typing", "natural_scroll",
    "scroll_factor", "drag_3fg", "tap_and_drag", "drag_lock",
  }
  local owned = {}
  local function read(key)
    return hl.get_config("input.touchpad." .. key)
  end
  local function apply(options)
    local patch, before = {}, {}
    for _, key in ipairs(keys) do
      local value, current, previous = options[key], read(key), owned[key]
      if value == nil then
        if previous and current == previous.applied then
          patch[key] = previous.original
        else
          owned[key] = nil
        end
      elseif current ~= nil and (not previous or previous.request ~= value) then
        patch[key] = value
      end
      before[key] = current
    end
    if next(patch) then
      -- An interrupted batch can already have applied some keys. Record
      -- those writes, keeping the rest eligible for the same request again.
      local ok, err = pcall(hl.config, { input = { touchpad = patch } })
      for key in pairs(patch) do
        local applied, previous = read(key), owned[key]
        if ok or applied ~= before[key] then
          -- Preserve later runtime changes, including Omarchy's game overrides.
          local original = before[key]
          if previous and original == previous.applied then original = previous.original end
          owned[key] = options[key] ~= nil and { original = original, request = options[key], applied = applied } or nil
        end
      end
      if not ok then error(err) end
    end
    -- input.sensitivity would affect every mouse connected to this seat.
    if hl.plugin.luna and hl.plugin.luna.touchpad then
      return hl.plugin.luna.touchpad(options.sensitivity, options.drag_3fg)
    end
    return -1, 0, nil, false
  end

  function _G.luna_touchpad(options)
    local devices, fingers, speed, failed = apply(options)
    local fields = {}
    local function add(key, value)
      if type(value) == "boolean" or type(value) == "number" then
        fields[#fields + 1] = string.format('"%s":%s', key, tostring(value))
      end
    end
    add("devices", devices)
    add("fingers", fingers)
    add("sensitivity", devices > 0 and speed or hl.get_config("input.sensitivity"))
    add("speedFailed", failed)
    for _, key in ipairs(keys) do add(key, read(key)) end
    hl.dispatch(hl.dsp.event("luna-touchpad,{" .. table.concat(fields, ",") .. "}"))
  end
  hl.on("config.unload", function()
    apply({})
    _G.luna_touchpad = nil
  end)
end

-- Keep the Xcursor theme inside the plugin. New clients and the compositor
-- at login can find it by name. Restore the launch environment on reload.
local plugin = os.getenv("HOME") .. "/.config/omarchy/plugins/alextjy.luna"
-- Keep Qt's existing search order. This directory contains only the generic
-- scroll plugin, so platform themes and input methods keep their providers.
local qt = plugin .. "/capture/qt"
local scroll = io.open(qt .. "/generic/liblunascroll.so", "rb")
if scroll then
  scroll:close()
  local function append(name, separator, value)
    local previous = os.getenv(name) or ""
    if (separator .. previous .. separator):find(separator .. value .. separator, 1, true) then return end
    local applied = previous == "" and value or previous .. separator .. value
    hl.env(name, applied)
    hl.on("config.unload", function()
      if os.getenv(name) == applied then hl.env(name, previous) end
    end)
  end
  append("QT_PLUGIN_PATH", ":", qt)
  append("QT_QPA_GENERIC_PLUGINS", ",", "luna-scroll")
end

local cuaState = os.getenv("HOME") .. "/.local/state/omarchy/luna-install/"
-- Automatic input is authorized per compositor after the loader checks the
-- running session. An old login's preference alone cannot activate a new one.
if hl.get_config("plugin.cua.enabled") ~= nil then
  local preference = io.open(cuaState .. "cua-input.json", "r")
  if preference then
    local saved = preference:read("*l")
    preference:close()
    local session = os.getenv("HYPRLAND_INSTANCE_SIGNATURE")
    if saved == "true" or (session and saved == '"auto:' .. session .. '"') then
      hl.config({ plugin = { cua = { enabled = true } } })
      -- Reconcile the executable list once after a burst of window changes.
      -- Run all process inspection outside the compositor.
      local pending = false
      local function refreshQt(window)
        if pending or (window and window.class == "org.omarchy.XP.KeyCheck") then return end
        local enabled = io.open(cuaState .. "cua-qt.json", "r")
        if not enabled then return end
        enabled:close()
        pending = true
        hl.timer(function()
          pending = false
          hl.exec_cmd(o.shell_quote(os.getenv("HOME") .. "/.local/bin/omarchy-xp") .. " cua --restore-input qt-windows")
        end, { type = "oneshot", timeout = 250 })
      end
      hl.on("window.open", refreshQt)
      hl.on("window.destroy", refreshQt)
      hl.on("config.reloaded", function() refreshQt() end)
    end
  end
end
hl.on("hyprland.start", function()
  hl.exec_cmd("python3 -B " .. o.shell_quote(plugin .. "/sound.py") .. " startup")
end)
-- Restrict font aliases to processes launched with Luna's environment.
-- Respect an existing custom fontconfig and restore the previous default.
local default_fonts = "/etc/fonts/fonts.conf"
local fonts = os.getenv("FONTCONFIG_FILE") or default_fonts
if fonts == default_fonts then
  hl.env("FONTCONFIG_FILE", plugin .. "/k1/fonts/fonts.conf")
  hl.on("config.unload", function() hl.env("FONTCONFIG_FILE", fonts) end)
end

-- Release the previous framebuffer immediately instead of holding it for
-- the startup cover. Respect a custom hold layer and older compositors.
if hl.get_config("misc.startup_hold_layer") == "overlay:omarchy-background" then
  hl.config({ misc = { startup_hold_layer = "" } })
end
local path = os.getenv("PATH")
if path then
  hl.env("PATH", plugin .. "/session:" .. path)
  hl.on("config.unload", function() hl.env("PATH", path) end)
end

-- Send taps straight to the bar. Hyprland cancels the release on a chord.
if _G.omarchy_default_bindings ~= false then
  -- Route the chord immediately, even if the shell is still mapping the
  -- overview. The release belongs to the key pressed in the global map.
  local overview = "luna-expose"
  local function finish(action)
    if hl.get_current_submap() == overview then
      hl.dispatch(hl.dsp.submap("reset"))
      hl.dispatch(hl.dsp.event("luna-expose," .. action))
    end
  end
  -- Rebind before defining the submap. Unbinding the chord also removes
  -- matching entries inside existing submaps.
  o.rebind("SUPER + TAB", "Luna window overview", function()
    hl.dispatch(hl.dsp.submap(overview))
    hl.dispatch(hl.dsp.event("luna-expose,next"))
  end)
  hl.define_submap(overview, function()
    for key, action in pairs({
      TAB = "next", ["SHIFT + TAB"] = "previous", LEFT = "left", RIGHT = "right",
      PAGE_UP = "pageUp", PAGE_DOWN = "pageDown", HOME = "home", END = "end",
    }) do
      hl.bind("SUPER + " .. key, hl.dsp.event("luna-expose," .. action), { dont_inhibit = true, repeating = true })
    end
    hl.bind("ESCAPE", function() finish("cancel") end, { ignore_mods = true, dont_inhibit = true })
    hl.bind("RETURN", function() finish("accept") end, { ignore_mods = true, dont_inhibit = true })
    -- Keep unrelated keystrokes out of the application under the overlay.
    hl.bind("catchall", function() end, { ignore_mods = true, dont_inhibit = true })
  end)
  hl.on("config.unload", function() finish("cancel") end)
  for _, key in ipairs({ "Super_L", "Super_R" }) do
    hl.unbind("SUPER + " .. key)
    o.rebind(key, "Luna Start menu", hl.dsp.event("luna-start"), { release = true })
    hl.bind(key, function() finish("release") end, {
      release = true, transparent = true, ignore_mods = true, non_consuming = true,
      dont_inhibit = true, submap_universal = true, locked = true,
    })
  end
  -- Omarchy also maps the dedicated menu key (Super+Shift+F23) to menu.root.
  o.rebind("SUPER + SHIFT + code:201", "Luna Start menu", hl.dsp.event("luna-start"))
end

o.window({ class = "^org.quickshell$", title = "^(Resource Manager|资源管理器|資源管理員)$" }, { float = true })
o.window({ class = "^org.quickshell$", title = "^(Omarchy XP .+|.+ Omarchy XP)$" }, { float = true })

-- These application IDs belong only to the opt-in computer-use launchers.
-- Put new tasks on their own workspace without taking the user's focus.
o.window("^org[.]omarchy[.]XP[.]KeyCheck$", {
  workspace = "name:xp-key-check silent",
  float = true,
  no_initial_focus = true,
})
o.window("^(org[.]omarchy[.]XP[.]Ghostty|omarchy-xp-browser)$", {
  workspace = "name:xp-agent silent",
  float = true,
  no_initial_focus = true,
})

-- Both Omarchy shortcuts invoke Folio directly, even with a directory
-- association. This toggle is unloaded along with Luna's window frame.
local explorer = os.getenv("HOME") .. "/.local/state/omarchy/luna-files/luna-files"
local executable = io.open(explorer, "rb")
if executable then
  executable:close()
  o.window("^luna-files$", { float = true })
  o.window("^luna-updates$", { float = true })
  o.window("^luna-clamav$", { float = true })
  o.window("^luna-mihomo$", { float = true })
  o.window("^luna-tailscale$", { float = true })
  if _G.omarchy_default_bindings ~= false then
    local launch = o.launch(o.shell_quote(explorer))
    o.rebind("SUPER + SHIFT + F", "File manager", launch)
    o.rebind("SUPER + ALT + SHIFT + F", "File manager (cwd)", launch .. ' -- "$(omarchy-cmd-terminal-cwd)"')
  end
end
local cursor = io.open(plugin .. "/Omarchy-XP/cursors/left_ptr", "rb")
if cursor then
  cursor:close()
  local path = os.getenv("XCURSOR_PATH") or "~/.local/share/icons:~/.icons:/usr/share/icons:/usr/share/pixmaps"
  local theme = os.getenv("XCURSOR_THEME") or "default"
  hl.config({ cursor = { enable_hyprcursor = false, sync_gsettings_theme = false } })
  hl.env("XCURSOR_PATH", plugin .. ":" .. path)
  hl.env("XCURSOR_THEME", "Omarchy-XP")
  hl.on("config.unload", function()
    hl.env("XCURSOR_PATH", path)
    hl.env("XCURSOR_THEME", theme)
  end)
end

-- Let the desktop repaint its icons immediately after a menu closes.
hl.layer_rule({
  match = { namespace = "^luna-(desktop|menu|start|selection|window-menu|window-tip|expose|task-preview|input|shelf|clip)$" },
  no_anim = true,
  animation = "none",
})

-- A Hyprland update can leave the previous build on disk. Only request a
-- matching library and let its initialization check the complete ABI hash.
local state = os.getenv("HOME") .. "/.local/state/omarchy/"
local function frameName(directory)
  local current = io.open(directory .. "current", "r")
  if not current then return end
  local file = current:read("*l")
  current:close()
  if file and file:match("^luna%-[%d.]+%-%x+%.so$") then return file end
end

local function loadFrame(directory, file)
  if not file or file:match("^luna%-([%d.]+)%-%x+%.so$") ~= hl.version() then return false end
  local module = io.open(directory .. file, "r")
  if not module then return false end
  module:close()
  hl.plugin.load(directory .. file)
  for _, plugin in ipairs(hl.get_loaded_plugins()) do
    if plugin.name == "luna-frame" then return true end
  end
  return false
end

-- Cache each rebuild under its originating installation. A rollback must
-- never pick up a module compiled from another version of Luna.
local directory = state .. "luna-frame/"
local installed = frameName(directory)
local native = false
if installed then
  local cache = state .. "luna-install/frames/" .. installed .. "/"
  native = loadFrame(cache, frameName(cache)) or loadFrame(directory, installed)
end

if native then
  for _, effect in ipairs({ "motion_blur", "wobble" }) do
    if hl.get_config("decoration." .. effect .. ".enabled") ~= nil then
      hl.config({ decoration = { [effect] = { enabled = false } } })
    end
  end
  -- The Luna frame already has a four-pixel resize border. Keep the
  -- extra grab area close to it so nearby desktop clicks reach the icons.
  hl.config({ general = { extend_border_grab_area = 2 } })
  if _G.omarchy_default_bindings ~= false then
    o.bind("SUPER + ALT + V", "Luna selection toolbar", function()
      if hl.plugin.luna and hl.plugin.luna.selection then hl.plugin.luna.selection("show") end
    end)
    -- The stock Super+M action exits early while the dock is hidden.
    o.rebind("SUPER + M", "Minimize to taskbar", function()
      if hl.plugin.luna then hl.plugin.luna.minimize() end
    end)
  end
  hl.window_rule({
    match = { float = true },
    border_size = 0, rounding = 0, no_shadow = true,
  })
end

-- Omarchy configures its floating title bars after loading the toggles.
hl.on("config.reloaded", function()
  if hl.plugin and hl.plugin.hyprbars then
    if native then
      hl.config({ plugin = { hyprbars = { enabled = false } } })
      return
    end
    local k1 = dofile(plugin .. "/k1/tokens.lua")
    local function rgb(hex) return "rgb(" .. hex:sub(2) .. ")" end
    local has_app_icon = hl.get_config("plugin.hyprbars.bar_app_icon") ~= nil
    hl.config({
      plugin = {
        hyprbars = {
          bar_color = rgb(k1.frameBlue),
          bar_color_inactive = rgb(k1.frameInactive),
          col = { text = rgb(k1.paper) },
          bar_text_font = k1.captionFamily,
          bar_text_size = k1.title,
          bar_text_weight = "bold",
          bar_text_align = "left",
          bar_app_icon = has_app_icon or nil,
          bar_title_enabled = true,
        },
      },
    })
  end
end)
