"""Own only the marked lines added to Cua's per-executable compatibility list."""
import os
from pathlib import Path
import re
import stat
import sys
import tempfile
from uuid import uuid4

from . import read_json, tr, write_json


LIMIT = 64 * 1024  # Cua reads at most this many bytes, including comments.


def config_file(home):
    root = Path(os.getenv("XDG_CONFIG_HOME") or home / ".config")
    return root / "cua-driver/hyprland-apps.txt"


def contents(path):
    if not path.is_absolute() or path.resolve() != path:
        raise RuntimeError(tr("Redirected installation path at {0}", path))
    if not path.exists():
        return None
    info = path.stat()
    if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_nlink != 1:
        raise RuntimeError(tr("Kept user change at {0}", path))
    return path.read_bytes().decode("utf-8")


def replace(path, before, after):
    if contents(path) != before:
        raise RuntimeError(tr("Kept user change at {0}", path))
    if after is None:
        path.unlink(missing_ok=True)
        return
    mode = path.stat().st_mode & 0o777 if before is not None else 0o600
    with tempfile.TemporaryDirectory(dir=path.parent) as folder:
        temporary = Path(folder) / "apps"
        with temporary.open("wb") as stream:
            os.fchmod(stream.fileno(), mode)
            stream.write(after.encode())
            stream.flush()
            os.fsync(stream.fileno())
        if contents(path) != before:
            raise RuntimeError(tr("Kept user change at {0}", path))
        os.replace(temporary, path)


def split_list(text, state):
    # A prefix preserves a final line without a newline and all original CRLFs.
    # Keep edits even inside the block. With damaged markers ownership is lost.
    if not text:
        return text, set()
    start = "# Omarchy XP Qt " + state["tag"]
    end = "# End Omarchy XP Qt " + state["tag"]
    lines = text.splitlines(keepends=True)
    markers = [(i, line.rstrip("\r\n")) for i, line in enumerate(lines) if state["tag"] in line]
    if not markers:
        return text, set()
    if [marker for _, marker in markers] != [start, end]:
        raise RuntimeError(tr("Kept user change at {0}", state["file"]))
    first, last = markers[0][0], markers[1][0]
    owned = set(state["added"]) | set(state.get("pending", []))
    kept, found = lines[:first], set()
    for line in lines[first + 1:last]:
        entry = line.rstrip("\r\n")
        if entry in owned:
            owned.remove(entry)
            found.add(entry)
        else:
            kept.append(line)
    return "".join(kept + lines[last + 1:]), found


def directory_id(path):
    info = path.stat()
    return [info.st_dev, info.st_ino]


class AppList:
    def __init__(self, journal):
        self.record = journal.directory / "cua-qt.json"
        if self.record.resolve() != self.record:
            raise RuntimeError(tr("Redirected installation path at {0}", self.record))
        self.path = config_file(journal.home)
        self.state = read_json(self.record)
        if not self.record.exists():
            return
        try:
            self.path = Path(self.state["file"])
            if (not self.path.is_absolute() or self.path.parts[-2:] != ("cua-driver", "hyprland-apps.txt")
                    or not re.fullmatch("[a-f0-9]{32}", self.state["tag"])
                    or self.state["mode"] not in ("auto", "xp")
                    or not isinstance(self.state.get("retry_after", 0), (int, float))
                    or not isinstance(self.state["original"], (str, type(None)))
                    or not isinstance(self.state["driver"], (str, type(None)))
                    or not isinstance(self.state["status"], str)
                    or not isinstance(self.state["added"], list)):
                raise ValueError
            for field in ("added", "pending", "excluded"):
                entries = self.state.get(field, [])
                if not isinstance(entries, list) or any(not p.startswith("/") or not p.isprintable() for p in entries):
                    raise ValueError
        except (KeyError, TypeError, AttributeError, ValueError) as error:
            raise RuntimeError(tr("Invalid installation record for {0}", self.record)) from error

    def enable(self, mode, driver):
        if not self.state:
            original = contents(self.path)
            if original and len(original.encode()) > LIMIT:
                raise RuntimeError(tr("Cua's application list exceeds 64 KiB at {0}", self.path))
            self.state = dict(file=str(self.path), tag=uuid4().hex, original=original, added=[])
        self.state.update(mode=mode, driver=driver, proof=None, status="checking")
        write_json(self.record, self.state)

    def sync(self, paths, status):
        before = contents(self.path)
        base, found = split_list(before, self.state)
        # Respect user deletions, including removal of the entire block.
        # During recovery, only paths common to both plans were certain to
        # have existed at the time of a manual edit.
        expected = set(self.state["added"])
        if "pending" in self.state:
            expected.intersection_update(self.state["pending"])
        excluded = set(self.state.get("excluded", [])) | (expected - found)
        existing = {line.strip() for line in (base or "").splitlines()}
        added = sorted(set(paths) - existing - excluded)
        if base or (before is not None and not found):
            # Once a user takes over the file or directory, keep it even if
            # they later clear the contents.
            self.state.pop("parent_id", None)
            self.state.pop("created_file", None)
        after = base
        if added:
            tag = self.state["tag"]
            entries = "".join(path + "\n" for path in added)
            after = f"# Omarchy XP Qt {tag}\n{entries}# End Omarchy XP Qt {tag}\n" + (base or "")
            if len(after.encode()) > LIMIT:
                raise RuntimeError(tr("Cua's application list exceeds 64 KiB at {0}", self.path))
        elif base == "" and before and self.state.get("created_file"):
            after = None
        self.state["excluded"] = sorted(excluded)
        if after != before:
            if before is None:
                self.state["created_file"] = True
            if after is not None and not self.path.parent.exists():
                self.path.parent.mkdir(mode=0o700, parents=True)
                self.state["parent_id"] = directory_id(self.path.parent)
            # Checkpoint the actual block, including a previous pending rename.
            # A second interruption during recovery must retain its ownership.
            self.state.update(added=sorted(found), pending=added)
            write_json(self.record, self.state)
            replace(self.path, before, after)
        if after is None and self.state.get("parent_id"):
            parent = self.path.parent
            if (parent.is_dir() and directory_id(parent) == self.state["parent_id"]
                    and not any(parent.iterdir())):
                parent.rmdir()
            self.state.pop("parent_id")
        updated = dict(self.state, added=added, status=status)
        updated.pop("pending", None)
        if updated != read_json(self.record):
            write_json(self.record, updated)
        self.state = updated

    def suspend(self, *, remove=False):
        if self.state:
            self.state["proof"] = None
            try:
                self.sync([], "paused")
            except (RuntimeError, UnicodeDecodeError) as error:
                # A replaced file or an edited marker belongs to the user.
                # Leave it intact, even during uninstall or a theme switch.
                print(error, file=sys.stderr)
                self.state["status"] = "paused"
                write_json(self.record, self.state)
            if remove:
                self.record.unlink()
