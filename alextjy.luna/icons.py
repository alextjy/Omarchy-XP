"""Use Omarchy's original application icons for the lifetime of the Luna theme."""
import fcntl
import json
import os
from pathlib import Path
import subprocess
import sys

from luna_i18n import tr
from luna_state import atomic_output, atomic_write, record_is_current


state = Path.home() / ".local/state/omarchy"
selection = state / "current/icons.name"
record = state / "luna-icons.json"
original_icons = b"original\n"


def write_selection(value, activation=None):
    with atomic_output(selection) as output:
        output.write(value)
        if activation is not None:
            # Record the new mtime before publishing the choice so a retry
            # can distinguish our write from a later user pick.
            output.flush()
            activation["applied"] = os.fstat(output.fileno()).st_mtime_ns
            atomic_write(record, json.dumps(activation))


def selection_action(active, saved, current, stamp):
    if saved is None:
        return "select" if active else "keep"
    managed = current == original_icons and saved.get("applied", stamp) == stamp
    if not active:
        return "restore" if managed else "release"
    if saved.get("restoring"):
        # Re-entering before the old choice was restored keeps the first backup.
        return "render" if managed else "select"
    if saved.get("rendered"):
        return "keep"
    if managed:
        return "render"
    # Older records acquired an applied stamp only after replacement.
    original = current.hex() if current is not None else None
    if original == saved["original"] and ("applied" not in saved or
                                          ("before" in saved and saved["before"] == stamp)):
        return "select"
    return "keep"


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
        action = selection_action(active, saved, current, stamp)
        if action == "keep":
            return
        if active:
            if action == "select":
                saved = {"original": current.hex() if current is not None else None, "before": stamp}
            else:
                saved.pop("restoring", None)
                saved.pop("rendered", None)
            if current == original_icons:
                saved["applied"] = stamp
                atomic_write(record, json.dumps(saved))
            else:
                write_selection(original_icons, saved)
        else:
            saved.pop("rendered", None)
            atomic_write(record, json.dumps(dict(saved, restoring=True)))
            if action == "restore":
                if saved["original"] is None:
                    selection.unlink()
                elif current.hex() != saved["original"]:
                    write_selection(bytes.fromhex(saved["original"]))

        # The renderer needs the same lock. Pin this record across the gap
        # so a late completion cannot commit or remove a newer activation.
        with record.open("rb") as pending:
            fcntl.flock(guard, fcntl.LOCK_UN)
            subprocess.run(["omarchy-theme-set-icons"], check=True)
            fcntl.flock(guard, fcntl.LOCK_EX)
            if not record_is_current(pending):
                return
            if active:
                saved["rendered"] = True
                atomic_write(record, json.dumps(saved))
            else:
                record.unlink()


if __name__ == "__main__":
    if sys.argv[1:] not in (["on"], ["off"]):
        sys.exit(tr("Usage: icons.py on|off"))
    try:
        switch(sys.argv[1] == "on")
    except (OSError, subprocess.SubprocessError) as error:
        sys.exit(tr("Luna icons: {0}", error))
