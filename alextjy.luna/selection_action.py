"""Run one explicitly chosen Luna selection filter. Only its ID crosses argv."""
from contextlib import contextmanager, suppress
import json
import os
from pathlib import Path
import re
import signal
import stat
import subprocess
import sys

from selection import MAX_BYTES, read_text


@contextmanager
def checked_file(path, kind, *, directory=None):
    fd = os.open(path, os.O_PATH | os.O_NOFOLLOW, dir_fd=directory)
    try:
        info = os.fstat(fd)
        if not kind(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o022:
            raise PermissionError
        yield fd
    finally:
        os.close(fd)


def run(name, data, timeout=3):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,31}", name):
        return {"error": "invalid"}
    if len(data) > MAX_BYTES or b"\0" in data or not data.decode("utf-8").strip():
        return {"error": "invalid"}
    config = Path(os.getenv("XDG_CONFIG_HOME") or Path.home() / ".config")
    folder = config / "omarchy/luna-actions"
    # Pin the checked executable across renames. A seekable, anonymous stdin
    # also lets a filter write a full response before it reads any input.
    with checked_file(folder, stat.S_ISDIR) as directory, \
            checked_file(name, stat.S_ISREG, directory=directory) as executable, \
            os.fdopen(os.memfd_create("luna-selection"), "w+b") as source:
        source.write(data)
        source.seek(0)
        with subprocess.Popen([f"/proc/self/fd/{executable}"], pass_fds=(executable,), stdin=source,
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, start_new_session=True) as process:
            try:
                text = read_text(process, timeout)
                return {"text": text} if text else {"error": "failed"}
            except subprocess.TimeoutExpired:
                return {"error": "timeout"}
            finally:
                # Include children that keep stdout open or outlive their parent.
                with suppress(ProcessLookupError):
                    os.killpg(process.pid, signal.SIGKILL)


def cancel(signum, frame):
    raise SystemExit(1)


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, cancel)
    try:
        result = run(sys.argv[1], sys.stdin.buffer.read(MAX_BYTES + 1))
    except OSError:
        result = {"error": "unavailable"}
    except (ValueError, IndexError):
        result = {"error": "invalid"}
    print(json.dumps(result))
