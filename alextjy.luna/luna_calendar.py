"""Omarchy clock helper. Addresses arrive on stdin, never in the process list."""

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


def save_url(url):
    from holiday_feeds import atomic_write, cache_lock, cache_path, checked_url

    path = subscription_path()
    if path.is_symlink():
        raise OSError("link")
    previous = path.read_text().strip() if path.exists() else ""
    if url:
        checked_url(url)
        path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        atomic_write(path, url + "\n")
    else:
        path.unlink(missing_ok=True)
    if previous and previous != url:
        old = cache_path(previous)
        if old.parent.exists():
            with cache_lock(old.parent):
                old.unlink(missing_ok=True)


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

    from holiday_feeds import holidays
    first = date.fromisoformat(request["start"])
    for report in holidays(codes, language, request.get("url"), first, subscription_path()):
        publish(report)


if __name__ == "__main__":
    try:
        main(json.loads(sys.stdin.readline()))
    except (OSError, AttributeError, IndexError, KeyError, ValueError, OverflowError, TypeError):
        # Do not propagate response bodies or subscription tokens to shell logs.
        sys.exit(1)
