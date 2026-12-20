"""Switch ClassicUI with Luna and restore only keys still managed by it."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from luna_i18n import tr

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
    "Font": '"SimSun,NSimSun,Noto Serif CJK SC,serif 11"',
    "MenuFont": '"Tahoma,SimSun,Noto Sans CJK SC,sans 9"',
    "PreferTextIcon": "True",
    "TrayFont": '"Tahoma,SimSun,Noto Sans CJK SC,sans Bold 10"',
    "TrayTextColor": "#ffffff",
    "TrayOutlineColor": "#0054e3",
}


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, mode="w", delete=False) as output:
        try:
            output.write(text)
            output.flush()
            if path.exists():
                os.fchmod(output.fileno(), path.stat().st_mode & 0o777)
            os.replace(output.name, path)
        finally:
            Path(output.name).unlink(missing_ok=True)


def fields(text):
    # ClassicUI settings are at the top level. Keep comments, sections, and
    # the original spelling of each line, including its line ending.
    values = {}
    lines = text.splitlines(keepends=True)
    for index, line in enumerate(lines):
        if line.lstrip().startswith("["):
            break
        key, equals, value = line.partition("=")
        if equals and key.strip() in settings:
            values[key.strip()] = index, value.strip()
    return lines, values


def activate(text):
    lines, values = fields(text)
    additions = []
    for key, value in settings.items():
        if key in values:
            index, current = values[key]
            if current != value:
                lines[index] = f"{key}={value}" + ("\r\n" if lines[index].endswith("\r\n") else "\n")
        else:
            additions.append(f"{key}={value}\n")
    return "".join(additions + lines)


def restore(text, saved):
    original = saved["original"]
    if text == saved["applied"]:
        return original
    lines, values = fields(text)
    old_lines, old = fields(original)
    _, applied = fields(saved["applied"])
    for key, (index, current) in values.items():
        if key in applied and current == applied[key][1] and (key not in old or old[key][1] != current):
            lines[index] = old_lines[old[key][0]] if key in old else ""
    return "".join(lines)


def switch(active):
    saved = json.loads(state.read_text()) if state.exists() else None
    if not active and not saved:
        return
    if active and not (config.exists() or (data / "fcitx5").exists()
                       or Path("/usr/share/fcitx5").is_dir()):
        return
    target = config.resolve()
    current = target.read_bytes().decode() if target.exists() else ""
    if active:
        if os.path.lexists(theme) and not (theme.is_symlink() and theme.readlink() == source):
            raise OSError(tr("Existing input theme at {0}", theme))
        if not saved:
            applied = activate(current)
            saved = dict(original=current, applied=applied, path=str(target), existed=target.exists(),
                         created=not theme.is_symlink())
            write(state, json.dumps(saved))
        theme.parent.mkdir(parents=True, exist_ok=True)
        if not theme.is_symlink():
            theme.symlink_to(source, target_is_directory=True)
        if str(target) == saved["path"] and current == saved["original"] and current != saved["applied"]:
            write(target, saved["applied"])
    else:
        if str(target) != saved["path"]:
            target = Path(saved["path"])
            current = target.read_bytes().decode() if target.is_file() and not target.is_symlink() else ""
        if target.is_file() and not target.is_symlink():
            restored = restore(current, saved)
            if not restored and not saved["existed"]:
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
