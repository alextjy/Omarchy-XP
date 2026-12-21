"""Omarchy display language for the installer, hooks and desktop helpers."""
import json
import os
from pathlib import Path
import re
import sys


def language():
    config = Path(os.getenv("XDG_CONFIG_HOME") or Path.home() / ".config")
    path = Path(os.getenv("OMARCHY_LANGUAGE_FILE") or config / "omarchy/language")
    try:
        code = path.read_text(encoding="utf-8").strip()
    except (OSError, UnicodeError):
        return "en"
    match = re.fullmatch(r"([a-z]{2,3})(?:[-_]Latn)?(?:[-_]([a-z]{2}|[0-9]{3}))?(?:\.utf-?8)?",
                         code, re.I | re.ASCII)
    if not match:
        return "en"
    base, region = match.groups()
    if base.lower() == "es":
        return "es-MX"
    return base.lower() + ("-" + region.upper() if region else "")


def load_catalog(code):
    if code == "en":
        return {}
    root = Path(__file__).resolve().parent / "i18n" / "cli"
    messages = {}
    for locale in dict.fromkeys((code.partition("-")[0], code)):
        try:
            data = json.loads((root / (locale + ".json")).read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        if isinstance(data, dict):
            messages.update(data)
    return messages


# The installed copy can disappear while it is printing its own uninstall result.
current_language = language()
messages = load_catalog(current_language)


def refresh_language():
    """Refresh a long-running helper's catalog on demand between requests."""
    global current_language, messages
    code = language()
    if code != current_language:
        messages = load_catalog(code)
        current_language = code


def tr(message, *args):
    translated = messages.get(message)
    if not isinstance(translated, str) or not translated.strip():
        translated = message
    if not args:
        return translated
    try:
        return translated.format(*args)
    except (IndexError, KeyError, ValueError):
        return message.format(*args)


def plugin_description(plugin_id, description):
    # The registry displays static text, while Package Manager can be
    # reopened in another language between installations.
    if plugin_id == "alextjy.luna":
        return tr("Windows XP Start menu, taskbar, file manager, pointers, Smart ABC and Luna window frames for Omarchy")
    if plugin_id == "alextjy.luna-lock":
        return tr("Luna welcome screen for the Omarchy session lock")
    return description


def localize_manifest(data):
    if data["id"] not in ("alextjy.luna", "alextjy.luna-lock"):
        return data
    data["description"] = plugin_description(data["id"], data.get("description", ""))
    if data["id"] == "alextjy.luna-lock":
        data["name"] = tr("Luna Lock")
    else:
        widget = data["barWidget"]
        widget["description"] = tr(widget["description"])
    return data


if __name__ == "__main__":
    if sys.argv[1:] == ["--manifest"]:
        json.dump(localize_manifest(json.load(sys.stdin)), sys.stdout, ensure_ascii=False, indent=2)
        print()
    else:
        print(tr(*sys.argv[1:]))
