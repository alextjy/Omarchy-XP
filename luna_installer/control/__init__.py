"""Luna control API. No transport can dispatch an unregistered operation."""
from contextlib import nullcontext
import subprocess

from . import actions, network, phone_shelf, preferences, system
from .catalog import ANDROID_PACKAGE, CONDITIONAL_SCOPES, OPERATIONS, authorized
from .common import Context, ControlError, require, same_json


HANDLERS = {
    "selection": actions.selection,
    "phoneShelf": phone_shelf.execute,
    "remote": actions.remote,
    "clipboard": actions.clipboard, "tray": actions.tray, "notifications": actions.notifications,
    "desktop": actions.desktop, "widget": actions.widget, "menu": actions.menu,
    "config": preferences.config, "snapshot": preferences.snapshot,
    "system": system.system, "wallpaper": system.wallpaper, "avatar": actions.avatar,
    "shortcuts": actions.shortcuts, "sounds": actions.sounds, "input": actions.input_source,
    "nearby": actions.nearby, "devices": actions.devices, "cables": actions.cables, "resources": actions.resources,
    "windows": actions.windows, "workspaces": actions.workspaces, "mole": actions.mole,
    "packages": actions.packages, "lifecycle": actions.lifecycle,
    "mihomo": network.mihomo, "tailscale": network.tailscale, "syncthing": network.syncthing,
}


def capabilities(context, name=None):
    require(name is None or name in OPERATIONS, "unknown")
    scopes = context.scopes
    entries = {}
    for key, spec in OPERATIONS.items():
        if name and key != name:
            continue
        allowed = authorized(key, scopes)
        entries[key] = {"scopes": list(spec.scopes), "authorized": allowed, "session": spec.live,
                        "write": spec.write, "background": spec.background}
        if key in CONDITIONAL_SCOPES:
            entries[key]["conditionalScopes"] = CONDITIONAL_SCOPES[key]
        if key.startswith("phoneShelf."):
            entries[key]["android"] = {"package": ANDROID_PACKAGE, "unlocked": True, "foreground": "ShelfActivity"}
            if key in ("phoneShelf.syncClipboard", "phoneShelf.clipboardStatus"):
                entries[key]["android"].update(transport="tailscale", clipboardOptIn=True, textLimitBytes=131072)
                entries[key]["requires"] = ["shelf.clipboard", "omarchy.clipboard", "tailscale"]
            else:
                entries[key]["android"]["adb"] = "authorized"
        if key.startswith("remote."):
            phone = key in ("remote.view", "remote.pointer", "remote.type")
            entries[key]["remote"] = {"unlocked": True, "phoneRequired": phone}
            if "network" in spec.scopes:
                entries[key]["remote"].update(transport="tailscale", modes=["tailscale0", "userspace"], tcp=47931)
            if phone:
                entries[key]["android"] = {"package": ANDROID_PACKAGE, "unlocked": True, "foreground": "RemoteActivity"}
                entries[key]["requires"] = ["tailscale", "wayland.capture"]
            if key == "remote.pointer":
                entries[key]["requires"].append("wayland.virtualPointer")
            if key == "remote.type":
                entries[key]["requires"].append("wtype")
        if name:
            entries[key]["inputSchema"] = spec.schema()
    return {"schema": 1, "operations": entries, "granted": sorted(scopes)}


def execute(context, name, args):
    require(isinstance(name, str) and name in OPERATIONS, "unknown")
    spec = OPERATIONS[name]
    spec.check(args)
    context.allow(*spec.scopes)
    for field, choices in CONDITIONAL_SCOPES.get(name, {}).items():
        context.allow(*choices.get(args.get(field), ()))
    require(authorized(name, context.scopes), "permission")
    if "confirm" in args:
        require(args["confirm"] is True, "permission")
    if name == "capabilities":
        return capabilities(context, args.get("name"))
    if name == "status":
        live = bool(context.session())
        status = context.shell(status=True) if live else {}
        if live:
            require(same_json(status.get("version"), 1), "version")
            require(status.get("instance") == context.env["HYPRLAND_INSTANCE_SIGNATURE"], "session")
        return {"live": live, "schema": 1, "ready": status.get("ready", not live),
                "version": (context.desktop.source / "VERSION").read_text().strip(),
                "native": (context.desktop.state / "luna-files/luna-files").is_file()}
    group, action = name.split(".", 1)
    if group in ("config", "snapshot"):
        return HANDLERS[group](context, action, args)
    context.session(spec.live, any_theme=group in ("lifecycle", "system"))
    if group == "jobs":
        from .jobs import jobs
        return jobs(context, action, args)
    # The installer owns its lock. Long native jobs have independent commit
    # and conflict checks and should not block unrelated desktop preferences.
    lock = spec.write and group in ("avatar", "shortcuts", "system", "devices", "wallpaper", "clamd", "freshclam")
    if name in ("mole.configure", "files.configure", "clamav.configure", "clamav.reset", "clamav.handle",
                "localsend.accept", "localsend.reject"):
        lock = True
    with context.writing() if lock else nullcontext():
        if group == "localsend" and action in ("accept", "reject"):
            from .jobs import decide_offer
            result = decide_offer(context, action, args)
        elif group in ("files", "trash", "archive", "clamav", "clamd", "freshclam", "apps", "localsend", "virustotal"):
            result = actions.native(context, name, args)
        else:
            result = HANDLERS[group](context, action, args)
    if not spec.write:
        context.session(spec.live, any_theme=group in ("lifecycle", "system"))
    return result


def call(desktop, scopes, name, args, *, job=None):
    try:
        return execute(Context(desktop, scopes, job=job), name, args)
    except ControlError as error:
        return error.result()
    except (FileNotFoundError, ImportError):
        return ControlError("unavailable").result()
    except PermissionError:
        return ControlError("permission").result()
    except (TimeoutError, subprocess.TimeoutExpired):
        return ControlError("timeout").result()
    except (OSError, RuntimeError, KeyError, ValueError, TypeError, AttributeError, IndexError, OverflowError,
            subprocess.SubprocessError):
        return ControlError("failed").result()
