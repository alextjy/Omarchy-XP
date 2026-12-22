"""Read a single Wayland text selection for the Luna toolbar."""
import json
import os
from pathlib import Path
import re
import select
import subprocess
import sys
import time
from urllib.parse import quote, urlsplit

from input_context import TERMINAL


MAX_BYTES = 64 * 1024
LABEL = r"(?!-)[a-zA-Z0-9-]{1,63}(?<!-)"
DOMAIN = rf"(?:{LABEL}\.)+[a-zA-Z]{{2,63}}"
EMAIL = re.compile(r"[a-zA-Z0-9.!#$%&'*+/=?^_{|}~-]{1,64}@" + DOMAIN)


def read_text(process, timeout):
    """Bound both the producer's runtime and its UTF-8 output, including a stalled stream."""
    deadline = time.monotonic() + timeout
    data = bytearray()
    while len(data) <= MAX_BYTES:
        remaining = deadline - time.monotonic()
        if remaining <= 0 or not select.select([process.stdout], [], [], remaining)[0]:
            raise subprocess.TimeoutExpired(process.args, timeout)
        chunk = os.read(process.stdout.fileno(), MAX_BYTES + 1 - len(data))
        if not chunk:
            if process.wait(timeout=deadline - time.monotonic()) or b"\0" in data:
                return ""
            try:
                return data.decode("utf-8")
            except UnicodeDecodeError:
                return ""
        data.extend(chunk)
    return ""


def read_primary():
    with subprocess.Popen(["wl-paste", "--primary", "--no-newline", "--type", "text"],
                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as process:
        try:
            return read_text(process, 1)
        except subprocess.TimeoutExpired:
            return ""
        finally:
            if process.poll() is None:
                process.kill()


def destination(text):
    """Offer one explicit destination. File paths open their directory, never the file."""
    value = text.strip()
    if not value or len(value) > 2048 or any(ord(char) < 32 for char in value):
        return {}
    if value.startswith(("/", "~/")) and not value.startswith("//"):
        try:
            path = Path(value).expanduser()
            if path.is_dir():
                return {"folder": str(path)}
            if path.is_file():
                return {"folder": str(path.parent)}
        except (OSError, RuntimeError):
            # A failed path lookup must still allow copying the selected text.
            pass
        return {}
    if EMAIL.fullmatch(value):
        return {"mail": "mailto:" + quote(value, safe="@+.-_")}
    if "\\" in value or any(char.isspace() for char in value):
        return {}
    explicit = value.lower().startswith(("https://", "http://"))
    link = value if explicit else "https://" + value
    try:
        address = urlsplit(link)
        host = address.hostname
        if not host or address.username is not None or address.port == 0:
            return {}
        if not explicit and not re.fullmatch(DOMAIN, host):
            return {}
        if not re.fullmatch(r"[\w.:-]+", host):
            return {}
    except ValueError:
        return {}
    return {"link": link}


def focused_field(pid):
    """Use the focused application's accessibility states when there is no Wayland text input."""
    if pid <= 0:
        return ""
    try:
        import gi
        gi.require_version("Atspi", "2.0")
        from gi.repository import Atspi, GLib
    except (ImportError, ValueError):
        return ""
    try:
        deadline = time.monotonic() + 0.15
        if Atspi.init() not in (0, 1):
            return ""
        Atspi.set_timeout(40, 80)
        desktop = Atspi.get_desktop(0)
        if not desktop:
            return ""
        for index in range(min(desktop.get_child_count(), 128)):
            if time.monotonic() >= deadline:
                break
            app = desktop.get_child_at_index(index)
            if not app or app.get_process_id() != pid:
                continue
            nodes = [app]
            for node in nodes:
                if time.monotonic() >= deadline:
                    break
                state = node.get_state_set()
                if state.contains(Atspi.StateType.FOCUSED):
                    if node.get_role() == Atspi.Role.PASSWORD_TEXT:
                        return "password"
                    return "edit" if state.contains(Atspi.StateType.EDITABLE) else ""
                if node != app and not state.contains(Atspi.StateType.SHOWING):
                    continue
                for child_index in range(min(node.get_child_count(), 128 - len(nodes))):
                    child = node.get_child_at_index(child_index)
                    if child:
                        nodes.append(child)
            break
    except (GLib.Error, AttributeError):
        pass
    return ""


def inspect(request):
    terminal = request["terminal"] or bool(TERMINAL.fullmatch(request["app"]))
    field = "" if terminal else focused_field(request["pid"])
    if field == "password":
        return {}
    text = read_primary() if request["selection"] else ""
    if request["selection"] and not text.strip():
        return {}
    return {"text": text, "terminal": terminal,
            "editable": not terminal and (request["field"] or field == "edit"),
            **destination(text)}


if __name__ == "__main__":
    try:
        result = inspect(json.loads(sys.stdin.readline()))
    except (OSError, ValueError, subprocess.TimeoutExpired):
        result = {}
    print(json.dumps(result, ensure_ascii=False))
