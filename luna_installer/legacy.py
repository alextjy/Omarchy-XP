"""Migrate the manual 1.2.0 installer, which saved XP as its own predecessor."""
import hashlib
import json
import os
from pathlib import Path
import re

from . import read_json, tr


# Fingerprints of the three distributed trees in the manual release. These
# cover relative file names and content, excluding empty directories. Never
# infer ownership from the names of files shipped by a newer release.
MANUAL_TREES = {
    "omarchy-xp": "560a2a70530a34d541b6a4a7e2ab12c86903f51bb865b1d4177090b4d12d6831",
    "alextjy.luna": "15e57aa3fdbd6f5a97891def3eee7f50e2255582de83547ff2898ad1d912fb19",
    "alextjy.luna-lock": "0b2e6c49633ace85c4292d3a91dd8548e8464c76f970a4903d88b88b124b1aff",
}


def manual_files(journal, original, root):
    prefix = journal.relative(root) + "/"
    files = {key.removeprefix(prefix): value for key, value in original.items()
             if key.startswith(prefix) and value != "dir"}
    fingerprint = hashlib.sha256(json.dumps(files, sort_keys=True).encode()).hexdigest()
    if fingerprint != MANUAL_TREES[root.name]:
        raise RuntimeError(tr("Unrecognized manual install or local edits in the original {0}", root.name))
    paths = {root / name for name in files}
    for name in files:
        paths.update(root / parent for parent in Path(name).parents)
    return paths


def adopt(journal, info, previous, desktop):
    if info.get("legacy_theme") == previous:
        return
    theme = desktop.theme
    if not re.fullmatch(r"[a-z0-9][a-z0-9._-]*", previous) or previous == theme.name:
        raise RuntimeError(tr("Supply the pre-Luna theme slug with --adopt-legacy."))
    stock = Path(os.environ["OMARCHY_PATH"])
    if not any((directory / previous).is_dir() for directory in (stock / "themes", theme.parent)):
        raise RuntimeError(tr("Cannot restore missing theme {0}", previous))
    if (info.get("theme") != theme.name or (theme / ".git").exists()
            or not read_json(journal.shell).get(desktop.plugin.name, {}).get("layoutVersion")):
        raise RuntimeError(tr("Expected an existing installation over a manual Luna desktop."))

    original = info["original"]
    owned = set()
    for directory in (theme, desktop.plugin, desktop.lock):
        owned.update(manual_files(journal, original, directory))
    for target, source in ((desktop.hook, theme / "luna-bar"), (desktop.toggle, desktop.plugin / "luna.lua")):
        if original.get(journal.relative(target)) == original[journal.relative(source)]:
            owned.add(target)

    frame = journal.state / "luna-frame"
    pointer = frame / "current"
    old_pointer = journal.backup / journal.relative(pointer)
    if old_pointer.is_file():
        library = old_pointer.read_text().strip()
        if re.fullmatch(r"luna-[\d.]+-[a-f0-9]+\.so", library):
            owned.update((frame, pointer, frame / library))
    owned.add(desktop.reminder)
    for path in owned:
        name = journal.relative(path)
        if name in original:
            before = original.pop(name)
            info["changes"].setdefault(name, before)
    saved_background = desktop.reminder.with_name(previous)
    background = saved_background.read_text().strip() if saved_background.is_file() else ""
    info.update(theme=previous, legacy_theme=previous, background=background, lock=False)
