"""Drive the isolated Quickshell instance started by tools/check-atspi."""
import json
from pathlib import Path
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
    invoke(find(role, name), action)


def settings_pages(labels):
    tabs = find(Atspi.Role.PAGE_TAB_LIST, labels["settingsAll"])

    def pages():
        return {node.get_name(): node for node in descendants(tabs)
                if node.get_role() == Atspi.Role.PAGE_TAB}

    navigation = wait("settings pages", pages)
    assert len(navigation) == 26, list(navigation)
    for name, node in navigation.items():
        if not node.get_state_set().contains(Atspi.StateType.SHOWING):
            invoke(node, "Show on Screen")
        press(Atspi.Role.PAGE_TAB, name)
        if name == labels["logiTab"]:
            # The full device view can hide the sidebar on scaled screens.
            press(Atspi.Role.PUSH_BUTTON, labels["logi.quick"])
        find(Atspi.Role.PAGE_TAB, name, lambda tab: tab.get_state_set().contains(Atspi.StateType.SELECTED))
    print(f"{len(navigation)} settings pages", flush=True)


def exercise(language):
    labels = json.loads(Path(f"alextjy.luna/i18n/{language}.json").read_text())
    Path.home().joinpath(".config/omarchy/language").write_text(language + "\n")
    if language == "en":
        press(Atspi.Role.PUSH_BUTTON, labels["shelfTab"])
        find(Atspi.Role.PANEL, labels["shelfTab"])
        # Read the panel after the pointer-only dismissal deadline.
        time.sleep(.7)
        press(Atspi.Role.PUSH_BUTTON, labels["close"])
        find(Atspi.Role.PUSH_BUTTON, labels["shelfTab"])
    press(Atspi.Role.PUSH_BUTTON, labels["start"], "Toggle")
    press(Atspi.Role.MENU_ITEM, labels["themeSettings"])
    columns = labels["iconColumns"]
    choice = "3" if find(Atspi.Role.COMBO_BOX, columns).get_description() == "4" else "4"
    press(Atspi.Role.COMBO_BOX, columns)
    press(Atspi.Role.LIST_ITEM, choice)
    find(Atspi.Role.COMBO_BOX, columns, lambda node: node.get_description() == choice)

    settings_pages(labels)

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
    wait("Close", lambda: not any(visible(Atspi.Role.DIALOG)))
    print(f"{language} OK", flush=True)


if __name__ == "__main__":
    if Path.home() != Path("/tmp/home") or not Path("/tmp/shell/shell.qml").is_file():
        raise SystemExit("Run ./tools/check-atspi")
    Atspi.init()
    for locale in ("en", "zh-CN", "zh-TW"):
        exercise(locale)
