"""Bridge the local MCP tools to the primary Luna taskbar and Omarchy CLI."""
import asyncio
from dataclasses import dataclass
import fcntl
import json
import os
from pathlib import Path
import re
import shutil
import signal

from . import tr


class SettingsError(Exception):
    """A localized failure that can be returned to the client."""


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


async def run(*args, write=False, predicate=False):
    # Keep the process handle even if cancellation arrives during startup.
    start = asyncio.create_task(asyncio.create_subprocess_exec(
        *args, stdin=asyncio.subprocess.DEVNULL, stderr=asyncio.subprocess.DEVNULL,
        stdout=asyncio.subprocess.DEVNULL if write else asyncio.subprocess.PIPE, start_new_session=True))
    deadline = asyncio.get_running_loop().time() + (30 if write else 4)
    try:
        async with asyncio.timeout_at(deadline):
            process = await asyncio.shield(start)
            output, _ = await process.communicate()
    except (TimeoutError, asyncio.CancelledError) as exc:
        process = await start
        # A dispatched write may update several files. Keep its lock until
        # it finishes or reaches the original deadline, even on cancellation.
        if write and isinstance(exc, asyncio.CancelledError):
            remaining = deadline - asyncio.get_running_loop().time()
            await asyncio.wait([asyncio.create_task(process.wait())], timeout=remaining)
        if process.returncode is None:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            await process.communicate()
        raise
    if predicate and process.returncode in (0, 1):
        return process.returncode == 0
    if process.returncode:
        raise SettingsError(tr("The Omarchy command failed. Read the setting again."))
    return output.decode().strip() if output else ""


async def taskbar(desktop, action, **arguments):
    if desktop.current_theme() != desktop.theme.name:
        raise SettingsError(tr("Switch to Omarchy XP to use MCP."))
    request = json.dumps({"action": action, **arguments})
    result = json.loads(await run("omarchy-shell", "alextjy.luna", "mcp", request))
    if not isinstance(result, dict):
        raise ValueError
    if "error" in result:
        errors = {
            "disabled": tr("Enable MCP in Omarchy XP Theme Settings."),
            "locked": tr("Unlock the XP desktop to use MCP."),
            "unavailable": tr("Could not read Luna preferences."),
            "save": tr("Could not save Luna preferences."),
            "readOnly": tr("Write access is disabled for these settings."),
            "conflict": tr("The setting has changed. Read it again before retrying."),
        }
        raise SettingsError(errors.get(result["error"], tr("Unknown setting or invalid value.")))
    return result


async def access(desktop):
    permissions = await taskbar(desktop, "access")
    if not all(isinstance(permissions.get(key), bool) for key in ("theme", "system")):
        raise ValueError
    # Stdio clients often strip the Wayland and Hyprland environment. Let
    # Omarchy commands address the same session that authorized the call.
    session = permissions.get("session", {})
    for key in ("WAYLAND_DISPLAY", "HYPRLAND_INSTANCE_SIGNATURE"):
        if isinstance(session, dict) and isinstance(session.get(key), str) and session[key]:
            os.environ[key] = session[key]
    return permissions


async def read_system(desktop, key):
    setting = SYSTEM[key]
    choices = setting.choices
    query = (setting.query or setting.command).split()
    if key == "suspend" and await run("omarchy", "sleep", "disabled", predicate=True):
        raise ValueError
    if key in ("animations", "gaps", "screensaver", "suspend"):
        disabled = await run("omarchy", *query, predicate=True)
        current = "off" if disabled else "on"
    else:
        current = await run("omarchy", *query)
    if key in ("theme", "icons", "font"):
        if key == "theme":
            names, current = current, desktop.current_theme()
        else:
            names = await run("omarchy", key, "list")
        choices = [name for name in names.splitlines() if re.fullmatch(r"\w[\w +.-]{0,127}", name)]
    elif key == "language":
        languages = await run("omarchy", "language", "list")
        choices = [code for _, code, _ in (line.split("\t") for line in languages.splitlines())
                   if re.fullmatch(r"[a-z]{2,3}(?:-[A-Za-z0-9]+)*", code)]
    elif key in ("terminal", "editor", "browser"):
        choices = [name for name in choices if shutil.which(BINARIES.get(name, name))]
    elif key == "textSize":
        match = re.match(r"text size: (\d+)( \(default\))? px", current)
        if not match:
            raise ValueError
        current = "reset" if match[2] else int(match[1])
    elif key in ("nightlight", "idle"):
        state = json.loads(current)
        if not isinstance(state, dict) or not isinstance(state.get("enabled"), bool):
            raise ValueError
        if key == "idle":
            current = "stay-awake" if state["enabled"] else "allow-idle"
        else:
            current = "on" if state["enabled"] else "off"
    elif key == "profile":
        profiles = dict(line.split("\t") for line in current.splitlines())
        choices = [name for name in choices if name in profiles]
        current = next((name for name in choices if profiles[name] == "1"), "")
    if not current or len(str(current)) > 160 or not choices:
        raise ValueError
    if current not in choices and key not in ("clock", "font", "icons", "terminal", "editor", "browser"):
        raise ValueError
    return {"current": current, "choices": choices}


async def system_settings(desktop, key):
    if key:
        return {key: await read_system(desktop, key)}
    # An unavailable device or command need not hide unrelated settings.
    limit = asyncio.Semaphore(4)

    async def read(name):
        async with limit:
            try:
                return await read_system(desktop, name)
            except (SettingsError, ValueError, OSError):
                return None

    settings = dict(zip(SYSTEM, await asyncio.gather(*(read(name) for name in SYSTEM))))
    if not any(settings.values()):
        raise SettingsError(tr("Could not read Omarchy settings."))
    return settings


def wallpapers(desktop):
    folder = desktop.wallpaper.parent / "theme/backgrounds"
    choices = sorted(path.name for path in folder.glob("*.webp")
                     if path.is_file() and not path.is_symlink() and (desktop.source / "backgrounds" / path.name).is_file())
    current = desktop.wallpaper.resolve()
    name = current.name if current.parent == folder.resolve() and current.name in choices else None
    return {"current": name, "choices": choices}


async def set_wallpaper(desktop, name):
    path = desktop.wallpaper.parent / "theme/backgrounds" / name
    await run("omarchy", "theme", "bg", "set", path, write=True)
    # The shell repoints the symlink during the wallpaper transition.
    for _ in range(30):
        if desktop.wallpaper.resolve() == path.resolve():
            break
        await asyncio.sleep(0.1)
    return wallpapers(desktop)["current"]


async def set_system(desktop, key, value):
    if key == "gaps":
        value = "off" if value == "on" else "on"
    args = [] if key in ("nightlight", "screensaver", "suspend") else [str(value)]
    await run("omarchy", *SYSTEM[key].command.split(), *args, write=True)
    return (await read_system(desktop, key))["current"]


async def change(desktop, scope, arguments):
    key, value = arguments["key"], arguments["value"]
    if scope == "theme" and key != "wallpaper":
        return await taskbar(desktop, "set", **arguments)
    setting = wallpapers(desktop) if scope == "theme" else await read_system(desktop, key)
    previous = setting["current"]
    if arguments.get("expected", previous) != previous:
        raise SettingsError(tr("The setting has changed. Read it again before retrying."))
    if value not in setting["choices"]:
        raise SettingsError(tr("Unknown setting or invalid value."))
    if previous != value:
        # Refresh permission after potentially slow hardware queries.
        if not (await access(desktop))[scope]:
            raise SettingsError(tr("Write access is disabled for these settings."))
        if scope == "theme":
            current = await set_wallpaper(desktop, value)
        else:
            current = await set_system(desktop, key, value)
        if current != value:
            raise SettingsError(tr("Could not verify the change. Read the setting again."))
    return {"key": key, "previous": previous, "current": value}


async def call(desktop, scope, write, arguments):
    key = arguments.get("key")
    if "key" in arguments and (not isinstance(key, str) or not key or len(key) > 128):
        raise SettingsError(tr("Unknown setting or invalid value."))
    if key is not None and scope == "system" and key not in SYSTEM:
        raise SettingsError(tr("Unknown setting or invalid value."))
    for name in ("value", "expected"):
        if name not in arguments:
            continue
        value = arguments[name]
        if type(value) in (int, str):
            continue
        if scope == "theme" and (isinstance(value, bool) or (
                isinstance(value, list) and value and all(isinstance(item, str) for item in value))):
            continue
        raise SettingsError(tr("Unknown setting or invalid value."))
    permissions = await access(desktop)
    if write:
        if not permissions[scope]:
            raise SettingsError(tr("Write access is disabled for these settings."))
        # Serialize changes across clients and exclude installation and rollback.
        runtime = Path(os.environ["XDG_RUNTIME_DIR"])
        with (runtime / "omarchy-luna-install.lock").open("a") as lock:
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                raise SettingsError(tr("Luna is busy. Retry after the current operation.")) from None
            return await change(desktop, scope, arguments)
    if scope == "system":
        settings = await system_settings(desktop, key)
        # Bulk queries can outlive the unlocked session that authorized them.
        permissions = await access(desktop)
    else:
        settings = {} if key == "wallpaper" else (await taskbar(desktop, "get", **arguments))["settings"]
        if not key or key == "wallpaper":
            settings["wallpaper"] = wallpapers(desktop)
    return {"settings": settings, "writable": permissions[scope]}
