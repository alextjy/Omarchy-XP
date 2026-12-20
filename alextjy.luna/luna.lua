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

-- XP changes the window itself immediately. The native frame paints the
-- moving caption, and Luna's menus handle their own fades on the shell side.
-- Leave animations.enabled as the user's master switch.
for _, leaf in ipairs({
  "windows", "windowsIn", "windowsOut", "windowsMove", "border", "borderangle",
  "fade", "fadeIn", "fadeOut", "fadeSwitch", "fadeDim", "workspaces", "specialWorkspace",
  "layers", "layersIn", "layersOut", "fadeLayersIn", "fadeLayersOut",
}) do
  hl.animation({ leaf = leaf, enabled = false })
end

-- Keep the Xcursor theme inside the plugin. New clients and the compositor
-- at login can find it by name. Restore the launch environment on reload.
local plugin = os.getenv("HOME") .. "/.config/omarchy/plugins/alextjy.luna"
hl.on("hyprland.start", function()
  hl.exec_cmd("python3 -B " .. o.shell_quote(plugin .. "/sound.py") .. " startup")
end)
-- Restrict font aliases to processes launched with Luna's environment.
-- Respect an existing custom fontconfig and restore the previous default.
local default_fonts = "/etc/fonts/fonts.conf"
local fonts = os.getenv("FONTCONFIG_FILE") or default_fonts
if fonts == default_fonts then
  hl.env("FONTCONFIG_FILE", plugin .. "/fonts.conf")
  hl.on("config.unload", function() hl.env("FONTCONFIG_FILE", fonts) end)
end

-- Omarchy starts a second copy of the splash as Hyprland takes over.
local path = os.getenv("PATH")
if path then
  hl.env("PATH", plugin .. "/boot/bin:" .. path)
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
    for key, action in pairs({ TAB = "next", ["SHIFT + TAB"] = "previous", LEFT = "left", RIGHT = "right" }) do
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

o.window({ class = "^org.quickshell$", title = "^(Resource Viewer|资源查看器|資源檢視器)$" }, { float = true })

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
  match = { namespace = "^luna-(desktop|menu|start|selection|window-menu|window-tip|expose|task-preview|input)$" },
  no_anim = true,
  animation = "none",
})

-- A Hyprland update can leave the previous build on disk. Only request a
-- matching library and let its initialization check the complete ABI hash.
local directory = os.getenv("HOME") .. "/.local/state/omarchy/luna-frame/"
local current = io.open(directory .. "current", "r")
local native = false
if current then
  local file = current:read("*l")
  current:close()
  if file and file:match("^luna%-([%d.]+)%-%x+%.so$") == hl.version() then
    local module = io.open(directory .. file, "r")
    if module then
      module:close()
      hl.plugin.load(directory .. file)
      for _, plugin in ipairs(hl.get_loaded_plugins()) do
        if plugin.name == "luna-frame" then native = true end
      end
    end
  end
end

if native then
  -- The Luna frame already has a four-pixel resize border. Keep the
  -- extra grab area close to it so nearby desktop clicks reach the icons.
  hl.config({ general = { extend_border_grab_area = 2 } })
  if _G.omarchy_default_bindings ~= false then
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
    local has_app_icon = hl.get_config("plugin.hyprbars.bar_app_icon") ~= nil
    hl.config({
      plugin = {
        hyprbars = {
          bar_color = "rgb(0058ee)",
          bar_color_inactive = "rgb(7a96df)",
          col = { text = "rgb(ffffff)" },
          bar_text_font = "SF Pro Text, SF Pro, Inter, Adwaita Sans, Noto Sans, "
            .. "Noto Sans Arabic UI, Noto Sans Bengali UI, Noto Sans Devanagari UI, sans-serif",
          bar_text_size = 13,
          bar_text_weight = "semibold",
          bar_text_align = "left",
          bar_app_icon = has_app_icon or nil,
          bar_title_enabled = true,
        },
      },
    })
  end
end)
