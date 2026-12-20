"""Register the freedesktop sound theme while Luna is active."""
import json
import os
from pathlib import Path
import sys
import tempfile

from luna_i18n import tr

home = Path.home()
source = Path(__file__).resolve().with_name("sounds")
theme = Path(os.getenv("XDG_DATA_HOME") or home / ".local/share") / "sounds/alextjy-luna"
state = home / ".local/state/omarchy/luna-sound.json"
keyfile = Path(os.getenv("XDG_CONFIG_HOME") or home / ".config") / "glib-2.0/settings/keyfile"


def preferences():
    try:
        from gi.repository import Gio
    except ImportError:
        return None
    schemas = Gio.SettingsSchemaSource.get_default()
    schema = schemas.lookup("org.gnome.desktop.sound", True) if schemas else None
    return Gio.Settings.new_full(schema, None, None) if schema else None


def startup_enabled():
    path = Path(os.getenv("XDG_CONFIG_HOME") or home / ".config") / "omarchy/luna-settings.json"
    try:
        config = json.loads(path.read_text())
    except (FileNotFoundError, ValueError):
        return True
    return not isinstance(config, dict) or config.get("eventSounds") is not False


def switch(active):
    saved = json.loads(state.read_text()) if state.exists() else None
    if not active and not saved:
        return
    settings = preferences()
    if active:
        if os.path.lexists(theme) and not (theme.is_symlink() and theme.readlink() == source):
            raise OSError(tr("Existing sound theme at {0}", theme))
        first = saved is None
        if first:
            previous = settings.get_user_value("theme-name") if settings else None
            saved = dict(original=previous.unpack() if previous is not None else None,
                         managed=bool(settings and settings.is_writable("theme-name")),
                         created=not theme.is_symlink(), parent=not theme.parent.exists(),
                         new_keyfile=os.getenv("GSETTINGS_BACKEND") == "keyfile" and not keyfile.exists())
            state.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(dir=state.parent, mode="w", delete=False) as output:
                json.dump(saved, output)
            os.replace(output.name, state)
        theme.parent.mkdir(parents=True, exist_ok=True)
        if not theme.is_symlink():
            theme.symlink_to(source, target_is_directory=True)
        if first and saved["managed"]:
            if not settings.set_string("theme-name", theme.name):
                raise OSError(tr("Cannot set the desktop sound theme"))
            settings.sync()
        return

    if saved["managed"]:
        if not settings:
            raise OSError(tr("GSettings is required to restore the previous sound theme"))
        if settings.get_string("theme-name") == theme.name:
            if not settings.is_writable("theme-name"):
                raise OSError(tr("The desktop sound theme is read-only"))
            if saved["original"] is None:
                settings.reset("theme-name")
            elif not settings.set_string("theme-name", saved["original"]):
                raise OSError(tr("Cannot restore the previous sound theme"))
            settings.sync()
            if (saved.get("new_keyfile") and keyfile.is_file() and not keyfile.is_symlink()
                    and keyfile.read_bytes().strip() == b"[org/gnome/desktop/sound]"):
                keyfile.unlink()
    if saved["created"] and theme.is_symlink() and theme.readlink() == source:
        theme.unlink()
        if saved["parent"] and not any(theme.parent.iterdir()):
            theme.parent.rmdir()
    state.unlink()


if __name__ == "__main__":
    try:
        if sys.argv[1:] == ["startup"]:
            settings = preferences()
            if startup_enabled() and (not settings or settings.get_boolean("event-sounds")):
                os.execlp("pw-play", "pw-play", "--media-role=Event", source / "stereo/system-ready.wav")
        elif sys.argv[1:] in (["on"], ["off"]):
            switch(sys.argv[1] == "on")
        else:
            sys.exit(tr("Usage: sound.py on|off|startup"))
    except (OSError, ValueError) as error:
        sys.exit(tr("Luna sound: {0}", error))
