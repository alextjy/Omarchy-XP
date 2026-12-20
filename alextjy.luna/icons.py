"""Use Omarchy's original application icons for the lifetime of the Luna theme."""
import fcntl
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from luna_i18n import tr


state = Path.home() / ".local/state/omarchy"
selection = state / "current/icons.name"
record = state / "luna-icons.json"


def write(path, value):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as output:
        output.write(value)
    os.replace(output.name, path)


def switch(active):
    # Use the same lock as omarchy-icons-set. An absent name means the
    # distribution default, which may change across Omarchy upgrades.
    with (selection.parent / ".icons.lock").open("a") as guard:
        fcntl.flock(guard, fcntl.LOCK_EX)
        if record.is_symlink() or selection.is_symlink():
            raise OSError(tr("Unexpected link in the icon selection"))
        saved = json.loads(record.read_text()) if record.exists() else None
        current = selection.read_bytes() if selection.exists() else None
        stamp = selection.stat().st_mtime_ns if current is not None else None
        if active:
            if saved is None:
                saved = {"original": current.hex() if current is not None else None}
                write(record, json.dumps(saved).encode())
            elif "applied" in saved and (saved["applied"] != stamp or saved.get("rendered")):
                return
            if current != b"original\n":
                write(selection, b"original\n")
            saved["applied"] = selection.stat().st_mtime_ns
            write(record, json.dumps(saved).encode())
        elif saved is None:
            return
        elif current == b"original\n" and saved.get("applied", stamp) == stamp:
            if saved["original"] is None:
                selection.unlink()
            else:
                write(selection, bytes.fromhex(saved["original"]))

    # Rendering takes the same lock. Run it after releasing ours.
    subprocess.run(["omarchy-theme-set-icons"], check=True)
    if active:
        saved["rendered"] = True
        write(record, json.dumps(saved).encode())
    else:
        record.unlink()


if __name__ == "__main__":
    if sys.argv[1:] not in (["on"], ["off"]):
        sys.exit(tr("Usage: icons.py on|off"))
    try:
        switch(sys.argv[1] == "on")
    except (OSError, subprocess.SubprocessError) as error:
        sys.exit(tr("Luna icons: {0}", error))
