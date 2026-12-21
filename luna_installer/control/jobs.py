"""On-demand workers. A private, inherited file lock distinguishes a lost worker from a running one."""
import fcntl
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import time
import uuid

from .. import write_json
from .catalog import OPERATIONS
from .common import ControlError, decode, require
from .preferences import read_file


def running(path):
    try:
        with path.with_suffix(".lock").open("r") as handle:
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        return True
    except FileNotFoundError:
        pass
    return False


def status(context, path):
    row = read_file(path, dict)
    action = row.get("action")
    require(action in OPERATIONS and OPERATIONS[action].background, "unknown")
    context.allow(*OPERATIONS[action].scopes)
    if row["state"] == "running" and running(path):
        if path.with_suffix(".cancel").exists():
            row["state"] = "cancelling"
        progress = read_file(path.with_suffix(".progress"), dict)
        if progress:
            row["progress"] = progress
        if row["state"] == "running" and path.with_suffix(".pause").exists():
            row["state"] = "paused" if progress.get("paused") else "pausing"
    elif row["state"] == "running":
        row = read_file(path, dict)
        if row.get("state") == "running":
            row["state"] = "interrupted"
    return row


def decide_offer(context, action, args):
    require(re.fullmatch("[0-9a-f]{32}", args["id"]))
    path = context.state / "jobs" / (args["id"] + ".json")
    row = status(context, path)
    require(row["action"] == "localsend.receive" and row["state"] == "running"
            and row.get("progress", {}).get("offer") == args["offer"], "conflict")
    decision = path.with_suffix(".accept")
    require(not decision.exists(), "conflict")
    if "destination" in args:
        target = Path(args["destination"])
        require(target.is_dir() and target.resolve() == target)
    write_json(decision, {**args, "decision": action})
    return {"requested": args["offer"]}


def jobs(context, verb, args):
    directory = context.state / "jobs"
    require(not directory.is_symlink(), "corrupt")
    if verb == "list":
        rows = []
        for path in directory.glob("*.json"):
            try:
                row = status(context, path)
                rows.append({k: v for k, v in row.items() if k not in ("result", "progress")})
            except ControlError:
                continue
        return {"jobs": sorted(rows, key=lambda row: row["started"])}
    if verb == "start":
        action = args["action"]
        require(action in OPERATIONS and OPERATIONS[action].background)
        spec = OPERATIONS[action]
        context.allow(*spec.scopes)
        spec.check(args["arguments"])
        require(args["arguments"].get("confirm", True) is True, "permission")
        directory.mkdir(mode=0o700, parents=True, exist_ok=True)
        path = directory / (uuid.uuid4().hex + ".json")
        row = {"id": path.stem, "action": action, "state": "running", "started": time.time()}
        with path.with_suffix(".lock").open("x") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            write_json(path, row)
            proc = subprocess.Popen([sys.executable, "-B", "-m", "luna_installer.control.jobs", str(path)],
                                    cwd=context.desktop.source, pass_fds=(lock.fileno(),), start_new_session=True,
                                    stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            proc.stdin.write(json.dumps(args).encode())
            proc.stdin.close()
        return row
    require(re.fullmatch("[0-9a-f]{32}", args["id"]))
    path = directory / (args["id"] + ".json")
    row = status(context, path)
    if verb == "delete":
        require(not running(path), "busy")
        for suffix in (".json", ".cancel", ".lock", ".accept", ".progress", ".pause"):
            path.with_suffix(suffix).unlink(missing_ok=True)
        return {"removed": row["id"]}
    if verb in ("pause", "resume"):
        require(row["action"].startswith("archive."), "invalid")
        require(row["state"] in ("running", "pausing", "paused"), "conflict")
        marker = path.with_suffix(".pause")
        if verb == "pause":
            marker.touch(mode=0o600)
        else:
            marker.unlink(missing_ok=True)
        return status(context, path)
    if verb == "cancel" and row["state"] in ("running", "pausing", "paused"):
        path.with_suffix(".cancel").touch(mode=0o600)
        path.with_suffix(".pause").unlink(missing_ok=True)
        row["state"] = "cancelling"
    return row


def supervise(path):
    request = sys.stdin.buffer.read()
    row = read_file(path, dict)
    # The child gets exactly this operation's grants, even when the client
    # also has permission to use other tools. Secrets only cross pipes.
    child = subprocess.Popen([sys.executable, "-B", "-m", "luna_installer.control.jobs", "--worker", path.stem],
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE, start_new_session=True)
    try:
        while True:
            try:
                output, _ = child.communicate(request, timeout=0.25)
                row["result"] = decode(output)
                row["state"] = "failed" if "error" in row["result"] else "completed"
                break
            except subprocess.TimeoutExpired:
                request = None
                if path.with_suffix(".cancel").exists():
                    os.killpg(child.pid, signal.SIGTERM)
                    try:
                        child.communicate(timeout=5)
                    except subprocess.TimeoutExpired:
                        os.killpg(child.pid, signal.SIGKILL)
                        child.wait()
                    row["state"] = "cancelled"
                    break
    except (ControlError, OSError):
        row["state"] = "interrupted"
    for suffix in (".cancel", ".accept", ".progress", ".pause"):
        path.with_suffix(suffix).unlink(missing_ok=True)
    row["finished"] = time.time()
    write_json(path, row)


if __name__ == "__main__":
    if len(sys.argv) == 2:
        supervise(Path(sys.argv[1]))
    elif len(sys.argv) == 3 and sys.argv[1] == "--worker":
        from ..desktop import Desktop
        from . import call
        request = decode(sys.stdin.buffer.read())
        action = request["action"]
        require(OPERATIONS[action].background)
        desktop = Desktop(Path.cwd(), Path.home())
        print(json.dumps(call(desktop, OPERATIONS[action].scopes, action, request["arguments"], job=sys.argv[2])))
