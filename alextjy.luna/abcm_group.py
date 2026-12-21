"""Manage Rime in one Fcitx group, including when the session bus is offline."""
from configparser import ConfigParser
from io import StringIO
import os
from pathlib import Path
import subprocess
import tempfile

from gi.repository import Gio, GLib

from luna_i18n import tr


CONFIG = Path(os.getenv("XDG_CONFIG_HOME") or Path.home() / ".config")
PROFILE = Path(os.getenv("FCITX_CONFIG_HOME") or CONFIG / "fcitx5") / "profile"


def write(path, text, *, modified=None):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, mode="w", delete=False) as output:
        try:
            output.write(text)
            output.flush()
            if path.exists():
                os.fchmod(output.fileno(), path.stat().st_mode & 0o777)
            if modified is not None:
                os.utime(output.fileno(), ns=(modified, modified))
            os.replace(output.name, path)
        finally:
            Path(output.name).unlink(missing_ok=True)


def with_rime(group):
    """Use the first engine slot for Chinese while keeping the direct keyboard."""
    entries = list(group["entries"])
    default = group["default"]
    # Fcitx has a single default engine per group, shared by all languages.
    if (not default or (default.startswith("keyboard-") and default == entries[0][0])
            or group.get("language", "").startswith("zh")
            or default in ("pinyin", "shuangpin", "wubi", "wubi_pinyin", "chewing", "cangjie", "zhengma")):
        default = "rime"
    index = next((i for i, row in enumerate(entries) if row[0] == "rime"), None)
    if index is None:
        entries.insert(1, ["rime", ""])
    elif index > 1 and default == "rime":
        entries.insert(1, entries.pop(index))
    return dict(group, entries=entries, default=default)


def restore_group(group, original):
    entries = list(group["entries"])
    default = group["default"]
    if entries == with_rime(original)["entries"]:
        entries = original["entries"]
    elif not any(row[0] == "rime" for row in original["entries"]) and ["rime", ""] in entries:
        entries.remove(["rime", ""])
    if default == "rime":
        default = original["default"]
        if not any(row[0] == default for row in entries):
            default = entries[min(1, len(entries) - 1)][0] if entries else ""
    return dict(group, entries=entries, default=default)


class Group:
    def __init__(self):
        try:
            self.bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
            self.call("Refresh")
        except GLib.Error as error:
            if hasattr(self, "bus") and not any(error.matches(Gio.dbus_error_quark(), reason)
                    for reason in (Gio.DBusError.SERVICE_UNKNOWN, Gio.DBusError.NAME_HAS_NO_OWNER)):
                raise
            self.bus = None

    def call(self, method, signature="", *values):
        args = GLib.Variant(signature, values) if signature else None
        return self.bus.call_sync("org.fcitx.Fcitx5", "/controller", "org.fcitx.Fcitx.Controller1",
                                  method, args, None, Gio.DBusCallFlags.NO_AUTO_START, 3000, None).unpack()

    def read(self, name=""):
        if self.bus:
            title, default, layout, _, entries = self.call("FullInputMethodGroupInfo", "(s)", name)
            language = next((row[5] for row in entries if row[0] == default), "")
            return dict(name=title, default=default, layout=layout,
                        language=language, entries=[[row[0], row[8]] for row in entries]) if title else None
        self.ini = ConfigParser(interpolation=None)
        self.ini.optionxform = str
        if PROFILE.exists():
            self.ini.read_string(PROFILE.read_text())
        if not self.ini.sections():
            self.ini.read_string("[Groups/0]\nName=Default\nDefault Layout=us\nDefaultIM=keyboard-us\n"
                                 "[Groups/0/Items/0]\nName=keyboard-us\nLayout=\n[GroupOrder]\n0=Default\n")
        name = name or self.ini.get("GroupOrder", "0", fallback="")
        for section in self.ini.sections():
            if not section.startswith("Groups/") or section.count("/") != 1:
                continue
            group = self.ini[section]
            if name and group["Name"] != name:
                continue
            self.section = section
            self.items = [key for key in self.ini if key.startswith(section + "/Items/")]
            entries = [[self.ini[key]["Name"], self.ini[key].get("Layout", "")] for key in self.items]
            if entries:
                return dict(name=group["Name"], default=group.get("DefaultIM", ""),
                            layout=group["Default Layout"], entries=entries)
        return None

    def apply(self, group, original):
        target = restore_group(group, original) if original else with_rime(group)
        if target == group:
            return
        if not self.bus:
            self.ini[self.section]["DefaultIM"] = target["default"]
            for key in self.items:
                self.ini.remove_section(key)
            for index, (name, layout) in enumerate(target["entries"]):
                self.ini[f"{self.section}/Items/{index}"] = dict(Name=name, Layout=layout)
            output = StringIO()
            self.ini.write(output, space_around_delimiters=False)
            write(PROFILE, output.getvalue())
            return

        name = target["name"]
        active = self.call("FullInputMethodGroupInfo", "(s)", "")[0]
        current = self.call("CurrentInputMethod")[0]

        def publish():
            self.call("SetInputMethodGroupInfo", "(ssa(ss))", name, target["layout"],
                      [tuple(row) for row in target["entries"]])

        if target["entries"] != group["entries"]:
            publish()
        if active == name and target["default"] != group["default"]:
            self.call("SetCurrentIM", "(s)", target["default"])
            # Selecting an engine also activates it. Preserve direct typing in the focused field.
            if current == target["entries"][0][0]:
                self.call("SetCurrentIM", "(s)", current)
            # Save only the group. The global Save command also syncs user dictionaries.
            publish()
        actual = self.read(name)
        if not original and (not actual or actual["default"] != target["default"]
                             or actual["entries"] != target["entries"]):
            raise RuntimeError(tr("Fcitx5 could not select Rime."))

    def reload(self):
        if not self.bus:
            return
        # fcitx5-rime snapshots the old schema and switches on a normal deploy.
        # Recreate its sessions after publishing the compiled settings.
        service = ["systemctl", "--user"]
        if subprocess.run([*service, "is-active", "--quiet", "omarchy-fcitx5.service"],
                          stderr=subprocess.DEVNULL, timeout=4).returncode == 0:
            subprocess.run([*service, "try-restart", "omarchy-fcitx5.service"], check=True, timeout=15)
        else:
            self.call("ReloadAddonConfig", "(s)", "rime")
