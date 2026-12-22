"""One preference transaction per request, with the same rules inside and outside Shell."""
from contextlib import nullcontext
import json
import os
import re
import shutil
import subprocess

from .. import write_json
from .common import ControlError, MESSAGES, decode, require, same_json


def read_file(path, kind):
    require(not path.is_symlink(), "corrupt")
    try:
        raw = path.read_bytes()
    except FileNotFoundError:
        return kind()
    try:
        value = decode(raw)
    except ControlError:
        raise ControlError("corrupt") from None
    require(isinstance(value, kind), "corrupt")
    return value


def qt_core(context, **payload):
    # Qt6 Declarative is already required by the desktop. No virtual screen,
    # Wayland socket, Quickshell imports or extra JavaScript runtime.
    qml = shutil.which("qml6") or "/usr/lib/qt6/bin/qml"
    env = dict(os.environ, QML_XHR_ALLOW_FILE_READ="1", QT_FORCE_STDERR_LOGGING="1",
               QT_MESSAGE_PATTERN="%{message}", QML_DISABLE_DISK_CACHE="1",
               QT_LOGGING_RULES="qml.debug=true")
    # Qt's file reader can stop at the first available chunk of a pipe. Give
    # /dev/stdin a known size even for large process lists and desktop layouts.
    with os.fdopen(os.memfd_create("luna-control"), "w+", encoding="utf-8") as packet:
        json.dump(payload, packet, ensure_ascii=False, allow_nan=False)
        packet.seek(0)
        proc = subprocess.run([qml, "-a", "core", context.plugin / "Headless.qml"],
                              env=env, stdin=packet, text=True, capture_output=True, timeout=10)
    require(proc.returncode == 0 and proc.stderr.strip(), "unavailable", program="qml")
    result = decode(proc.stderr.strip().split("\n")[-1])
    require(isinstance(result, dict), "version")
    if "error" in result:
        code = result.pop("error")
        raise ControlError(code if code in MESSAGES else "failed", **result)
    return result


def offline(context, request):
    values = read_file(context.settings, dict)
    result = qt_core(context, values=values, request=request)
    updated = result.pop("next", None)
    if updated is not None and not request.get("preview") and result["changes"]:
        require(not context.session(), "conflict")
        require(same_json(values, read_file(context.settings, dict)), "conflict")
        write_json(context.settings, updated)
        require(same_json(updated, read_file(context.settings, dict)), "save")
    if updated is None or request.get("preview"):
        require(not context.session(), "conflict")
    return result


def flatten(changes):
    result = {}
    for key, value in changes.items():
        if key in ("resources", "inputSources", "windows", "selection"):
            require(isinstance(value, dict) and value)
            for field, item in value.items():
                name = f"{key}.{field}"
                require(name not in result, key=name)
                result[name] = item
        else:
            require(key not in result, key=key)
            result[key] = value
    return result


def config(context, action, args):
    key = args.get("key")
    request = {"scopes": sorted(context.scopes)}
    preview = args.get("preview", False)
    read = action in ("list", "get", "export")
    if read:
        request.update(read=True, key=key)
    elif action == "reset":
        request["reset"] = key
    else:
        changes = {key: args["value"]} if action == "set" else args["changes"]
        request["patch"] = flatten(changes)
        if "expected" in args:
            expected = {key: args["expected"]} if action == "set" else flatten(args["expected"])
            require(isinstance(expected, dict) and expected.keys() <= request["patch"].keys())
            request["expected"] = expected
    request["preview"] = preview
    with nullcontext() if read or preview else context.writing():
        live = bool(context.session())
        result = context.shell(**request) if live else offline(context, request)
    if read:
        require(isinstance(result.get("settings"), dict), "version")
        if action == "export":
            return {"schema": 1, "changes": {k: v["current"] for k, v in result["settings"].items()
                                            if "current" in v}}
        return {**result, "live": live}
    require(isinstance(result.get("changes"), dict), "version")
    return {**result, "saved": not preview, "applied": live and not preview,
            "state": "preview" if preview else "live" if live else "pending_session"}


def snapshot(context, action, args):
    directory = context.state / "snapshots"
    require(not directory.is_symlink(), "corrupt")
    context.session()
    if action == "list":
        return {"snapshots": sorted(p.stem for p in directory.glob("*.json") if not p.is_symlink())}
    name = args["name"]
    require(re.fullmatch(r"[A-Za-z0-9_-]{1,80}", name))
    path = directory / (name + ".json")
    require(not path.is_symlink())
    if action == "create":
        with context.writing():
            require(not path.exists(), "conflict")
            data = config(context, "export", {})
            write_json(path, data)
        return {"name": name, "count": len(data["changes"])}
    require(path.is_file(), "unknown")
    if action == "delete":
        with context.writing():
            path.unlink()
        return {"removed": name}
    saved = read_file(path, dict)
    require(same_json(saved.get("schema"), 1) and isinstance(saved.get("changes"), dict), "corrupt")
    return config(context, "apply", {"changes": saved["changes"],
                                      "preview": action == "diff" or args.get("preview", False)})
