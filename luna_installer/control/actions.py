"""Adapters for the desktop's existing operations. Only registered commands reach these handlers."""
import json
import os
from pathlib import Path
import subprocess
import shutil
import sys
import tempfile
import time
from types import SimpleNamespace

from .. import copy_file, write_json
from ..computer_windows import read as read_hyprland, snapshot, window_command
from ..cua import query
from .common import ControlError, decode, native_call, require, run
from .preferences import qt_core, read_file


def helper(context, script, *args, seconds=20):
    return run([sys.executable, "-B", context.plugin / script, *args], seconds=seconds)


def avatar(context, action, args):
    path = context.config / "luna-avatar"
    choices = sorted(p.stem for p in (context.plugin / "avatars").glob("*.png"))
    require(not path.is_symlink(), "corrupt")
    if action == "list":
        current = path.read_text().strip() if path.is_file() else "airplane"
        if current.startswith(("data:image/png;base64,", "file:///")):
            current = "custom"
        elif current not in choices:
            current = "airplane"
        return {"choices": choices, "current": current}
    if action == "set":
        value = args["name"]
        require(value in choices)
    else:
        image = Path(args["path"])
        require(image.is_file())
        value = helper(context, "avatar-image", image.as_uri())
        require(value.startswith("data:image/png;base64,"), "failed")
    save_text(path, value + "\n")
    return avatar(context, "list", {})


def save_text(path, value):
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=path.parent) as tmp:
        new = Path(tmp) / "data"
        new.write_text(value)
        new.chmod(0o600)
        copy_file(new, path)
    require(path.read_text() == value, "save")


def widget(context, action, args):
    from .. import widgets

    request = SimpleNamespace(action=action, **args)
    if action in ("create", "install"):
        request.directory = Path(args["directory"])
    if action == "create":
        request.template = args.get("template", "custom")
    elif action == "install":
        request.allow_feeds = args.get("allowFeeds", False)
        request.trust = args.get("trust", False)
        require(not request.trust or args.get("confirm"), "permission")
    elif action in ("validate", "preview"):
        target = Path(args["target"])
        require((target.is_absolute() and ".." not in target.parts) or widgets.packages.valid_id(args["target"]))
        if "samples" in args:
            request.samples = Path(args["samples"])
    elif action == "place":
        request.screen = args.get("screen", "primary")
        request.anchor = args.get("anchor", "top-right")
        request.key = args.get("key")
        request.position = args.get("position")
        request.size = args.get("size")
    if action in ("validate", "preview", "place"):
        request.options = args.get("options", {})
    try:
        return widgets.perform(request)
    except ValueError as error:
        raise ControlError("invalid", detail=str(error)) from None


def shortcuts(context, action, args):
    if action == "edit":
        additions = args.get("add", [])
        removals = args.get("remove", [])
        require(additions or removals)
        require(len(set(additions + removals)) == len(additions) + len(removals))
    if action in ("edit", "undo") or (action == "list" and context.session() and "desktop" in context.scopes):
        return context.shell(desktop="shortcuts", action=action, **args)
    path = context.config / "luna-shortcuts.json"
    current = read_file(path, list)
    if action == "list":
        return {"ids": current}
    ids = args["ids"]
    require(len(set(ids)) == len(ids) and len(ids) <= 4096)
    for item in ids:
        require(item not in (".", "..", "luna-files", "luna:file:.", "luna:file:..", "luna:file:")
                and "/" not in item and len(item) <= 512)
    require(args.get("expected", current) == current, "conflict")
    if context.session():
        return context.shell(desktop="shortcuts", action="set", ids=ids, expected=current)
    if current != ids:
        write_json(path, ids)
        require(read_file(path, list) == ids, "save")
    return {"previous": current, "ids": ids}


def sounds(context, action, args):
    directory = context.plugin / "sounds/stereo"
    names = sorted(file.stem for file in directory.glob("*.wav"))
    if action == "list":
        return {"sounds": names}
    name = args["name"]
    require(name in names)
    run(["pw-play", "--media-role=Event", "--latency=20ms", directory / (name + ".wav")], env=context.env)
    return {"played": name}


def input_source(context, action, args):
    status = context.shell(input="list")
    if action == "list":
        return status
    require(status.get("available"), "unavailable")
    target = args["action"]
    require(target in ("next", "previous", "last", "show") or
            target in [source["value"] for source in status.get("sources", [])])
    return context.shell(input=target)


def resources(context, action, args):
    if action == "open":
        return context.shell(desktop="resource", **args)
    if action == "pause":
        return context.shell(pauseViewer=args["paused"])
    if action == "history":
        return context.shell(history=args.get("minutes", 1))
    mode = "processes" if action == "processes" else args.get("mode", "basic")
    interval = args.get("interval", 500)
    require(100 <= interval <= 10000)
    sample = decode(helper(context, "resource_monitor.py", "--snapshot", mode, str(interval),
                           seconds=15 + interval / 1000))
    if action == "processes":
        return qt_core(context, processes=sample, request=args)
    return sample


def nearby(context, action, args):
    return context.shell(nearby=action, arguments=args)


def remote(context, action, args):
    result = context.shell(remote=action, arguments=args)
    if action == "start":
        deadline = time.monotonic() + 6
        while result.get("state") == "starting":
            require(time.monotonic() < deadline, "timeout")
            time.sleep(0.1)
            result = context.shell(remote="status", arguments={})
        require(result.get("state") == "waiting", "unavailable")
    return result


def devices(context, action, args):
    request = {"start": True} if action == "start" else args
    result = decode(helper(context, "openlogi.py", json.dumps(request), seconds=40))
    if action == "configure" and result.get("warning"):
        raise ControlError("conflict" if result["warning"] == "conflict" else "failed", device=result)
    require(result.get("warning") not in ("failed", "startFailed"), "unavailable")
    return result


def cables(context, action, args):
    if action == "list":
        return {"ports": decode(helper(context, "cablepeek.py"))}
    helper(context, "cablepeek.py", "--eject", args["id"])
    return {"ejected": args["id"]}


def tray(context, action, args):
    return context.shell(tray=action, **args)


def menu(context, action, args):
    deadline = time.monotonic() + 12
    result = context.shell(menu=action, refresh=True, **args)
    while result.get("pending"):
        require(time.monotonic() < deadline, "timeout")
        time.sleep(0.15)
        result = context.shell(menu=action, refresh=False, **args)
    return result


def notifications(context, action, args):
    if action in ("list", "close", "activate"):
        return context.shell(notifications=action, **args)
    commands = {"count": ["count"], "clear": ["dismissAll"], "dismiss": ["dismissOne"], "history": ["showHistory"]}
    command = ["dismiss", args["summary"]] if "summary" in args else commands[action]
    value = run(["omarchy-shell", "notifications", *command], env=context.env)
    if action == "count":
        require(value.isdecimal(), "version")
        return {"count": int(value)}
    return {"result": value}


def selection(context, action, args):
    result = context.shell(selection=action, **args)
    # A poll must never replay an invocation, even after an IPC timeout.
    if action == "invoke":
        deadline = time.monotonic() + 6
        while result.get("pending"):
            require(time.monotonic() < deadline, "timeout")
            time.sleep(0.15)
            result = context.shell(selection="result", revision=args["revision"])
    return result


def clipboard(context, action, args):
    if action == "sources":
        return context.shell(clipboard=action)
    program = [sys.executable, "-B", context.plugin / "desktop-files"]

    def read():
        return decode(run([*program, "read"], env=context.env))

    if action == "list":
        return read()
    if action == "copyText":
        run([*program, "copyText"], data=args["text"], env=context.env)
        return {"copied": True}
    if action not in ("paste", "pasteShortcuts"):
        require(args["items"])
        mode = {"copy": "copyFiles", "cut": "cutFiles"}.get(action, action)
        run([*program, mode, *args["items"]], env=context.env)
        if action == "copyPaths":
            return {"copied": args["items"]}
        return read()
    selection = read()
    require(selection == {"items": args["expected"], "mode": args["mode"]} and args["expected"], "conflict")
    if action == "pasteShortcuts":
        return context.shell(desktop="shortcuts", action="paste", **selection)
    folder = Path(args["destination"])
    require(folder.is_dir())
    action = "link" if args.get("link") else args["mode"]
    context.session(True)
    result = native(context, "files.paste", {"mode": action, "paths": args["expected"], "destination": str(folder)})
    if action == "cut" and read() == selection:
        run(["wl-copy", "--clear"], env=context.env)
    return result


def desktop(context, action, args):
    if action != "show":
        return context.shell(desktop=action, **args)
    name = "showDesktop" if args["show"] else "restoreDesktop"
    command = f'function() hl.plugin.luna.control("", "{name}") end'
    dispatch_frame(context, command)
    return {"requested": name}


def dispatch_frame(context, command):
    loaded = query(context.env, "hyprctl", "-j", "plugin", "list")
    require(isinstance(loaded, list) and any(p["name"] == "luna-frame" for p in loaded), "version")
    context.session(True)
    require(run(["hyprctl", "dispatch", command], env=context.env) == "ok", "version")


def windows(context, action, args):
    env = context.env
    if action == "list":
        return snapshot(env)
    window, pid = args["id"], args["pid"]
    require(window > 0 and pid > 0)
    if action != "action":
        placement = SimpleNamespace(windows=False, move=None, workspace=None, resize=None)
        fields = {"move": ("x", "y"), "resize": ("width", "height"), "workspace": ("workspace",)}
        setattr(placement, action, [window, pid, *(args[key] for key in fields[action])])
        return window_command(placement, env)

    def target(clients):
        current = next((row for row in clients if row.get("mapped") and row["address"] == f"0x{window:x}"
                        and row["pid"] == pid), None)
        require(current, "conflict")
        return current

    target(read_hyprland(env, "clients"))
    name = args["action"]  # enum validated by the shared catalog
    grid = args.get("grid", "2x2")
    if "grid" in args:
        require(name in ("leftHalf", "rightHalf", "topHalf", "bottomHalf", "topLeft", "topRight",
                         "bottomLeft", "bottomRight", "middle"))
    require(name != "middle" or grid != "2x2")
    dispatch = f'hl.plugin.luna.control("{window:x}", "{name}", "{grid}")'
    command = (f'function() local w=hl.get_window("address:0x{window:x}") '
               f'if w and w.pid=={pid} then {dispatch} end end')
    dispatch_frame(context, command)
    if name == "maximize":
        # A successful dispatch only acknowledges delivery. A closed, fixed
        # size or exclusively fullscreen window may have declined the action.
        current = target(read_hyprland(env, "clients"))
        require(current["workspace"]["name"] != "special:minimized" and current["fullscreen"] == 1, "failed")
    return {"requested": name, "id": window}


def workspaces(context, action, args):
    if action == "action":
        name = args["action"]
        dispatch_frame(context, f'function() hl.plugin.luna.control("", "{name}") end')
        return {"requested": name}
    rows = query(context.env, "hyprctl", "-j", "workspaces")
    require(isinstance(rows, list), "version")
    if action == "list":
        return {"workspaces": rows}
    if action == "reorder":
        ids = args["ids"]
        require(2 <= len(ids) <= len(rows) and all(type(i) is int and i > 0 for i in ids))
        require(len(set(ids)) == len(ids) and set(ids) <= {row["id"] for row in rows})
        command = ('function() local reorder=dofile(os.getenv("HOME") .. '
                   '"/.config/omarchy/plugins/alextjy.luna/workspaces.lua") '
                   'reorder({' + ",".join(map(str, ids)) + '}) end')
    else:
        require(0 < args["id"] <= 2147483647)
        command = 'hl.dsp.focus({ workspace = "' + str(args["id"]) + '" })'
    run(["hyprctl", "dispatch", command], env=context.env)
    return {"requested": action}


def native(context, name, args):
    if name == "apps.list" and context.session():
        return context.shell(menu="search", **args)
    if name == "apps.launch":
        return context.shell(desktop="launch", id=args["id"])
    if name == "files.terminal":
        require(Path(args["path"]).is_dir())
        subprocess.Popen(["xdg-terminal-exec"], cwd=args["path"], env=context.env, start_new_session=True,
                         stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return {"requested": args["path"]}
    if name == "files.open":
        path = Path(args["path"])
        require(path.is_file() or path.is_dir())
        layout = args.get("layout")
        if layout == "split":
            count = args.get("panes", 2)
            width = args.get("perRow", 2)
            require(width <= count, key="perRow")
            layout = f"split:{count}:{width}"
        else:
            require("panes" not in args and "perRow" not in args)
        if layout:
            require("app" not in args and path.is_dir() and os.access(path, os.R_OK | os.X_OK))
            program = context.desktop.state / "luna-files/luna-files"
            context.session(True)
            subprocess.Popen([program, "--layout", layout, "--", str(path)], env=context.env,
                             start_new_session=True, stdin=subprocess.DEVNULL,
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            return {"requested": args["path"]}
        command = ["gio", "open", path.as_uri()]
        if "app" in args:
            app = native(context, "apps.properties", {"id": args["app"]})
            command = ["gio", "launch", app["desktopFile"], path.as_uri()]
        context.session(True)
        run(command, env=context.env)
        return {"requested": args["path"]}
    if name == "localsend.receive":
        require(context.job, "invalid", use="jobs.start")
    if name == "files.configure":
        require(args["changes"] or args.get("resetViews"))
    if name == "clamav.configure":
        require(args["changes"])
    if name == "clamav.service":
        key = args["service"]
        unit = "clamav-freshclam-once.timer" if key == "timer" else f"clamav-{key}.service"
        units = [unit]
        if key == "daemon" and args["operation"] == "stop":
            units.append("clamav-daemon.socket")
        if key == "daemon" and args["operation"] == "restart":
            services = native(context, "clamav.status", {})["services"]
            if services.get("clamav-clamonacc.service", {}).get("state") == "running":
                units.append("clamav-clamonacc.service")
        run(["sudo", "-n", "/usr/bin/systemctl", "--no-pager", args["operation"], *units], seconds=90)
        return {"service": unit, "completed": args["operation"]}
    if name in ("archive.create", "archive.update"):
        require(all(Path(p).is_absolute() for p in args.get("members", [])))
    if name == "files.search":
        require(args.get("pattern") or args.get("contents"))
    program = context.desktop.state / "luna-files/luna-files"
    if name == "clamav.askAgent":
        preview = native_call(program, "clamav.analysis", {"evidence": args["evidence"]})
        require(preview["prompt"] == args["expected"], "conflict")
        context.session(True)
        run(["omarchy-agent-prompt", preview["prompt"]], env=context.env)
        return {"requested": "analysis"}
    data = native_call(program, name, args, job=context.job)
    if name in ("clamd.configure", "freshclam.configure"):
        require(args["changes"])
        if not args.get("preview"):
            kind = name.split(".")[0]
            binary = str(program).replace("\\", "\\\\").replace(" ", "\\ ")
            require(not any(ord(c) < 32 for c in binary))
            env = dict(os.environ, SUDO_EDITOR=f"{binary} --control-editor {kind}")
            context.session()
            run(["sudoedit", "-n", f"/etc/clamav/{kind}.conf"], env=env, data=json.dumps(args), seconds=90)
            data = native(context, kind + ".settings", {})
            require(data["revision"] != args["expected"], "save")
    return data


def filter_packages(report, args):
    source = args.get("source")
    words = args.get("filter", "").casefold().split()
    reason = args.get("reason", "all")

    def selected(key, items, details):
        for index, item in enumerate(items):
            if isinstance(item, list):
                name, version, available = item
                extra = details[index] if len(details) == len(items) else {}
                fields = (name, version, available, key, extra.get("repository", ""), extra.get("description", ""))
                if args.get("details"):
                    item = dict(extra, name=name, source=key, version=version, available=available)
            else:
                kind = "dependency" if item.get("automatic") else "explicit"
                if reason == "orphan" and not item.get("orphan"):
                    continue
                if reason not in ("all", "orphan", kind):
                    continue
                fields = (item["name"], item.get("description", ""))
            if words:
                text = " ".join(fields).casefold()
                if not all(word in text for word in words):
                    continue
            yield item

    result = {}
    for key, group in report.items():
        if source and key != source:
            continue
        group = group.copy()
        details = group.pop("details", [])
        if words or reason != "all" or args.get("details"):
            group["items"] = list(selected(key, group["items"], details))
        result[key] = group
    return result


def packages(context, action, args):
    if action in ("terminal", "input"):
        if action == "input":
            require(args["revision"] and 0 < len(args["text"].encode()) <= 4096)
        program = context.desktop.state / "luna-files/luna-files"
        return native_call(program, "packages." + action, args, env=context.env)
    env = dict(context.env or os.environ, LUNA_NON_INTERACTIVE="1", OMARCHY_UPDATE_UNATTENDED="1")
    if action == "upgrade":
        sources = args["sources"]
        require(sources and len(set(sources)) == len(sources))
        options = ["all"] if args.get("all") else []
        run(["bash", context.plugin / "update", *options, *sources], seconds=3600, env=env)
        return {"completed": sources}
    if action == "updates":
        return filter_packages(decode(helper(context, "updates.py", seconds=240)), args)
    if action == "list":
        return filter_packages(decode(helper(context, "packages.py", "installed", seconds=180)), args)
    if action == "search":
        return decode(helper(context, "packages.py", "search", args.get("source", ""), args["term"], seconds=120))
    targets = args["targets"] if action == "batch" else [args]
    require(targets)
    command = ["bash", context.plugin / "update", "package", args["operation"]]
    for target in targets:
        command.extend([target["source"], target["name"], target.get("version", "")])
    run(command, seconds=1200, env=env)
    if action == "batch":
        return {"completed": args["operation"], "targets": targets}
    return {"completed": args["operation"], "name": args["name"]}


def mole(context, action, args):
    if action in ("settings", "configure"):
        folder = context.config.parent / "mole"
        require(not folder.is_symlink(), "corrupt")
        current = {}
        comments = {}
        for key in ("whitelist", "purge_paths"):
            path = folder / key
            require(not path.is_symlink(), "corrupt")
            lines = path.read_text().splitlines() if path.exists() else []
            current[key] = [s.strip() for s in lines if s.strip() and not s.strip().startswith("#")]
            comments[key] = [s for s in lines if s.lstrip().startswith("#")]
        if action == "configure":
            key = args["key"]
            require(current[key] == args["expected"], "conflict")
            entries = args["entries"]
            require(all(s.strip() == s and not s.startswith("#") and len(s.splitlines()) == 1
                        and (key == "whitelist" or s.startswith(("/", "~/"))) for s in entries))
            if entries != current[key]:
                save_text(folder / key, "".join(line + "\n" for line in comments[key] + entries))
                current[key] = entries
        return current
    name = args["command"]
    search = os.pathsep.join([os.getenv("PATH", ""), str(context.desktop.home / ".local/bin"),
                              str(context.desktop.state / "luna-mole")])
    program = shutil.which("mole", path=search) or shutil.which("mo", path=search)
    require(program, "unavailable")
    if name == "applications":
        return {"applications": decode(run([program, "uninstall", "--list"]))}
    if name in ("status", "analyze", "history"):
        command = [program, name, "--json"]
        if name == "analyze" and "path" in args:
            command.append(args["path"])
        return {"report": decode(run(command, seconds=300))}
    command = [program, "--version" if name == "version" else name]
    if name != "version":
        if args.get("preview", True):
            command.append("--dry-run")
        else:
            require(args.get("confirm"), "permission")
            if name in ("uninstall", "purge"):
                command.append("--yes")
        if name == "uninstall":
            require(args.get("applications"))
            command.extend(["--", *args["applications"]])
    return {"report": run(command, seconds=300)}


def lifecycle(context, action, args):
    command = [context.desktop.source / "luna", action]
    if action == "doctor":
        return decode(run([*command, "--json"], seconds=45, codes=(0, 1)))
    if action in ("install", "update"):
        command.append("--non-interactive")
    if "version" in args:
        command.extend(["--version", args["version"]])
    if args.get("agentSkill"):
        command.append("--agent-skill")
    if args.get("desktopOnly"):
        command.append("--desktop-only")
    if action == "component":
        command.append(args["name"])
    env = dict(context.env, LUNA_NON_INTERACTIVE="1")
    run(command, env=env, seconds=3600)
    return {"completed": action}
