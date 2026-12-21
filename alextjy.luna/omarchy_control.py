"""Read Omarchy preferences and apply one explicitly selected CLI operation."""

from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
import fcntl
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

import packages


class Problem(Exception):
    """Only stable message keys cross the boundary into the shell."""


def run(args, *, timeout=3, predicate=False, failure="failed", preserve_whitespace=False):
    # Keep a deadline on the entire CLI process group even if a plugin reload
    # destroys the settings window while the operation is in progress.
    try:
        process = subprocess.run(["timeout", "-k", "2", str(timeout), *args], stdin=subprocess.DEVNULL,
                                 stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, start_new_session=True,
                                 timeout=timeout + 3)
    except subprocess.TimeoutExpired:
        # A detached service may retain the output pipe past the command's exit.
        raise Problem("timeout") from None
    code = process.returncode
    if code in (124, 137, -9):
        raise Problem("timeout")
    if code == 127:
        raise Problem("missing")
    if predicate and code in (0, 1):
        return code == 0
    if code:
        raise Problem(failure)
    output = process.stdout.decode("utf-8", "replace")
    return output.removesuffix("\n") if preserve_whitespace else output.strip()


def cli(route, *arguments, **options):
    # Routes come from the tables below. User data is always a separate argument.
    return run(["omarchy", *route.split(), *arguments], **options)


@dataclass(frozen=True)
class Setting:
    command: str
    choices: tuple = ("on", "off")
    query: str = ""
    confirm: str = ""


EDGES = ("top", "bottom", "left", "right")
SETTINGS = {
    "workspace": Setting("hyprland workspace layout default", ("dwindle", "floating", "scrolling"),
                         confirm="confirmWorkspace"),
    "corners": Setting("hyprland corners", ("theme", "rounded", "sharp")),
    "transparency": Setting("hyprland window transparency", ("opaque", "transparent", "glassy")),
    "gaps": Setting("hyprland toggle window-no-gaps", query="hyprland toggle enabled window-no-gaps"),
    "singleWindow": Setting("hyprland toggle single-window-aspect-ratio",
                            query="hyprland toggle enabled single-window-aspect-ratio"),
    "animations": Setting("toggle animations", query="hyprland animations off"),
    "nightlight": Setting("toggle nightlight", query="toggle nightlight --status"),
    "textSize": Setting("display text size", ("reset", *map(str, range(9, 21))), confirm="confirmSize"),
    "icons": Setting("icons set", (), "icons current"),
    "barPosition": Setting("bar position", EDGES, confirm="confirmBar"),
    "barBackground": Setting("bar background", ("opaque", "glassy", "none")),
    "clock": Setting("bar set omarchy.clock format",
                     ("HH:mm", "h:mm AP", "dddd HH:mm", "dddd h:mm AP", "dddd HH:mm:ss",
                      "dddd h:mm:ss AP", "ddd d MMM HH:mm", "ddd d MMM h:mm AP",
                      "d MMMM 'W'ww yyyy", "yyyy-MM-dd HH:mm"),
                     "bar get omarchy.clock format"),
    "verticalClock": Setting("bar set omarchy.clock verticalFormat",
                             ("HH\n—\nmm", "h\n—\nmm\nAP", "dd\nMMM\n'W'ww\n''yy", "HH\nmm"),
                             "bar get omarchy.clock verticalFormat"),
    "dockPosition": Setting("dock position", EDGES),
    "dockVisibility": Setting("dock visibility", ("always", "first-app", "hidden", "off"),
                              confirm="confirmDock"),
    "dockBackground": Setting("dock background", ("auto", "glassy", "none")),
    "dnd": Setting("shell notifications setDnd", query="shell notifications isDnd"),
    "crash": Setting("toggle crash-capture", query="toggle enabled crash-capture-off"),
    "screensaver": Setting("toggle screensaver", query="toggle enabled screensaver-off"),
    "idle": Setting("toggle idle", ("allow-idle", "stay-awake"), "toggle idle status", "confirmIdle"),
    "suspend": Setting("toggle suspend", query="toggle enabled suspend-off"),
    "profile": Setting("powerprofiles set autodetect", ("power-saver", "balanced", "performance"),
                       "powerprofiles list --active-state"),
    "charge": Setting("battery limit", ("on", "off", "once"), "battery limit status"),
    "browser": Setting("default browser", ("chrome", "chromium", "firefox", "brave", "brave-origin",
                                           "edge", "zen", "ladybird"), confirm="confirmBrowser"),
    "editor": Setting("default editor", ("plain", "code", "cursor", "zeditor", "subl", "helix", "vim",
                                         "emacs", "nvim"), confirm="confirmEditor"),
    "terminal": Setting("default terminal", ("foot", "ghostty", "alacritty", "kitty"), confirm="confirmTerminal"),
}
APPLICATIONS = {"browser", "editor", "terminal"}
BINARIES = {"chrome": "google-chrome-stable", "edge": "microsoft-edge-stable", "zen": "zen-browser"}
MENUS = {"setup", "appearance", "appearance.font", "setup.default", "setup.config", "setup.keyboard",
         "setup.region", "setup.network", "setup.security"}
TOGGLES = {"nightlight", "screensaver", "suspend", "crash"}


def read_setting(key):
    setting = SETTINGS[key]
    choices = setting.choices
    query = setting.query or setting.command
    if key == "suspend" and cli("sleep disabled", predicate=True):
        raise Problem("unavailable")
    if key in {"animations", "gaps", "screensaver", "suspend", "crash"}:
        # These commands test the inverted "off" flag by exit status.
        current = "off" if cli(query, predicate=True) else "on"
    elif key == "singleWindow":
        current = "on" if cli(query, predicate=True) else "off"
    elif key in {"clock", "verticalClock"}:
        # The widget can omit either format. Check its presence independently
        # and keep any spaces or blank lines in a custom format.
        try:
            current = cli(query, preserve_whitespace=True)
        except Problem as error:
            if str(error) != "failed" or cli("bar get omarchy.clock id") != "omarchy.clock":
                raise
            current = "dddd HH:mm" if key == "clock" else "HH\n—\nmm"
    else:
        current = cli(query)
    if key in {"idle", "nightlight"}:
        state = json.loads(current)
        if not isinstance(state, dict) or not isinstance(state.get("enabled"), bool):
            raise Problem("invalid")
        if key == "idle":
            current = "stay-awake" if state["enabled"] else "allow-idle"
        else:
            current = "on" if state["enabled"] else "off"
    elif key == "profile":
        profiles = dict(line.split("\t") for line in current.splitlines())
        choices = tuple(value for value in choices if value in profiles)
        current = next((value for value in choices if profiles[value] == "1"), "")
    elif key in {"clock", "verticalClock"} and current not in choices:
        # Show custom formats until the user picks a preset.
        choices = (current, *choices)
    elif key == "charge" and current == "mixed":
        choices = (current, *choices)
    elif key == "icons":
        choices = tuple(name for name in cli("icons list").splitlines()
                        if re.fullmatch(r"[a-zA-Z0-9_][a-zA-Z0-9 ._+-]{0,100}", name))
    elif key == "textSize":
        match = re.match(r"text size: (\d+)( \(default\))? px", current)
        if not match:
            raise Problem("invalid")
        current = "reset" if match[2] else match[1]
    elif key in APPLICATIONS:
        choices = tuple(value for value in choices if shutil.which(BINARIES.get(value, value)))
    if not current or not choices or (current not in choices and key not in APPLICATIONS | {"icons"}):
        raise Problem("unavailable")
    return {"current": current, "choices": choices, "confirm": setting.confirm}


def settings_snapshot():
    def read(key):
        try:
            return read_setting(key)
        except (Problem, OSError, ValueError):
            return None

    with ThreadPoolExecutor(max_workers=4) as pool:
        values = dict(zip(SETTINGS, pool.map(read, SETTINGS)))
    if not any(values.values()):
        raise Problem("readFailed")
    return values


def set_value(request):
    key, value = request["key"], request["value"]
    before = read_setting(key)
    if request["before"] != before["current"]:
        return {"value": before, "error": "conflict"}
    if value not in before["choices"] or (before["confirm"] and request.get("confirmed") is not True):
        raise Problem("invalid")
    if before["current"] == value:
        return {"value": before}
    if key == "gaps":
        value = "off" if value == "on" else "on"
    args = [] if key in TOGGLES else [value]
    error = ""
    try:
        cli(SETTINGS[key].command, *args, timeout=20)
    except Problem as problem:
        error = str(problem)
    # Some commands can fail after saving the setting, e.g. when reloading.
    try:
        after = read_setting(key)
    except (OSError, Problem, ValueError):
        return {"error": error or "verify"}
    if after["current"] != request["value"]:
        error = error or "verify"
    return {"value": after, "error": error}


PROTECTED = packages.PROTECTED_PLUGINS | {"omarchy.lock", "omarchy.idle", "omarchy.polkit"}


def plugin_directory(plugin_id):
    # Omarchy's plugin add, update and remove commands all use this path.
    return Path.home() / ".config/omarchy/plugins" / plugin_id


def plugin_source(path):
    if path.is_symlink():
        return "link"
    git = path / ".git"
    if git.is_symlink() or (git.exists() and not git.is_dir()):
        return "external"
    return "git" if git.is_dir() else "local"


def plugin_row(item):
    plugin_id = item["id"]
    enabled = item["enabled"]
    kinds = item.get("kinds", [])
    if (not isinstance(plugin_id, str) or not packages.valid_name("Plugins", plugin_id)
            or not isinstance(enabled, bool) or not isinstance(item.get("firstParty"), bool)
            or not isinstance(kinds, list)):
        raise Problem("invalid")
    source = "builtin"
    version = stamp = ""
    if not item["firstParty"] and not plugin_id.startswith("omarchy."):
        path = plugin_directory(plugin_id)
        manifest = path / "manifest.json"
        source = "external"
        try:
            if manifest.is_file() and not manifest.is_symlink():
                data = json.loads(manifest.read_text())
                if isinstance(data, dict) and data.get("id") == plugin_id:
                    source = plugin_source(path)
                    version = str(data.get("version", ""))[:64]
                    stamp = f"{path.lstat().st_ino}.{manifest.stat().st_mtime_ns}"
                    # A remote can change while the manifest and working tree
                    # stay identical. Keep Git's local configuration out of IPC.
                    config = path / ".git" / "config"
                    if source == "git" and config.is_file():
                        info = config.stat()
                        stamp += f".{info.st_ino}.{info.st_ctime_ns}"
        except (OSError, ValueError):
            pass
    actions = []
    protected = plugin_id in PROTECTED or item.get("clonedFrom") in PROTECTED
    if not protected:
        if "bar" not in kinds:
            if not enabled:
                actions.append("enable")
            elif item.get("canDisable", True) is True:
                actions.append("disable")
        if source == "git":
            actions.append("update")
        if source in {"git", "local", "link"} and not ("bar" in kinds and enabled):
            actions.append("remove")
    return {"id": plugin_id, "name": str(item.get("name") or plugin_id)[:160],
            "enabled": enabled, "source": source, "version": version,
            "actions": actions, "token": f"{source}.{enabled}.{stamp}"}


def plugins_snapshot():
    items = json.loads(cli("plugin list", "--json", failure="listFailed"))
    if not isinstance(items, list):
        raise Problem("invalid")
    rows = [plugin_row(item) for item in items]
    if len({row["id"] for row in rows}) != len(rows):
        raise Problem("invalid")
    return sorted(rows, key=lambda row: row["source"] == "builtin")


def change_plugin(request, rows):
    action = request["action"]
    if action == "add":
        try:
            args = packages.command("install", "Plugins", request["url"], "")
        except ValueError:
            raise Problem("badUrl") from None
        run([*args, "--yes"], timeout=90, failure="addFailed")
        return
    plugin_id = request["id"]
    plugin = next((row for row in rows if row["id"] == plugin_id), None)
    if not plugin or plugin["token"] != request["token"] or action not in plugin["actions"]:
        raise Problem("conflict")
    if action in ("remove", "update") and plugin["source"] == "git":
        # Removal deletes the checkout. A failed update can reset it on rollback.
        dirty = run(["git", "--no-optional-locks", "-C", str(plugin_directory(plugin_id)),
                     "status", "--porcelain", "--untracked-files=normal", "--ignored"])
        if dirty:
            raise Problem("dirty")
    if action in ("remove", "update"):
        cli("plugin " + action, plugin_id, "--yes", timeout=90, failure=action + "Failed")
    else:
        cli("plugin " + action, plugin_id, timeout=10)


def manage_plugin(request):
    if request.get("confirmed") is not True:
        raise Problem("invalid")
    before = plugins_snapshot()
    try:
        change_plugin(request, before)
    except Problem as problem:
        return {"error": str(problem), "data": plugins_snapshot()}

    # Rescanning after add/remove is asynchronous. Only retry the read.
    action = request["action"]
    old_ids = {row["id"] for row in before}
    for delay in (0, 0.1, 0.3, 0.6):
        if delay:
            time.sleep(delay)
        rows = plugins_snapshot()
        current = {row["id"]: row for row in rows}
        if action == "add":
            # Other plugins can appear during a rescan. Match the requested
            # repository, including when Git uses a local URL rewrite.
            for plugin_id in current.keys() - old_ids:
                plugin = current[plugin_id]
                if plugin["source"] != "git" or plugin["enabled"]:
                    continue
                try:
                    origin = run(["git", "-C", str(plugin_directory(plugin_id)), "config",
                                  "--local", "--get", "remote.origin.url"], failure="verify")
                except Problem as problem:
                    # A different local checkout may have no origin at all.
                    if str(problem) != "verify":
                        raise
                    continue
                if origin == request["url"]:
                    return {"data": rows, "added": plugin_id}
        elif action == "remove":
            if request["id"] not in current:
                return {"data": rows}
        elif action == "update":
            if current.get(request["id"], {}).get("source") == "git":
                return {"data": rows}
        else:
            plugin = current.get(request["id"])
            if plugin and plugin["enabled"] == (action == "enable"):
                return {"data": rows}
    return {"data": rows, "error": "verify"}


def handle(request):
    if not shutil.which("omarchy"):
        raise Problem("missing")
    page = request["page"]
    action = request.get("action", "read")
    if page not in ("settings", "plugins"):
        raise Problem("invalid")
    if action == "read":
        return {"data": settings_snapshot() if page == "settings" else plugins_snapshot()}
    if page == "settings" and action == "menu":
        route = request["route"]
        if route not in MENUS:
            raise Problem("invalid")
        if cli("menu summon", route, failure="menuFailed") != "ok":
            raise Problem("menuFailed")
        return {}

    # Serialize mutations across windows without a separate lock file.
    with open(__file__, "rb") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise Problem("busy") from None
        if page == "plugins":
            return manage_plugin(request)
        if action == "set":
            return set_value(request)
        raise Problem("invalid")


def main():
    try:
        request = json.loads(sys.argv[1])
        if (len(sys.argv) == 2 and isinstance(request, dict) and request.get("page") == "plugins"
                and request.get("confirmed") is True and shutil.which("omarchy-update-lock")):
            # Revalidate the selection under the same lock as Luna's package manager.
            command = ["omarchy-update-lock", "run", sys.executable, "-B", __file__, sys.argv[1], "locked"]
            result = json.loads(run(command, timeout=120, failure="busy"))
        else:
            result = handle(request)
    except Problem as error:
        result = {"error": str(error)}
    except (IndexError, KeyError, ValueError, TypeError):
        result = {"error": "invalid"}
    except OSError:
        result = {"error": "failed"}
    print(json.dumps(result))


if __name__ == "__main__":
    main()
