"""Omarchy clock helper. Addresses arrive on stdin, never in the process list."""

from contextlib import nullcontext, suppress
import ctypes
from datetime import date
import json
import os
from pathlib import Path
import re
import sys


def country_names(codes, language):
    # Arch's system ICU exports versioned C symbols. Use its CLDR names in
    # the selected Omarchy language, including regions without a Qt locale.
    path = Path("/usr/lib/libicuuc.so").resolve()
    version = path.name.split(".so.")[1].split(".")[0]
    library = ctypes.CDLL(str(path))
    country = getattr(library, "uloc_getDisplayCountry_" + version)
    country.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_void_p, ctypes.c_int,
                        ctypes.POINTER(ctypes.c_int)]
    names = {}
    buffer = ctypes.create_string_buffer(512)
    for code in codes:
        status = ctypes.c_int()
        length = country(("und_" + code).encode(), language.encode(), buffer, 256, status)
        if status.value <= 0 and length > 0:
            names[code] = buffer.raw[:length * 2].decode("utf-16")
    return names


def subscription_path():
    folder = Path(os.getenv("XDG_CONFIG_HOME") or Path.home() / ".config") / "omarchy"
    return folder / "luna-calendar.url"


def current_url(path):
    if path.is_symlink():
        raise OSError("link")
    return path.read_text().strip() if path.exists() else ""


def finish_replacement(pending, current):
    """Under the cache lock, the published address decides which cache to keep."""
    from holiday_feeds import cache_path

    if not pending.exists():
        return
    if pending.is_symlink():
        raise OSError("link")
    name = pending.read_bytes()
    if not re.fullmatch(rb"[0-9a-f]{64}\.json", name):
        raise OSError("invalid calendar cache record")
    old = pending.with_name(name.decode("ascii"))
    if not current or old != cache_path(current):
        old.unlink(missing_ok=True)
    pending.unlink()


def save_url(url):
    from holiday_feeds import cache_directory, cache_lock, cache_path, checked_url
    from luna_state import atomic_write

    path = subscription_path()
    if url:
        checked_url(url)
        path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    directory = cache_directory()
    with cache_lock(directory) if directory.exists() else nullcontext():
        previous = current_url(path)
        pending = directory / "retiring"
        finish_replacement(pending, previous)
        if not url:
            if previous:
                cache_path(previous).unlink(missing_ok=True)
            path.unlink(missing_ok=True)
            return
        old = cache_path(previous) if previous and previous != url else None
        if old and old.exists():
            # The previous address may contain a token. Persist only the cache filename.
            atomic_write(pending, old.name)
        atomic_write(path, url + "\n")
        try:
            finish_replacement(pending, url)
        except OSError:
            if old and old.exists() and current_url(path) == url:
                atomic_write(path, previous + "\n")
            raise


def publish(data):
    print(json.dumps(data, ensure_ascii=False), flush=True)


def main(request):
    if "saveUrl" in request:
        save_url(request["saveUrl"])
        return
    language = request.get("language", "en")
    codes = [code for code in request["countries"] if re.fullmatch("[A-Z]{2}", code)]
    if request.get("picker"):
        publish({"names": country_names(codes, language)})
        return

    from holiday_feeds import cache_directory, cache_lock, holidays
    pending = cache_directory() / "retiring"
    if pending.exists():
        # Read-only caches can still supply events. Retry cleanup on the next visit.
        with suppress(OSError), cache_lock(pending.parent):
            finish_replacement(pending, current_url(subscription_path()))
    first = date.fromisoformat(request["start"])
    for report in holidays(codes, language, request.get("url"), first, subscription_path()):
        publish(report)


if __name__ == "__main__":
    try:
        main(json.loads(sys.stdin.readline()))
    except (OSError, AttributeError, IndexError, KeyError, ValueError, OverflowError, TypeError):
        # Do not propagate response bodies or subscription tokens to shell logs.
        sys.exit(1)
