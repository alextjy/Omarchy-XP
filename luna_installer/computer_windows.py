"""Target Hyprland windows by the numeric address reported by computer-use-linux."""
import re
import subprocess
import time

from . import tr
from .cua import query


def read(env, name):
    value = query(env, "hyprctl", "-j", name)
    expected = list if name in ("clients", "monitors") else dict
    if not isinstance(value, expected):
        raise RuntimeError(tr("Could not read the current Hyprland window state."))
    return value


def monitor_area(monitor):
    width, height = monitor["width"], monitor["height"]
    if monitor.get("transform", 0) % 2:
        width, height = height, width
    scale = monitor["scale"]
    left, top, right, bottom = monitor["reserved"]
    return [monitor["x"] + left, monitor["y"] + top,
            int(width / scale) - left - right, int(height / scale) - top - bottom]


def snapshot(env):
    monitors = read(env, "monitors")
    workspaces = {m["id"]: m["activeWorkspace"]["name"] for m in monitors}
    active = read(env, "activewindow").get("address")
    windows = []
    for item in read(env, "clients"):
        address = item.get("address")
        if not item.get("mapped") or not re.fullmatch("0x[0-9a-fA-F]+", address or ""):
            continue
        windows.append({
            "id": int(address, 16), "pid": item["pid"], "class": item["class"], "title": item["title"],
            "workspace": item["workspace"]["name"], "monitor": item["monitor"],
            "on_active_workspace": item["workspace"]["name"] == workspaces.get(item["monitor"]),
            "active": address == active, "xwayland": item["xwayland"],
            "floating": item["floating"], "pinned": item["pinned"], "hidden": item["hidden"],
            "fullscreen": item["fullscreen"], "at": item["at"], "size": item["size"],
        })
    return {"windows": windows, "cursor": read(env, "cursorpos"),
            "monitors": [{"id": m["id"], "name": m["name"], "scale": m["scale"],
                          "work_area": monitor_area(m), "workspace": workspaces[m["id"]]}
                         for m in monitors]}


def target(state, window_id, pid):
    matches = [w for w in state["windows"] if w["id"] == window_id and w["pid"] == pid]
    if len(matches) != 1 or pid <= 0:
        raise RuntimeError(tr("The target changed. Refresh the window list."))
    window = matches[0]
    if (window["active"] or window["pinned"] or window["hidden"] or window["fullscreen"]
            or window["workspace"].startswith("special:")):
        raise RuntimeError(tr("Choose a normal, inactive window."))
    return window


def placement(state, window, args):
    if args.workspace:
        number = args.workspace[2]
        if number < 1 or number > 2147483647:
            raise RuntimeError(tr("Choose a positive workspace number."))
        return "move", f'workspace="{number}",follow=false', "workspace", str(number)

    if not window["floating"]:
        raise RuntimeError(tr("Only floating windows can be positioned or resized."))
    monitor = next((m for m in state["monitors"] if m["id"] == window["monitor"]), None)
    if not monitor:
        raise RuntimeError(tr("The target changed. Refresh the window list."))
    x, y = window["at"]
    width, height = window["size"]
    if args.move:
        x, y = args.move[2:]
    else:
        # Hyprland grows floating windows about their centre.
        new_width, new_height = args.resize[2:]
        x += (width - new_width) / 2
        y += (height - new_height) / 2
        width, height = new_width, new_height
    left, top, span_x, span_y = monitor["work_area"]
    if (x < left or y < top or width <= 0 or height <= 0
            or x + width > left + span_x or y + height > top + span_y):
        raise RuntimeError(tr("Keep the window inside its monitor's work area."))
    if args.move:
        return "move", f"x={x},y={y},relative=false", "at", [x, y]
    return "resize", f"x={width},y={height},relative=false", "size", [width, height]


def window_command(args, env):
    try:
        state = snapshot(env)
        if args.windows:
            return state
        window_id, pid = (args.workspace or args.move or args.resize)[:2]
        window = target(state, window_id, pid)
        action, fields, key, expected = placement(state, window, args)
        if window[key] == expected:
            return window
        # Recheck identity and focus in the compositor's dispatch callback.
        # Only integers and fixed field names enter Lua.
        floating = "" if args.workspace else "or not w.floating "
        command = (f'function() local w=hl.get_window("address:0x{window_id:x}") '
                   'local active=hl.get_active_window() '
                   f'if not w or w.pid~={pid} or w.pinned or w.hidden or (w.fullscreen or 0)~=0 '
                   f'{floating}or (active and w.address==active.address) then return end '
                   f'hl.dispatch(hl.dsp.window.{action}({{{fields},window=w}})) end')
        subprocess.run(["hyprctl", "dispatch", command], env=env, timeout=3, check=True, capture_output=True)
        deadline = time.monotonic() + 1
        while time.monotonic() < deadline:
            updated = target(snapshot(env), window_id, pid)
            if updated[key] == expected:
                return updated
            time.sleep(0.05)
    except (KeyError, IndexError, TypeError, ValueError, ZeroDivisionError, subprocess.SubprocessError) as error:
        raise RuntimeError(tr("Could not verify window placement. Refresh the window list.")) from error
    raise RuntimeError(tr("Could not verify window placement. Refresh the window list."))
