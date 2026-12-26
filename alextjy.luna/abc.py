"""Switch ClassicUI with Luna and restore only keys still managed by it."""
import json
import os
from pathlib import Path
import subprocess
import sys

from luna_i18n import language, tr
from luna_state import atomic_write

home = Path.home()
config = Path(os.getenv("XDG_CONFIG_HOME") or home / ".config") / "fcitx5/conf/classicui.conf"
data = Path(os.getenv("XDG_DATA_HOME") or home / ".local/share")
theme = data / "fcitx5/themes/alextjy-luna-abc"
source = Path(__file__).resolve().with_name("fcitx5")
state = home / ".local/state/omarchy/luna-fcitx5.json"
settings = {
    "Theme": theme.name,
    "DarkTheme": theme.name,
    "Vertical Candidate List": "True",
    "PreferTextIcon": "True",
}
tray_colors = {"TrayTextColor": "paper", "TrayOutlineColor": "frameBlue"}
font_roles = {"Font": "body", "MenuFont": "caption", "TrayFont": "caption"}
managed = settings.keys() | tray_colors.keys() | font_roles.keys()


def classic_style():
    kit = source.parent / "k1"
    if not kit.is_dir():
        kit = source.parents[1] / "k1"
    families = json.loads((kit / "fonts/families.json").read_text())
    tokens = json.loads((kit / "tokens.json").read_text())
    code = language()
    local = families.get(code, families.get(code.split("-")[0], []))
    stack = ",".join(families["default"][:1] + local + families["default"][1:] + ["sans"])
    style = {key: tokens["colors"][role] for key, role in tray_colors.items()}
    for key, role in font_roles.items():
        # ClassicUI expects point sizes and applies the display DPI itself.
        points = round(tokens["typography"][role] * 72 / 96)
        weight = "Bold " if key == "TrayFont" else ""
        style[key] = f'"{stack} {weight}{points}"'
    return style


def write(path, text):
    atomic_write(path, text, mode=path.stat().st_mode & 0o777 if path.exists() else None)


def fields(text):
    # ClassicUI settings are at the top level. Keep comments, sections, and
    # the original spelling of each line, including its line ending.
    values = {}
    lines = text.splitlines(keepends=True)
    for index, line in enumerate(lines):
        if line.lstrip().startswith("["):
            break
        key, equals, value = line.partition("=")
        if equals and key.strip() in managed:
            values[key.strip()] = index, value.strip()
    return lines, values


def activate(text, changes):
    lines, values = fields(text)
    additions = []
    for key, value in changes.items():
        if key in values:
            index, current = values[key]
            if current != value:
                lines[index] = f"{key}={value}" + ("\r\n" if lines[index].endswith("\r\n") else "\n")
        else:
            additions.append(f"{key}={value}\n")
    return "".join(additions + lines)


def update_style(target, current, saved, style):
    # An upgrade can run with ClassicUI already active. Keep the first
    # backup and the pending_fonts journal key used by older versions.
    _, values = fields(current)
    _, applied = fields(saved["applied"])
    changes = {key: value for key, value in style.items()
               if key in values and key in applied and values[key][1] == applied[key][1] != value}
    if changes:
        write(state, json.dumps(dict(saved, pending_fonts=changes)))
        write(target, activate(current, changes))
        saved["applied"] = activate(saved["applied"], changes)
        write(state, json.dumps(saved))


def restore(text, saved):
    original = saved["original"]
    if text == saved["applied"]:
        return original
    lines, values = fields(text)
    old_lines, old = fields(original)
    _, applied = fields(saved["applied"])
    for key, (index, current) in values.items():
        if key in applied and current == applied[key][1] and (key not in old or old[key][1] != current):
            line = old_lines[old[key][0]] if key in old else ""
            # A former last line can now precede settings added by the user.
            if line and not line.endswith(("\r", "\n")) and index + 1 < len(lines):
                line += "\r\n" if lines[index].endswith("\r\n") else "\n"
            lines[index] = line
    return "".join(lines)


def config_phase(saved, target):
    if not saved:
        return "inactive"
    if str(target) != saved["path"] or target.resolve() != target:
        return "redirected"
    if saved.get("pending_activation"):
        return "activating"
    if "pending_fonts" in saved:
        return "updating_fonts"
    return "active"


def switch(active):
    saved = json.loads(state.read_text()) if state.exists() else None
    if not active and not saved:
        return
    if active and not (config.exists() or (data / "fcitx5").exists()
                       or Path("/usr/share/fcitx5").is_dir()):
        return
    # Follow a dotfiles link on entry, then restore only its original destination.
    target = config.resolve() if active else Path(saved["path"])
    phase = config_phase(saved, target)
    readable = phase != "redirected" and target.is_file()
    current = target.read_bytes().decode() if readable else ""
    if phase == "updating_fonts":
        # A retry or uninstall can follow either side of the atomic file replacement.
        _, values = fields(current)
        installed = {key: value for key, value in saved.pop("pending_fonts").items()
                     if key in values and values[key][1] == value}
        saved["applied"] = activate(saved["applied"], installed)
        write(state, json.dumps(saved))
    if active:
        if os.path.lexists(theme) and not (theme.is_symlink() and theme.readlink() == source):
            raise OSError(tr("Existing input theme at {0}", theme))
        style = classic_style()
        if phase == "inactive":
            applied = activate(current, settings | style)
            saved = dict(original=current, applied=applied, path=str(target), existed=target.exists(),
                         created=not theme.is_symlink(), pending_activation=True)
            write(state, json.dumps(saved))
            phase = "activating"
        theme.parent.mkdir(parents=True, exist_ok=True)
        if not theme.is_symlink():
            theme.symlink_to(source, target_is_directory=True)
        if phase == "activating":
            # A new empty file and an absent file have different owners.
            if target.exists() == saved["existed"] and current == saved["original"] and current != saved["applied"]:
                current = saved["applied"]
                write(target, current)
            del saved["pending_activation"]
            write(state, json.dumps(saved))
        if phase != "redirected":
            update_style(target, current, saved, style)
    else:
        if readable:
            restored = restore(current, saved)
            if current and not restored and not saved["existed"]:
                target.unlink()
            elif restored != current:
                write(target, restored)
        if saved["created"] and theme.is_symlink() and theme.readlink() == source:
            theme.unlink()
        state.unlink()
    subprocess.run(["busctl", "--user", "--auto-start=no", "call", "org.fcitx.Fcitx5",
                    "/controller", "org.fcitx.Fcitx.Controller1", "ReloadAddonConfig", "s",
                    "classicui"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)


if __name__ == "__main__":
    if sys.argv[1:] not in (["on"], ["off"]):
        sys.exit(tr("Usage: abc.py on|off"))
    try:
        switch(sys.argv[1] == "on")
    except (OSError, ValueError) as error:
        sys.exit(tr("Luna ClassicUI: {0}", error))
