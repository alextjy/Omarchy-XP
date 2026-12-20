"""Map Omarchy widgets to the Luna taskbar and merge user edits on exit."""
import copy
import json
from pathlib import Path
import sys

PLUGIN = "alextjy.luna"
SECTIONS = ("left", "centerBegin", "center", "centerEnd", "right", "tray")
FIXED = {PLUGIN, "jrmmhm.pocket", "omarchy.menu", "omarchy.active-window",
         "omarchy.workspaces", "omarchy.tray", "omarchy.bluetooth", "omarchy.audio",
         "omarchy.network", "omarchy.power", "omarchy.clock", "omarchy.system-update"}


def widgets(bar):
    layout = (bar or {}).get("layout", {})
    for section in SECTIONS:
        for item in layout.get(section, []):
            if isinstance(item, str):
                item = {"id": item}
            if isinstance(item, dict) and isinstance(item.get("id"), str) and item["id"]:
                yield section, item


def by_id(bar):
    # Some plugins allow multiple instances with independent settings.
    rows = {}
    for section, item in widgets(bar):
        rows.setdefault(item["id"], []).append((section, item))
    return rows


def merge_edits(original, applied, current):
    """Apply only changes made since Luna staged its layout."""
    if applied == current:
        return original
    result = copy.deepcopy(original or {})
    for key in (applied.keys() | current.keys()) - {"layout"}:
        if current.get(key) != applied.get(key):
            if key in current:
                result[key] = current[key]
            else:
                result.pop(key, None)
    before, after = by_id(applied), by_id(current)
    # Restoring a user-readded stock indicator should not create a second copy.
    indicator = "omarchy.system-update"
    if indicator in after and indicator not in before:
        before[indicator] = by_id(original).get(indicator, [])
    layout = result.setdefault("layout", {})
    seen = {}
    for section in SECTIONS:
        if section not in layout:
            continue
        updated = []
        for entry in layout[section]:
            item = {"id": entry} if isinstance(entry, str) else entry
            name = item["id"]
            index = seen.get(name, 0)
            seen[name] = index + 1
            if index >= len(before.get(name, [])):
                updated.append(entry)
                continue
            if index >= len(after.get(name, [])):
                continue
            old, new = before[name][index][1], after[name][index][1]
            if new == old:
                updated.append(entry)
            else:
                merged = dict(item)
                for key in old.keys() | new.keys():
                    if key not in new:
                        merged.pop(key, None)
                    elif old.get(key) != new[key]:
                        merged[key] = new[key]
                updated.append(merged)
        layout[section] = updated
    for name, entries in after.items():
        if name != PLUGIN:
            for section, item in entries[len(before.get(name, [])):]:
                layout.setdefault(section, []).append(item)
    return result


def activate(config, clock_format):
    saved = config.setdefault(PLUGIN, {
        "bar": config.get("bar"), "visibility": config.get("dock", {}).get("visibility"),
        "hadDock": "dock" in config,
    })
    if saved.get("layoutVersion") == 4:
        return
    if saved.get("layoutVersion") == 3:
        # Retire the previous layout's stock poller without re-staging the
        # bar. Preserve edits to that widget and the user's original layout.
        current = config.get("bar", {}).get("layout", {}).get("tray", [])
        applied = saved.get("applied", {}).get("layout", {}).get("tray", [])
        for item in list(applied):
            name = item if isinstance(item, str) else item.get("id")
            if name == "omarchy.system-update" and item in current:
                current.remove(item)
                if current is not applied:
                    applied.remove(item)
        saved["layoutVersion"] = 4
        return
    # During an upgrade the active layout has the latest plugin settings,
    # including widgets added since the pre-Luna layout was saved.
    current = config.get("bar", {})
    rows = [item for section, item in widgets(current)]
    lookup = {item["id"]: item for item in rows}
    if saved.get("layoutVersion"):
        original = by_id(saved.get("bar"))
        # An old Pocket can have a member in its saved layout but no slot
        # on the active bar. Recover only those explicitly grouped entries.
        members = lookup.get("jrmmhm.pocket", {}).get("members", "")
        if isinstance(members, str):
            members = members.split(",")
        if not isinstance(members, list):
            members = []
        for name in (member.strip() for member in members if isinstance(member, str)):
            if name in original and name not in lookup and name not in FIXED:
                rows.extend(item for section, item in original[name])
                lookup[name] = original[name][0][1]
        for section, item in widgets(current):
            if item["id"] not in FIXED and item["id"] not in original:
                if not saved.get("bar"):
                    saved["bar"] = {}
                saved["bar"].setdefault("layout", {}).setdefault(section, []).append(item)

    def widget(name):
        return lookup.get(name, {"id": name})

    right = [{"id": PLUGIN, "tray": True}, widget("omarchy.tray")]
    if "omarchy.bluetooth" in lookup:
        right.append(widget("omarchy.bluetooth"))
    right.extend([widget("omarchy.audio"), widget("omarchy.network"),
                  dict(widget("omarchy.power"), showPercentage=False),
                  {"id": "omarchy.clock", "format": clock_format, "formatAlt": "yyyy-MM-dd HH:mm"}])
    # Pocket is a wrapper around adjacent widgets. Its members already have
    # slots of their own and stay usable inside the native tray drawer.
    bar = {
        "position": "bottom", "background": "opaque",
        "layout": {
            "left": [{"id": PLUGIN, "taskbar": True}],
            "centerBegin": [], "center": [], "centerEnd": [],
            "tray": [item for item in rows if item["id"] not in FIXED],
            "right": right,
        }
    }
    saved.update(layoutVersion=4, applied=bar)
    config["bar"] = bar
    config.setdefault("dock", {})["visibility"] = "off"


def deactivate(config):
    saved = config.pop(PLUGIN, None)
    if not saved:
        return
    bar = saved.get("bar")
    if "applied" in saved:
        bar = merge_edits(bar, saved["applied"], config.get("bar", {}))
    if bar is None:
        config.pop("bar", None)
    else:
        config["bar"] = bar
    dock = config.get("dock", {})
    if dock.get("visibility") == "off":
        if saved.get("visibility") is None:
            dock.pop("visibility")
        else:
            dock["visibility"] = saved["visibility"]
    if not dock and not saved.get("hadDock"):
        config.pop("dock", None)


if __name__ == "__main__":
    from luna_i18n import tr

    if len(sys.argv) < 3 or (sys.argv[2] == "on" and len(sys.argv) < 4):
        sys.exit(tr("Usage: layout.py shell.json on|off [format]"))
    shell = json.loads(Path(sys.argv[1]).read_text())
    if sys.argv[2] == "on":
        activate(shell, sys.argv[3])
    elif sys.argv[2] == "off":
        deactivate(shell)
    else:
        sys.exit(tr("Usage: layout.py shell.json on|off [format]"))
    print(json.dumps(shell, ensure_ascii=False))
