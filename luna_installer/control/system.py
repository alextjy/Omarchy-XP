"""Explicit Omarchy routes. Probe choices on each call so updates take effect immediately."""
from dataclasses import dataclass
import json
import re
import shutil
import subprocess
import time

from .common import ControlError, decode, require, run


@dataclass(frozen=True)
class Setting:
    command: str
    choices: tuple = ()
    query: str = ""


# Commands are constant. Values must match an advertised choice, including
# locally discovered names, before they can become a single argv element.
SYSTEM = {
    "theme": Setting("theme set", query="theme list --folders"),
    "language": Setting("language"),
    "font": Setting("font set", query="font current"),
    "icons": Setting("icons set", query="icons current"),
    "textSize": Setting("display text size", ("reset", *range(9, 21))),
    "corners": Setting("hyprland corners", ("theme", "sharp", "rounded")),
    "transparency": Setting("hyprland window transparency", ("opaque", "transparent", "glassy")),
    "workspace": Setting("hyprland workspace layout default", ("dwindle", "floating", "scrolling")),
    "animations": Setting("toggle animations", ("on", "off"), "hyprland animations off"),
    "gaps": Setting("hyprland toggle window-no-gaps", ("on", "off"), "hyprland toggle enabled window-no-gaps"),
    "nightlight": Setting("toggle nightlight", ("on", "off"), "toggle nightlight --status"),
    "dnd": Setting("shell notifications setDnd", ("on", "off"), "shell notifications isDnd"),
    "idle": Setting("toggle idle", ("allow-idle", "stay-awake"), "toggle idle status"),
    "screensaver": Setting("toggle screensaver", ("on", "off"), "toggle enabled screensaver-off"),
    "suspend": Setting("toggle suspend", ("on", "off"), "toggle enabled suspend-off"),
    "charge": Setting("battery limit", ("on", "off", "once"), "battery limit status"),
    "profile": Setting("powerprofiles set autodetect", ("power-saver", "balanced", "performance"),
                       "powerprofiles list --active-state"),
    # The Luna taskbar (and thus this IPC endpoint) needs a horizontal bar.
    "barPosition": Setting("bar position", ("top", "bottom")),
    "barBackground": Setting("bar background", ("opaque", "glassy", "none")),
    "clock": Setting("bar set omarchy.clock format",
                     ("HH:mm", "h:mm AP", "AP h:mm", "dddd HH:mm", "dddd h:mm AP", "dddd AP h:mm", "yyyy-MM-dd HH:mm"),
                     "bar get omarchy.clock format"),
    "dockPosition": Setting("dock position", ("top", "bottom", "left", "right")),
    "dockVisibility": Setting("dock visibility", ("always", "first-app", "hidden", "off")),
    "dockBackground": Setting("dock background", ("auto", "glassy", "none")),
    "terminal": Setting("default terminal", ("foot", "ghostty", "kitty", "alacritty")),
    "editor": Setting("default editor", ("plain", "code", "cursor", "zeditor", "subl", "helix", "vim", "emacs", "nvim")),
    "browser": Setting("default browser", ("chrome", "chromium", "firefox", "brave", "brave-origin",
                                           "edge", "zen", "ladybird")),
}
BINARIES = {"chrome": "google-chrome-stable", "edge": "microsoft-edge-stable", "zen": "zen-browser"}


def omarchy(context, *args, predicate=False):
    if predicate:
        result = subprocess.run(["omarchy", *args], env=context.env, stdin=subprocess.DEVNULL,
                                capture_output=True, timeout=5)
        require(result.returncode in (0, 1) and not result.stderr.strip() and not result.stdout.strip(), "version")
        return result.returncode == 0
    if args[:2] == ("theme", "set"):
        from ..computer_use import theme_environment
        with theme_environment(context.env) as options:
            return run(["omarchy", *args], env=dict(context.env, **options), seconds=120)
    return run(["omarchy", *args], env=context.env, seconds=20)


def read_system(context, key):
    desktop = context.desktop
    setting = SYSTEM[key]
    if not context.env and key in ("dnd", "idle", "nightlight"):
        # The commands can report "off" when their session service is absent.
        raise ControlError("session", key=key)
    choices = setting.choices
    query = (setting.query or setting.command).split()
    if key == "suspend" and omarchy(context, "sleep", "disabled", predicate=True):
        raise ControlError("version", key=key)
    if key in ("animations", "gaps", "screensaver", "suspend"):
        disabled = omarchy(context, *query, predicate=True)
        current = "off" if disabled else "on"
    else:
        current = omarchy(context, *query)
    if key in ("theme", "icons", "font"):
        if key == "theme":
            names, current = current, desktop.current_theme()
        else:
            names = omarchy(context, key, "list")
        choices = [name for name in names.splitlines() if re.fullmatch(r"\w[\w +.-]{0,127}", name)]
    elif key == "language":
        languages = omarchy(context, "language", "list")
        choices = [code for _, code, _ in (line.split("\t") for line in languages.splitlines())
                   if re.fullmatch(r"[a-z]{2,3}(?:-[A-Za-z0-9]+)*", code)]
    elif key in ("terminal", "editor", "browser"):
        path = context.env.get("PATH") if context.env else None
        choices = [name for name in choices if shutil.which(BINARIES.get(name, name), path=path)]
        if "chrome" in choices and not omarchy(context, "install", "browser", "extensions", "--check", "chrome", predicate=True):
            choices.remove("chrome")
    elif key == "textSize":
        match = re.match(r"text size: (\d+)( \(default\))? px", current)
        if not match:
            raise ControlError("version", key=key)
        current = "reset" if match[2] else int(match[1])
    elif key in ("nightlight", "idle"):
        state = json.loads(current)
        if not isinstance(state, dict) or not isinstance(state.get("enabled"), bool):
            raise ControlError("version", key=key)
        if key == "idle":
            current = "stay-awake" if state["enabled"] else "allow-idle"
        else:
            current = "on" if state["enabled"] else "off"
    elif key == "profile":
        profiles = dict(line.split("\t") for line in current.splitlines())
        choices = [name for name in choices if name in profiles]
        current = next((name for name in choices if profiles[name] == "1"), "")
    if not current or len(str(current)) > 160 or not choices:
        raise ControlError("version", key=key)
    if current not in choices and key not in ("clock", "font", "icons", "terminal", "editor", "browser"):
        raise ControlError("version", key=key)
    return {"current": current, "choices": choices}


def system(context, action, args):
    if action == "about":
        modules = decode(run(["fastfetch", "--config", "none", "--format", "json"], env=context.env))
        require(isinstance(modules, list), "version")
        return {"modules": modules}
    key = args.get("key")
    if action == "list":
        output = {}
        for name in SYSTEM:
            try:
                output[name] = read_system(context, name)
            except ControlError as error:
                output[name] = {"available": False, "reason": error.code}
            except (OSError, ValueError, subprocess.SubprocessError):
                output[name] = {"available": False}
        return {"settings": output}
    require(key in SYSTEM, "unknown")
    setting = read_system(context, key)
    if action == "get":
        return setting
    value = args["value"]
    require(type(value) in (int, str) and value in setting["choices"])
    previous = setting["current"]
    require(args.get("expected", previous) == previous, "conflict")
    if value != previous and not args.get("preview"):
        if key == "gaps":
            parameter = "off" if value == "on" else "on"
        else:
            parameter = str(value)
        options = [] if key in ("nightlight", "screensaver", "suspend") else [parameter]
        context.session(True, any_theme=True)
        omarchy(context, *SYSTEM[key].command.split(), *options)
        current = read_system(context, key)["current"]
        require(current == value, "save")
        if key == "theme" and context.desktop.cua_hooks["theme-set"].is_file():
            # The regular hook skips calls made under the installer lock.
            # We hold it for this transaction, so run its checks here.
            from .. import cua, cua_qt
            cua.set_input(context.desktop, None, "theme-set")
            cua_qt.configure(context.desktop, event="theme-set")
    return {"key": key, "previous": previous, "current": value, "preview": args.get("preview", False)}


def wallpaper(context, action, args):
    desktop = context.desktop
    choices = sorted(p.name for p in (desktop.source / "backgrounds").glob("*.webp") if p.is_file())
    if action == "list":
        return {"choices": choices, "current": desktop.wallpaper.resolve().name if desktop.wallpaper.exists() else None}
    context.session(True)
    if action == "set":
        name = args["name"]
        require(name in choices)
        path = desktop.wallpaper.parent / "theme/backgrounds" / name
        if not path.is_file():
            path = desktop.source / "backgrounds" / name
        require(path.is_file() and not path.is_symlink(), "unavailable")
        omarchy(context, "theme", "bg", "set", path)
        for _ in range(30):
            if desktop.wallpaper.resolve() == path.resolve():
                break
            time.sleep(0.1)
        require(desktop.wallpaper.resolve() == path.resolve(), "save")
    else:
        omarchy(context, "theme", "bg", "next")
    return wallpaper(context, "list", {})
