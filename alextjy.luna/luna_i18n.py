"""Omarchy display language for the installer, hooks and desktop helpers."""
import json
import os
from pathlib import Path
import sys


def language():
    config = Path(os.getenv("XDG_CONFIG_HOME") or Path.home() / ".config")
    path = Path(os.getenv("OMARCHY_LANGUAGE_FILE") or config / "omarchy/language")
    try:
        code = path.read_text(encoding="utf-8").strip()
    except (OSError, UnicodeError):
        return "en"
    return code if code in ("zh-CN", "zh-TW") else "en"


def load_catalog(code):
    if code == "en":
        return {}
    path = Path(__file__).resolve().parent / "i18n" / "cli" / (code + ".json")
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}
    return data if isinstance(data, dict) else {}


# The installed copy can disappear while it is printing its own uninstall result.
messages = load_catalog(language())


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
