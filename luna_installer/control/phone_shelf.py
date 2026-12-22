"""Transport for the phone's foreground shelf. Never pass user data on adb's command line."""
import json
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import tempfile
import time

from .catalog import ANDROID_PACKAGE
from .common import MESSAGES, ControlError, decode, require, run


def transfer(command, uri, mode, stream, env):
    result = subprocess.run([*command, "shell", "-T", "content", mode, "--uri", uri], env=env,
                            stdin=stream if mode == "write" else subprocess.DEVNULL,
                            stdout=stream if mode == "read" else subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=120)
    if b"SecurityException" in result.stderr or b"Permission Denial" in result.stderr:
        raise ControlError("permission")
    require(result.returncode == 0 and not result.stderr, "unavailable")


def execute(context, action, args):
    if action == "clipboardStatus":
        return context.shell(phoneShelf=action)
    if action == "syncClipboard":
        deadline = time.monotonic() + 7
        result = context.shell(phoneShelf=action, **args)
        while result.get("phase") == "starting":
            require(time.monotonic() < deadline, "timeout")
            time.sleep(0.15)
            result = context.shell(phoneShelf="clipboardStatus", pairing=True)
        require(result.get("enabled") is args["enabled"], "unavailable")
        return result
    args = args.copy()
    path = Path(args.pop("path")) if "path" in args else None
    size = 0
    if action == "import":
        require(path.is_file() and not path.is_symlink())
        size = path.stat().st_size
        args["filename"] = path.name
    if action == "export":
        require(not os.path.lexists(path), "conflict")
        require(path.parent.is_dir())
    if action == "save":
        require(("name" in args) == ("version" in args))
        require(args["kind"] not in ("notes", "tasks") or args.get("title", "").strip())
    serial = run(["adb", "get-serialno"], env=context.env)
    require(serial and serial != "unknown", "unavailable")
    command = ["adb", "-s", serial]
    uri = f"content://{ANDROID_PACKAGE}.shelf/control/{secrets.token_hex(16)}"
    header = json.dumps({"action": action, "arguments": args, "size": size}, ensure_ascii=False).encode()
    require(len(header) <= 4 * 1024 * 1024)
    with tempfile.TemporaryFile() as packet:
        packet.write(len(header).to_bytes(4, "big"))
        packet.write(header)
        if action == "import":
            with path.open("rb") as source:
                shutil.copyfileobj(source, packet)
            require(packet.tell() == len(header) + 4 + size, "conflict")
        packet.seek(0)
        transfer(command, uri, "write", packet, context.env)
    with tempfile.TemporaryFile() as response:
        context.session()
        transfer(command, uri, "read", response, context.env)
        response.seek(0)
        result = decode(response.readline())
        require(isinstance(result, dict), "version")
        if "error" in result:
            code = result["error"]
            raise ControlError(code if code in MESSAGES else "failed")
        if action == "export":
            require(result.get("version") == args["version"], "conflict")
            require(os.fstat(response.fileno()).st_size - response.tell() == result.get("size"), "failed")
            context.session()
            with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".shelf-") as staged:
                shutil.copyfileobj(response, staged)
                staged.flush()
                os.fsync(staged.fileno())
                try:
                    os.link(staged.name, path)
                except FileExistsError:
                    raise ControlError("conflict") from None
            result["path"] = str(path)
        return result
