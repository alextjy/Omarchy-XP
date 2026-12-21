"""One input-source session for all Luna taskbars. Commands and status use JSON lines."""
from collections import Counter
from dataclasses import dataclass
import json
import os
import re
import subprocess
import sys

from gi.repository import Gio, GLib

from input_context import resolve


def hyprctl(*args):
    return subprocess.run(["hyprctl", *args], check=True, capture_output=True,
                          text=True, timeout=1).stdout


def keyboard_group(devices, typed):
    keyboards = [item for item in devices if item.get("name") and item.get("layout")
                 and isinstance(item.get("active_layout_index"), int)]
    candidates = [item for item in keyboards if not re.match(
        r"hl-virtual-keyboard|power-button|sleep-button|lid-switch|video-bus", item["name"])]
    if not candidates:
        return {}, []
    counts = Counter(item["layout"] for item in keyboards)
    keyboard = max(candidates, key=lambda item: (
        item["name"] == typed, "," in item["layout"], counts[item["layout"]],
        item.get("active_layout_index", 0)))
    names = [item["name"] for item in keyboards if item["layout"] == keyboard["layout"]
             and item.get("variant", "") == keyboard.get("variant", "")]
    return keyboard, names


def catalogue(keyboard, entries, method):
    """The first keyboard engine is direct input through Hyprland's XKB group."""
    direct = next((row for row in entries if row[0].startswith("keyboard-")), None)
    primary = direct[0] if direct else ""
    layouts = keyboard.get("layout", "").split(",")
    variants = keyboard.get("variant", "").split(",")
    sources = {}
    current = ""
    if primary or not entries:
        for index, layout in enumerate(layouts):
            if not layout:
                continue
            variant = variants[index] if index < len(variants) else ""
            name = layout.upper() + (f" ({variant})" if variant else "")
            short = layout.upper()
            if primary == "keyboard-" + layout + ("-" + variant if variant else ""):
                name = direct[1] or name
                short = (direct[4] or short).upper()
            source = "xkb:" + layout + (":" + variant if variant else "")
            sources[source] = (name, short[:3], primary, index)
            if method in ("", primary) and keyboard.get("active_layout_index", 0) == index:
                current = source
    for row in entries:
        key, name, native, _, label, language = row[:6]
        if key == primary and keyboard:
            continue
        # The same direct-input choice survives unplugging the last keyboard.
        source = "xkb:" + key.removeprefix("keyboard-").replace("-", ":", 1) if key == primary else "fcitx:" + key
        short = (label or language.split("_")[0] or key).upper()
        sources[source] = (name or native or key, short[:3], key, None)
        if key == method:
            current = source
    return sources, current


class Seat:
    def __init__(self):
        self.bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
        self.keyboard = {}
        self.devices = []
        self.typed = ""

    def call(self, method, value=None):
        args = GLib.Variant("(s)", (value,)) if value is not None else None
        reply = self.bus.call_sync("org.fcitx.Fcitx5", "/controller", "org.fcitx.Fcitx.Controller1",
                                   method, args, None, Gio.DBusCallFlags.NO_AUTO_START, 500, None)
        return reply.unpack()

    def refresh(self, typed=""):
        if typed:
            self.typed = typed
        # Hyprland 0.57 can print the bare token none while a virtual
        # keyboard is waiting for its keymap. Keep the rest of the seat.
        data = re.sub(r'("active_layout_index"\s*:\s*)none\b', r'\g<1>null', hyprctl("-j", "devices"))
        devices = json.loads(data)["keyboards"]
        self.keyboard, self.devices = keyboard_group(devices, self.typed)

    def read(self):
        try:
            entries = self.call("FullInputMethodGroupInfo", "")[-1]
            method = self.call("CurrentInputMethod")[0]
        except GLib.Error as error:
            if not (error.matches(Gio.dbus_error_quark(), Gio.DBusError.SERVICE_UNKNOWN)
                    or error.matches(Gio.dbus_error_quark(), Gio.DBusError.NAME_HAS_NO_OWNER)):
                raise
            entries, method = [], ""
        self.method = method
        self.ready = bool(method) or not entries
        return catalogue(self.keyboard, entries, method)

    def switch(self, target, address):
        _, _, method, layout = target
        if method and not self.method and layout is None:
            return False
        if address:
            active = json.loads(hyprctl("-j", "activewindow")).get("address", "")
            if active.removeprefix("0x") != address.removeprefix("0x"):
                return False
        if layout is not None and self.keyboard.get("active_layout_index", 0) != layout:
            for name in self.devices:
                hyprctl("switchxkblayout", "--", name, str(layout))
            self.refresh()
        # A layout can switch before the app opens its first text field.
        # SetCurrentIM needs a focused input context.
        if self.method and method and self.method != method:
            self.call("SetCurrentIM", method)
        return True


@dataclass
class Switch:
    target: str
    show_on_focus: bool
    attempts_left: int = 3


class Session:
    def __init__(self, seat):
        self.seat = seat
        self.options = {}
        self.window = {}
        self.context = None
        self.memory = {}
        self.current = ""
        self.last = ""
        self.interval = 0
        self.switch = None
        self.field_target = ""

    @property
    def pending(self):
        return self.switch.target if self.switch else ""

    @property
    def retrying(self):
        # Zero attempts with no focused input context waits for a seat
        # notification. Site and program polls still detect a new context.
        return self.switch is not None and self.switch.attempts_left > 0

    def configure(self, options):
        self.options = options

    def target(self, action, current, sources):
        if action == "last":
            return self.last
        if action not in ("previous", "next"):
            return action
        if not sources:
            return ""
        order = list(sources)
        step = -1 if action == "previous" else 1
        selected = current or self.current
        if selected not in order:
            return order[0] if step > 0 else order[-1]
        return order[(order.index(selected) + step) % len(order)]

    def apply(self, sources, current):
        request = self.switch
        if request.target not in sources:
            self.switch = None
            return sources, current, "inputUnavailable"
        if not request.attempts_left and not self.seat.ready:
            return sources, current, ""
        if request.target != current and self.seat.switch(sources[request.target], self.window.get("address")):
            sources, current = self.seat.read()
        if request.target == current:
            self.switch = None
        else:
            request.attempts_left = max(0, request.attempts_left - 1)
            if not request.attempts_left and self.seat.ready:
                self.switch = None
                return sources, current, "inputFailed"
        return sources, current, ""

    def status(self, sources, current, show, warning=""):
        return {
            "sources": [{"value": key, "label": row[0], "short": row[1]} for key, row in sources.items()],
            "current": current or (self.current if self.current in sources else next(iter(sources), "")),
            "warning": warning, "show": bool(show), "tracking": bool(self.interval),
        }

    def update(self, action="", poll=False, field=False):
        if action == "show":
            return self.status(*self.seat.read(), show=True)
        window = self.window
        app = window.get("app", "")
        rule, self.interval = resolve(window, self.options.get("rules", [])) if app else (None, 0)
        scope = (rule["kind"], rule["match"]) if rule else ("app", app)
        policy = rule["source"] if rule else self.options.get("fallback", "keep")
        # A compositor reload resends the policy. Keep a manual selection
        # until the focused window, matching rule or its source changes.
        context = (window.get("address"), app, scope, policy)
        entering = context != self.context
        if poll and not entering:
            return None
        sources, current = self.seat.read()
        before = self.current or current
        show_focus = self.switch.show_on_focus if self.switch else False
        if entering:
            show_focus = bool(app and self.options.get("onFocus"))
            target = self.memory.get(scope, "") if policy == "remember" else policy
            # Fcitx can report the previous window's method until the first
            # text field is enabled. Recheck once when the compositor sees it.
            self.field_target = target if app and policy != "keep" else ""
        if action or entering or (field and self.field_target):
            target = self.target(action, current, sources) if action else self.field_target
            self.switch = Switch(target, show_focus) if target else None
        if action or field:
            self.field_target = ""

        warning = ""
        if self.switch:
            sources, current, warning = self.apply(sources, current)
        elif current and current != before and not entering:
            self.field_target = ""
        changed = bool(current and before and current != before)
        if changed:
            self.last = before
        if current:
            self.current = current
            # A rejected switch can leave the previous window's source on
            # the seat. A refresh alone must not replace a remembered choice.
            if (app and policy == "remember" and self.seat.ready and not self.pending and not warning
                    and (action or changed or scope not in self.memory)):
                self.memory[scope] = current
        self.context = context
        show = show_focus or (changed and self.options.get("onSwitch"))
        return self.status(sources, current, show and not self.switch, warning)


def watch():
    session = Session(Seat())
    loop = GLib.MainLoop()
    buffer = b""
    timer = 0

    def update(command):
        nonlocal timer
        if timer:
            GLib.source_remove(timer)
            timer = 0
        if "options" in command:
            session.configure(command["options"])
        if "window" in command:
            session.window = command["window"]
        try:
            if "devices" in command:
                session.seat.refresh(command["devices"])
            state = session.update(command.get("action", ""), command.get("poll", False), command.get("field", False))
            # After focus settles, wait for Omarchy's input change signal
            # instead of polling a window with no active input context.
            delay = 100 if session.retrying else session.interval
        except (GLib.Error, OSError, ValueError, KeyError, subprocess.SubprocessError):
            state = {"sources": [], "current": "", "warning": "inputFailed"}
            delay = 2000
        if state is not None:
            print(json.dumps(state, ensure_ascii=False), flush=True)
        if delay:
            def wake():
                nonlocal timer
                timer = 0
                if state and state.get("warning") == "inputFailed":
                    update({"devices": ""})
                else:
                    update({"poll": not session.retrying})
                return GLib.SOURCE_REMOVE
            timer = GLib.timeout_add(delay, wake)

    def receive(_source, _condition):
        nonlocal buffer
        chunk = os.read(sys.stdin.fileno(), 65536)
        if not chunk:
            loop.quit()
            return GLib.SOURCE_REMOVE
        buffer += chunk
        while b"\n" in buffer:
            line, buffer = buffer.split(b"\n", 1)
            update(json.loads(line))
        return GLib.SOURCE_CONTINUE

    GLib.io_add_watch(sys.stdin, GLib.IO_IN | GLib.IO_HUP, receive)
    loop.run()


if __name__ == "__main__":
    watch()
