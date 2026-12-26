"""Drive the isolated Quickshell instance started by tools/check-atspi."""
import json
from pathlib import Path
import socket
import subprocess
import time

import gi
gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib


def descendants(parent):
    parent.clear_cache()
    for index in range(parent.get_child_count()):
        node = parent.get_child_at_index(index)
        if node:
            yield node
            yield from descendants(node)


def visible(role):
    for node in descendants(Atspi.get_desktop(0)):
        if node.get_role() == role and node.get_state_set().contains(Atspi.StateType.SHOWING):
            yield node


def wait(label, condition):
    deadline = time.monotonic() + 8
    context = GLib.MainContext.default()
    while time.monotonic() < deadline:
        while context.pending():
            context.iteration(False)
        try:
            result = condition()
            if result:
                return result
        except GLib.Error:
            # A page change can destroy a delegate during traversal.
            pass
        time.sleep(.08)
    print([(node.get_role_name(), node.get_name()) for node in descendants(Atspi.get_desktop(0))
           if node.get_state_set().contains(Atspi.StateType.SHOWING)])
    raise TimeoutError(label)


def find(role, name, check=lambda node: True):
    return wait(f"{role} {name}", lambda: next(
        (node for node in visible(role) if node.get_name() == name and check(node)), None))


def invoke(node, action):
    interface = node.get_action_iface()
    actions = [interface.get_action_name(i) for i in range(interface.get_n_actions())]
    assert action in actions, (node.get_name(), action, actions)
    assert interface.do_action(actions.index(action)), action


def press(role, name, action="Press"):
    if role == Atspi.Role.PAGE_TAB:
        # Navigation order and the number of rows in view vary with the
        # language and display scale. Exercise the actual scroll action.
        tab = wait(name, lambda: next((node for parent in visible(Atspi.Role.PAGE_TAB_LIST)
            for node in descendants(parent) if node.get_role() == role and node.get_name() == name), None))
        if not tab.get_state_set().contains(Atspi.StateType.SHOWING):
            invoke(tab, "Show on Screen")
    invoke(find(role, name), action)


def nearby(action, **args):
    return json.loads(subprocess.check_output(["./luna", "nearby", action, json.dumps(args)], timeout=12))


def mcp_action(action, scopes, args):
    calls = [("initialize", {"protocolVersion": "2025-11-25"}),
             ("tools/call", {"name": "run_action", "arguments": {"action": action, "arguments": args}})]
    data = "".join(json.dumps(dict(jsonrpc="2.0", id=i, method=name, params=params)) + "\n"
                   for i, (name, params) in enumerate(calls))
    options = [option for scope in scopes for option in ("--allow", scope)]
    result = subprocess.check_output(["./luna", "mcp", *options], input=data, text=True, timeout=12)
    response = json.loads(result.splitlines()[-1])
    return response if "error" in response else response["result"]["structuredContent"]


def desktop_refresh(labels):
    document = Path.home() / "Desktop" / "refresh.txt"
    document.parent.mkdir(exist_ok=True)
    document.touch()
    desktop = find(Atspi.Role.LIST, labels["desktop"])
    icon = find(Atspi.Role.LIST_ITEM, document.name)
    invoke(desktop, "Press")
    refresh = find(Atspi.Role.MENU_ITEM, labels["refresh"])
    assert labels["privacy"] not in [entry.get_name() for entry in visible(Atspi.Role.MENU_ITEM)]
    invoke(refresh, "Press")
    wait("desktop menu closed", lambda: not any(visible(Atspi.Role.MENU_ITEM)))
    result = json.loads(subprocess.check_output(["./luna", "desktop", "refresh"], timeout=12))
    assert result == {"requested": "refresh"}
    assert mcp_action("desktop.refresh", ["desktop"], {}) == result
    assert mcp_action("desktop.refresh", [], {})["error"]["code"] == -32602
    assert find(Atspi.Role.LIST_ITEM, document.name) == icon
    document.unlink()
    wait("removed icon", lambda: all(node.get_name() != document.name for node in visible(Atspi.Role.LIST_ITEM)))
    print("Desktop menu and persistent icons after GUI, CLI and MCP refresh OK", flush=True)


def resource_controls(labels):
    button = Atspi.Role.PUSH_BUTTON
    press(button, labels["resource.title"])
    pause = find(button, labels["resource.pause"], lambda node: node.get_state_set().contains(Atspi.StateType.ENABLED))
    invoke(pause, "Press")
    find(button, labels["resource.resume"])
    history = json.loads(subprocess.check_output(["./luna", "resources", "history"], timeout=12))
    assert history["paused"] and history["items"]
    time.sleep(history["interval"] / 1000 + .2)
    assert mcp_action("resources.history", ["devices"], {}) == history
    assert mcp_action("resources.pause", ["devices", "desktop"], {"paused": False}) == {"paused": False}
    find(button, labels["resource.pause"])
    press(Atspi.Role.PAGE_TAB, labels["resource.processes"])
    wait("processes", lambda: any("PID " in row.get_name() for row in visible(Atspi.Role.LIST_ITEM)))
    print("Resource viewer and frozen history OK", flush=True)


def remote_controls(labels):
    # A missing kernel interface alone must never enable loopback forwarding.
    scopes = ["desktop", "files", "network", "devices", "security", "transfer"]
    fixture = Path("/tmp/remote-status.json")
    status_data = {"BackendState": "Running", "TUN": True,
                   "Self": {"ID": "desk", "Online": True, "TailscaleIPs": ["fd7a::1", "100.75.0.1"]}}
    fixture.write_text(json.dumps(status_data))
    press(Atspi.Role.PUSH_BUTTON, labels["remote.start"])
    find(Atspi.Role.PUSH_BUTTON, labels["remote.start"])
    status = mcp_action("remote.status", scopes, {})
    assert status["state"] == "failed" and not status.get("code")
    result = subprocess.run(["./luna", "remote", "start", '{"confirm":true}'],
                            capture_output=True, text=True, timeout=12)
    assert result.returncode == 1 and json.loads(result.stdout)["error"]["code"] == "unavailable"
    assert mcp_action("remote.start", scopes, {"confirm": True}) == json.loads(result.stdout)
    assert mcp_action("remote.list", ["desktop", "files"], {}) == json.loads(
        subprocess.check_output(["./luna", "remote", "list"], timeout=12))
    fixture.write_text(json.dumps(dict(status_data, TUN=False)))
    pairing = json.loads(subprocess.check_output(["./luna", "remote", "start", '{"confirm":true}'], timeout=12))
    assert pairing["state"] == "waiting" and pairing["address"] == "100.75.0.1"
    assert len(pairing["code"]) == 8 and pairing["port"] == 47931
    # Even a correct PIN cannot authorize a local socket without a WhoIs mapping.
    with socket.create_connection(("127.0.0.1", pairing["port"]), timeout=4) as client:
        client.sendall((json.dumps({"version": 1, "code": pairing["code"]}) + "\n").encode())
        assert client.recv(1) == b""
    assert mcp_action("remote.status", scopes, {}) == pairing
    press(Atspi.Role.PUSH_BUTTON, labels["remote.stop"])
    assert mcp_action("remote.status", scopes, {})["state"] == "off"
    fixture.unlink()


def nearby_controls(labels):
    def mcp(action, **args):
        return mcp_action("nearby." + action, ["devices", "security"], args)

    button = Atspi.Role.PUSH_BUTTON
    press(button, labels["nearby.pair"])
    assert nearby("status")["pairing"]
    assert not mcp("cancel")["pairing"]
    assert nearby("pair")["pairing"]
    pin = wait("signed readings", lambda: mcp("status")["candidate"])
    assert pin == "ab" * 32
    assert mcp("trust", fingerprint="cd" * 32, confirm=True)["error"]["code"] == "conflict"
    assert nearby("trust", fingerprint=pin, confirm=True)["near"] == -57
    for mode in ("lid", "touch", "auto", "lock"):
        state = mcp("mode", mode=mode, confirm=True)
        assert state["mode"] == mode and state["armed"] and not state["preview"]
    assert nearby("calibrate")["near"] == -65
    assert mcp("mode", mode="off", confirm=True)["paired"]
    assert nearby("threshold", near=-84)["far"] == -96
    assert mcp("adjust", delta=-3)["near"] == -85
    press(button, "+3 dB")
    assert nearby("status")["near"] == -82
    wait("preview", lambda: nearby("status")["rssi"])
    assert mcp("calibrate")["near"] == -57
    press(button, labels["nearby.forget"])
    assert not nearby("status")["paired"]
    assert mcp("pair")["pairing"]
    find(button, labels["nearby.trust"], lambda node: node.get_state_set().contains(Atspi.StateType.ENABLED))
    press(button, labels["nearby.trust"])
    assert nearby("status")["fingerprint"] == pin
    assert nearby("mode", mode="off", confirm=True)["mode"] == "off"
    assert not mcp("forget", confirm=True)["paired"]


def settings_window(labels):
    title = labels["themeSettings"]
    find(Atspi.Role.PUSH_BUTTON, title)  # Taskbar entry
    socket = next(Path("/tmp/run").glob("sway-ipc.*.sock"))

    def sway(*args):
        return json.loads(subprocess.check_output(["swaymsg", "-s", socket, "-r", *args], timeout=4))

    def windows():
        def walk(node):
            if node.get("app_id") == "org.quickshell" and node.get("name") == title:
                yield node
            for child in node["nodes"] + node["floating_nodes"]:
                yield from walk(child)

        return list(walk(sway("-t", "get_tree")))

    def settings(code=0, **args):
        command = ["./luna", "desktop", "settings", json.dumps(args)]
        result = subprocess.run(command, capture_output=True, text=True, timeout=12)
        assert result.returncode == code, (result.stdout, result.stderr)
        return json.loads(result.stdout)

    def lock(value):
        subprocess.run(["omarchy-shell", "lock", "setLocked", value], check=True, timeout=4)

    window, = windows()
    for page, button, picker in (("desktop", "shortcuts", "choose"), ("settingsStart", "changePicture", "profile")):
        assert settings(page=page)["page"] == page
        press(Atspi.Role.PUSH_BUTTON, labels[button])
        find(Atspi.Role.DIALOG, labels[picker])
        assert settings(code=1, page="resourceTab")["error"]["code"] == "busy"
        press(Atspi.Role.PUSH_BUTTON, labels["cancel"])
        find(Atspi.Role.PUSH_BUTTON, labels[button], lambda node: node.get_state_set().contains(Atspi.StateType.ENABLED))
        assert settings()["page"] == page

    assert settings(page="inputRules")["page"] == "inputRules"
    press(Atspi.Role.CHECK_BOX, labels["inputPunctuation"])
    sway("workspace 2")
    unfocused, = windows()
    assert unfocused["id"] == window["id"] and not unfocused["focused"]
    sway("workspace 1")
    assert mcp_action("desktop.settings", ["desktop"], {})["page"] == "inputRules"
    press(Atspi.Role.PUSH_BUTTON, labels["shelfTab"])
    panel = find(Atspi.Role.PANEL, labels["shelfTab"])
    button = wait("shelf settings", lambda: next((node for node in descendants(panel)
        if node.get_role() == Atspi.Role.PUSH_BUTTON and node.get_name() == title), None))
    invoke(button, "Press")
    find(Atspi.Role.PAGE_TAB, labels["shelfTab"], lambda tab: tab.get_state_set().contains(Atspi.StateType.SELECTED))
    press(Atspi.Role.PUSH_BUTTON, labels["start"], "Toggle")
    press(Atspi.Role.MENU_ITEM, title)
    assert settings()["page"] == "shelfTab"
    assert mcp_action("desktop.settings", ["desktop"], {"page": "resourceTab"})["page"] == "resourceTab"
    find(Atspi.Role.PAGE_TAB, labels["resourceTab"], lambda tab: tab.get_state_set().contains(Atspi.StateType.SELECTED))
    same, = windows()
    assert same["id"] == window["id"]
    sway(f'[con_id={same["id"]}] kill')
    find(Atspi.Role.PUSH_BUTTON, labels["discardChanges"])
    press(Atspi.Role.PUSH_BUTTON, labels["cancel"])

    lock("true")
    wait("settings hidden on lock", lambda: not windows())
    assert settings(code=1)["error"]["code"] == "locked"
    assert mcp_action("desktop.settings", ["desktop"], {})["error"]["code"] == "locked"
    lock("false")
    find(Atspi.Role.FRAME, title)
    assert settings()["page"] == "resourceTab"
    assert settings(page="inputRules")["page"] == "inputRules"
    find(Atspi.Role.CHECK_BOX, labels["inputPunctuation"], lambda node: node.get_state_set().contains(Atspi.StateType.CHECKED))
    press(Atspi.Role.PUSH_BUTTON, labels["close"])
    press(Atspi.Role.PUSH_BUTTON, labels["discardChanges"])
    wait("settings closed", lambda: not windows())
    assert settings()["page"] == "desktop"
    find(Atspi.Role.FRAME, title)


def settings_pages(labels):
    tabs = find(Atspi.Role.PAGE_TAB_LIST, labels["settingsAll"])
    footers = {
        labels["settingsStart"]: ("soundPreview",),
        labels["inputTab"]: ("inputPreview",),
        labels["settingsMcp"]: ("mcpCopyConfig", "mcpCopyCommand"),
        labels["settingsAbout"]: ("refreshReport", "copyReport"),
    }

    def pages():
        return {node.get_name(): node for node in descendants(tabs)
                if node.get_role() == Atspi.Role.PAGE_TAB}

    navigation = wait("settings pages", pages)
    assert len(navigation) == 26, list(navigation)
    for name in navigation:
        press(Atspi.Role.PAGE_TAB, name)
        if name == labels["nearbyTab"]:
            remote_controls(labels)
            nearby_controls(labels)
        if name == labels["logiTab"]:
            # The full device view can hide the sidebar on scaled screens.
            press(Atspi.Role.PUSH_BUTTON, labels["logi.quick"])
        find(Atspi.Role.PAGE_TAB, name, lambda tab: tab.get_state_set().contains(Atspi.StateType.SELECTED))
        if name in footers:
            # At the standard width page actions share the Close button's baseline.
            row = [find(Atspi.Role.PUSH_BUTTON, labels[key]).get_component_iface()
                   for key in (*footers[name], "close")]
            boxes = [button.get_extents(Atspi.CoordType.WINDOW) for button in row]
            for left, right in zip(boxes, boxes[1:]):
                assert left.height == right.height > 0 and left.y == right.y, (name, boxes)
                assert left.x + left.width < right.x, (name, boxes)
        if name == labels["settingsMcp"]:
            for key, feedback in (("mcpCopyConfig", "mcpConfigCopied"), ("mcpCopyCommand", "mcpCommandCopied")):
                press(Atspi.Role.PUSH_BUTTON, labels[key])
                find(Atspi.Role.LABEL, labels[feedback])
    print(f"{len(navigation)} settings pages", flush=True)


def exercise(language):
    labels = json.loads(Path(f"alextjy.luna/i18n/{language}.json").read_text())
    Path.home().joinpath(".config/omarchy/language").write_text(language + "\n")
    if language == "en":
        desktop_refresh(labels)
        press(Atspi.Role.PUSH_BUTTON, labels["shelfTab"])
        find(Atspi.Role.PANEL, labels["shelfTab"])
        # Read the panel after the pointer-only dismissal deadline.
        time.sleep(.7)
        press(Atspi.Role.PUSH_BUTTON, labels["close"])
        find(Atspi.Role.PUSH_BUTTON, labels["shelfTab"])
    press(Atspi.Role.PUSH_BUTTON, labels["start"], "Toggle")
    press(Atspi.Role.MENU_ITEM, labels["themeSettings"])
    find(Atspi.Role.FRAME, labels["themeSettings"])
    if language == "en":
        settings_window(labels)
    columns = labels["iconColumns"]
    choice = "3" if find(Atspi.Role.COMBO_BOX, columns).get_description() == "4" else "4"
    press(Atspi.Role.COMBO_BOX, columns)
    press(Atspi.Role.LIST_ITEM, choice)
    find(Atspi.Role.COMBO_BOX, columns, lambda node: node.get_description() == choice)

    settings_pages(labels)
    if language == "en":
        # Check the timed preview without a settings panel holding the receiver open.
        nearby("pair")
        pin = wait("candidate", lambda: nearby("status")["candidate"])
        nearby("trust", fingerprint=pin, confirm=True)
        nearby("mode", mode="off", confirm=True)
        assert not nearby("status")["preview"]
        assert nearby("preview")["preview"]
        wait("preview signal", lambda: nearby("status")["rssi"])
        assert nearby("calibrate")["near"] == -57
        assert not nearby("cancel")["preview"]
        nearby("forget", confirm=True)

    press(Atspi.Role.PAGE_TAB, labels["settingsSnap"])
    distance = labels["distance"]
    value = find(Atspi.Role.SLIDER, distance).get_value_iface()
    initial = value.get_current_value()
    assert value.get_minimum_value() <= initial < value.get_maximum_value()
    press(Atspi.Role.SLIDER, distance, "Increase")
    wait("Increase", lambda: value.get_current_value() == initial + 1)
    assert value.set_current_value(initial)
    wait("Value write", lambda: value.get_current_value() == initial)
    press(Atspi.Role.SLIDER, distance, "Increase")
    wait("Value binding", lambda: value.get_current_value() == initial + 1)
    press(Atspi.Role.SLIDER, distance, "Decrease")
    wait("Decrease", lambda: value.get_current_value() == initial)
    press(Atspi.Role.PUSH_BUTTON, labels["close"])
    wait("Close", lambda: not any(node.get_name() == labels["themeSettings"] for node in visible(Atspi.Role.FRAME)))
    print(f"{language} OK", flush=True)


if __name__ == "__main__":
    if Path.home() != Path("/tmp/home") or not Path("/tmp/shell/shell.qml").is_file():
        raise SystemExit("Run ./tools/check-atspi")
    Atspi.init()
    for locale in ("en", "zh-CN", "zh-TW"):
        exercise(locale)
    resource_controls(json.loads(Path("alextjy.luna/i18n/zh-TW.json").read_text()))
