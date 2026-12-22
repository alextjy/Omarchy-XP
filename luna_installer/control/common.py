"""Shared request validation, desktop session and process boundaries."""
from contextlib import contextmanager
import fcntl
import json
import os
from pathlib import Path
import subprocess
import tempfile

from .. import tr
from ..cua import query, session_environment


MESSAGES = {
    "invalid": "Invalid parameters or value.",
    "unknown": "Unknown setting or operation.",
    "permission": "This operation requires additional access.",
    "locked": "Run Luna from an unlocked Omarchy session.",
    "session": "An active, unambiguous XP session is required.",
    "version": "The desktop interface changed. Check the installation with omarchy-xp doctor.",
    "unavailable": "The requested service or dependency is unavailable.",
    "conflict": "The target changed or a rule conflicts. Read it again.",
    "corrupt": "The saved settings are invalid. Repair them before writing.",
    "save": "Could not save or verify the change.",
    "busy": "Another operation is in progress.",
    "timeout": "The request timed out. Check the current state before retrying.",
    "failed": "The operation failed. Check the current state and permissions.",
    "cancelled": "The request was cancelled.",
}


class ControlError(Exception):
    def __init__(self, code, **details):
        self.code = code
        self.details = details
        super().__init__(tr(MESSAGES[code]))

    def result(self):
        return {"error": {"code": self.code, "message": str(self), **self.details}}


def require(condition, code="invalid", **details):
    if not condition:
        raise ControlError(code, **details)


def same_json(left, right):
    """JSON booleans are distinct from numbers, including inside lists and objects."""
    if isinstance(left, bool) or isinstance(right, bool):
        return left is right
    if isinstance(left, dict):
        return (isinstance(right, dict) and left.keys() == right.keys()
                and all(same_json(value, right[key]) for key, value in left.items()))
    if isinstance(left, list):
        return (isinstance(right, list) and len(left) == len(right)
                and all(same_json(a, b) for a, b in zip(left, right)))
    return left == right


def decode(text):
    def reject(value):
        raise ValueError(value)

    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result or key in ("__proto__", "constructor", "prototype"):
                raise ValueError
            result[key] = value
        return result

    try:
        data = json.loads(text, object_pairs_hook=unique, parse_constant=reject)
        json.dumps(data, allow_nan=False, ensure_ascii=False).encode()
        return data
    except (ValueError, RecursionError, TypeError):
        raise ControlError("invalid") from None


def run(argv, *, env=None, data=None, seconds=10, codes=(0,)):
    try:
        result = subprocess.run(argv, input=data, stdin=subprocess.DEVNULL if data is None else None,
                                capture_output=True, text=True, errors="replace", env=env, timeout=seconds)
    except FileNotFoundError:
        raise ControlError("unavailable", program=Path(argv[0]).name) from None
    except subprocess.TimeoutExpired:
        raise ControlError("timeout") from None
    require(result.returncode in codes, "failed", program=Path(argv[0]).name, exit=result.returncode)
    return result.stdout.strip()


def native_call(program, name, args, *, job=None, env=None):
    packet = json.dumps({"version": 1, "action": name, "arguments": args, "job": job})
    response = run([program, "--control"], data=packet, seconds=3600, env=env)
    reply = decode(response)
    require(isinstance(reply, dict) and same_json(reply.get("version"), 1)
            and isinstance(reply.get("result"), dict), "version")
    data = reply["result"]
    if "error" in data:
        code = data.pop("error")
        raise ControlError(code if code in MESSAGES else "failed", **data)
    return data


class Context:
    def __init__(self, desktop, scopes, *, job=None):
        self.desktop = desktop
        self.job = job
        self.scopes = set(scopes)
        self.plugin = desktop.source / "alextjy.luna"
        self.config = Path(os.getenv("XDG_CONFIG_HOME") or desktop.home / ".config") / "omarchy"
        self.runtime = Path(os.getenv("XDG_RUNTIME_DIR") or f"/run/user/{os.getuid()}")
        self.settings = self.config / "luna-settings.json"
        self.state = Path(os.getenv("XDG_STATE_HOME") or desktop.home / ".local/state") / "omarchy/luna-control"
        self.env = None

    def allow(self, *required):
        missing = sorted(set(required) - self.scopes)
        require(not missing, "permission", scopes=missing)

    def session(self, required=False, *, any_theme=False):
        # Do not mistake a locked or temporarily unresponsive compositor
        # for an offline host. Use the same display selection as Computer Use.
        if not self.env:
            hinted = any(os.getenv(k) for k in ("WAYLAND_DISPLAY", "WAYLAND_SOCKET", "HYPRLAND_INSTANCE_SIGNATURE"))
            sockets = any(p.is_socket() for p in self.runtime.glob("wayland-*"))
            if not (hinted or sockets or any((self.runtime / "hypr").glob("*/.socket.sock"))):
                require(not required, "session")
                return None
            try:
                self.env = session_environment()
            except RuntimeError:
                raise ControlError("session") from None
        state = query(self.env, "hyprctl", "-j", "locked")
        require(isinstance(state, dict) and state.get("locked") is False, "locked")
        require(query(self.env, "omarchy-shell", "lock", "isLocked") is False, "locked")
        if any_theme:
            return self.env
        try:
            active = self.desktop.current_theme() == self.desktop.theme.name
        except OSError:
            raise ControlError("session") from None
        if not active:
            require(not required, "session")
            return None
        return self.env

    def shell(self, **request):
        env = self.session(True)
        data = {"version": 1, "instance": env["HYPRLAND_INSTANCE_SIGNATURE"], **request}
        # The shell consumes a temporary private request synchronously. Only
        # its random basename crosses argv, even for large rule sets.
        with tempfile.NamedTemporaryFile(dir=self.runtime, prefix="luna-request-", mode="w") as packet:
            json.dump(data, packet, ensure_ascii=False, allow_nan=False)
            packet.flush()
            result = query(env, "omarchy-shell", "alextjy.luna", "control", Path(packet.name).name)
        require(isinstance(result, dict), "version")
        if "error" in result:
            raise ControlError(result["error"] if result["error"] in MESSAGES else "failed",
                               **({"key": result["key"]} if "key" in result else {}))
        self.session(True)
        return result

    @contextmanager
    def writing(self):
        # Lock the directory rather than a replaceable JSON inode. Share the
        # installer lock when the session exists, including during upgrades.
        self.config.mkdir(mode=0o700, parents=True, exist_ok=True)
        handles = []
        try:
            handles.append(os.open(self.config, os.O_RDONLY | os.O_DIRECTORY))
            if self.runtime.is_dir():
                handles.append(os.open(self.runtime / "omarchy-luna-install.lock",
                                       os.O_NOFOLLOW | os.O_RDWR | os.O_CREAT, 0o600))
            for fd in handles:
                try:
                    fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
                except BlockingIOError:
                    raise ControlError("busy") from None
            yield
        finally:
            for fd in handles:
                os.close(fd)
