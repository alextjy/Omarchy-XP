"""Map Omarchy widgets to the Luna taskbar and merge user edits on exit."""
from collections import Counter
import copy
import json
from pathlib import Path
import sys

PLUGIN = "alextjy.luna"
SECTIONS = ("left", "centerBegin", "center", "centerEnd", "right", "tray")
STATUS = ("omarchy.tray", "omarchy.bluetooth", "omarchy.audio", "omarchy.network", "omarchy.power")
FIXED = {PLUGIN, "jrmmhm.pocket", "omarchy.menu", "omarchy.active-window",
         "omarchy.workspaces", *STATUS, "omarchy.clock", "omarchy.system-update"}


def widgets(bar):
    layout = (bar or {}).get("layout", {})
    for section in SECTIONS:
        for index, item in enumerate(layout.get(section, [])):
            if isinstance(item, str):
                item = {"id": item}
            if isinstance(item, dict) and isinstance(item.get("id"), str) and item["id"]:
                yield (section, index), item


def by_id(bar):
    rows = {}
    for slot, item in widgets(bar):
        rows.setdefault(item["id"], {})[slot] = item
    return rows


def json_key(value):
    # Like BarModel.entryJson, ignore object key order and distinguish false from 0.
    return json.dumps(value, sort_keys=True)


def index_settings(rows):
    exact, unique = {}, {}
    for slot, item in rows.items():
        settings = frozenset((key, json_key(value)) for key, value in item.items() if key != "id")
        exact.setdefault(settings, []).append(slot)
        for field in settings:
            unique[field] = None if field in unique else slot
    return exact, unique


def match_instances(before, after):
    """Map slots of one plugin. Omarchy's widgetKey only lives in Bar.qml."""
    if not before or not after:
        return {}
    if len(before) == len(after) == 1:
        return dict(zip(before, after))

    old, old_fields = index_settings(before)
    new, new_fields = index_settings(after)
    matches = {}
    for settings in old.keys() & new.keys():
        if len(old[settings]) == len(new[settings]):
            matches.update(zip(old[settings], new[settings]))

    # A retained setting must be unique on both sides. Conflicting clues
    # leave the complete current entries in their current sections.
    pairs = {(old_fields[key], new_fields[key]) for key in old_fields.keys() & new_fields.keys()
             if old_fields[key] is not None and new_fields[key] is not None}
    sources = Counter(source for source, _ in pairs)
    targets = Counter(target for _, target in pairs)
    for source, target in pairs:
        if sources[source] == targets[target] == 1:
            matches[source] = target
    return matches


def merge_settings(base, before, after, skip=None):
    merged = dict(base)
    for key in before.keys() | after.keys():
        if key == skip:
            continue
        if key not in after:
            merged.pop(key, None)
        elif key not in before or json_key(before[key]) != json_key(after[key]):
            merged[key] = after[key]
    return merged


def merge_edits(original, applied, current):
    """Restore original slots, carrying over user settings and additions."""
    result = merge_settings(copy.deepcopy(original or {}), applied, current, skip="layout")
    saved, staged, live = by_id(original), by_id(applied), by_id(current)
    changes, additions = {}, {}

    # Only Luna's controls have theme-owned settings to undo. Consume the
    # visible copies first, leaving any hidden originals in their slots.
    for name in FIXED & staged.keys():
        slots = saved.get(name, {})
        before = staged[name]
        after = live.get(name, {})
        if name in STATUS and len(before) == 1 and slots:
            # activate's lookup takes the last copy, including for power
            # where Luna may have overridden the only differing setting.
            sources = {next(iter(before)): next(reversed(slots))}
        else:
            sources = match_instances(before, slots)

        matches = match_instances(before, after)
        for slot, old in before.items():
            home = sources.get(slot)
            base = slots.pop(home, {"id": name})
            if slot not in matches:
                if home is not None:
                    changes[home] = None
                continue
            target = matches[slot]
            merged = merge_settings(base, old, after.pop(target))
            if home is not None:
                changes[home] = merged
            elif name != PLUGIN and len(merged) > 1:
                additions[target] = merged

    # Luna only moves third-party entries. Their complete current settings
    # belong to the user, including edits already present at upgrade time.
    for name in staged.keys() | live.keys():
        slots = saved.get(name, {})
        after = live.get(name, {})
        matches = match_instances(slots, after)
        if name not in FIXED:
            changes.update(dict.fromkeys(slots.keys() - matches.keys()))
        for home, target in matches.items():
            entry = after.pop(target)
            # Re-adding a hidden control only supplies its explicit settings.
            changes[home] = slots[home] | entry if name in FIXED else entry
        if name != PLUGIN:
            for section, index in after:
                additions[section, index] = current["layout"][section][index]

    layout = result.get("layout", {})
    for (section, index), item in sorted(changes.items(), reverse=True):
        if item is None:
            del layout[section][index]
        elif isinstance(layout[section][index], dict) or len(item) > 1:
            layout[section][index] = item
    for (section, _), item in sorted(additions.items()):
        result.setdefault("layout", {}).setdefault(section, []).append(item)
    return result if result or original is not None else None


def retire_indicators(applied, current):
    """Retire only stock pollers still present with their staged settings."""
    def indicators(bar):
        for (section, index), item in widgets(bar):
            if section == "tray" and item["id"] == "omarchy.system-update":
                yield index, json_key(item)

    # v3 could share the entire bar or individual lists with its snapshot.
    current = copy.deepcopy(current)
    for index, key in reversed(list(indicators(applied))):
        for target, value in indicators(current):
            if key == value:
                del applied["layout"]["tray"][index], current["layout"]["tray"][target]
                break
    return current


def pocket_layout(saved, current):
    """Recover the same widgets on a direct exit and on migration to v4."""
    current = copy.deepcopy(current)
    lookup = {item["id"]: item for _, item in widgets(current)}
    original = by_id(saved.get("bar"))
    # A grouped member can have a saved slot but no slot on the active bar.
    members = lookup.get("jrmmhm.pocket", {}).get("members", "")
    if isinstance(members, str):
        members = members.split(",")
    if isinstance(members, list):
        for name in (member.strip() for member in members if isinstance(member, str)):
            if name in original and name not in lookup and name not in FIXED:
                current.setdefault("layout", {}).setdefault("tray", []).extend(original.pop(name).values())
    # Without an applied snapshot, only third-party settings are attributable.
    restored = merge_edits(saved.get("bar"), saved.get("applied", current), current)
    return current, restored


def activate(config, clock_format):
    saved = config.setdefault(PLUGIN, {
        "bar": config.get("bar"), "visibility": config.get("dock", {}).get("visibility"),
        "hadDock": "dock" in config,
    })
    version = saved.get("layoutVersion")
    if version == 4:
        return
    if version == 3:
        if "bar" in config:
            config["bar"] = retire_indicators(saved.get("applied"), config["bar"])
        saved["layoutVersion"] = 4
        return
    current = config.get("bar", {})
    if version:
        current, saved["bar"] = pocket_layout(saved, current)
    else:
        # The dock is hidden on first entry. Later visibility edits are independent.
        config.setdefault("dock", {})["visibility"] = "off"
    lookup = {item["id"]: item for _, item in widgets(current)}

    right = [{"id": PLUGIN, "tray": True}]
    for name in STATUS:
        if name == "omarchy.bluetooth" and name not in lookup:
            continue
        item = lookup.get(name, {"id": name})
        right.append(dict(item, showPercentage=False) if name == "omarchy.power" else item)
    right.append({"id": "omarchy.clock", "format": clock_format, "formatAlt": "yyyy-MM-dd HH:mm"})
    # Pocket is a wrapper around adjacent widgets. Its members already have
    # slots of their own and stay usable inside the native tray drawer.
    bar = {
        "position": "bottom", "background": "opaque",
        "layout": {
            "left": [{"id": PLUGIN, "taskbar": True}],
            "centerBegin": [], "center": [], "centerEnd": [],
            "tray": [item for _, item in widgets(current) if item["id"] not in FIXED],
            "right": right,
        }
    }
    saved.update(layoutVersion=4, applied=bar)
    config["bar"] = copy.deepcopy(bar)


def deactivate(config):
    saved = config.pop(PLUGIN, None)
    if not saved:
        return
    bar = saved.get("bar")
    if saved.get("layoutVersion") in (1, 2) and "bar" in config:
        _, bar = pocket_layout(saved, config["bar"])
    elif "applied" in saved:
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
