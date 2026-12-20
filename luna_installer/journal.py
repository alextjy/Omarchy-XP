"""Durable checkpoints for installation, upgrade and removal."""
from pathlib import Path
import re
import shutil
import tempfile
from uuid import uuid4

from . import copy_file, digest, read_json, write_json, tr


class Journal:
    def __init__(self, home, *, upgrade=False):
        self.home = home
        self.state = home / ".local/state/omarchy"
        self.directory = self.state / "luna-install"
        if upgrade:
            self.directory /= "upgrade"
        self._set_paths()

    def _set_paths(self):
        self.stage = self.directory / "stage"
        self.manifest = self.directory / "changes.json"
        self.backup = self.directory / "backup"
        self.shell = self.directory / "shell.json"

    def rollback_record(self, transaction):
        if not re.fullmatch("[0-9a-f]{32}", transaction):
            raise RuntimeError(tr("No previous version available."))
        record = Journal(self.home)
        record.directory = self.directory / ("rollback-" + transaction)
        record._set_paths()
        return record

    def relative(self, path):
        return str(path.relative_to(self.home))

    def load(self):
        for path in (self.manifest, self.shell, self.backup, self.directory / "boot"):
            if path.resolve() != path:
                raise RuntimeError(tr("Redirected installation record at {0}", path))
        info = read_json(self.manifest)
        if info:
            for field in ("roots", "parents", "original", "changes", "mole"):
                for name in info.get(field, ()):
                    path = Path(name)
                    if not path.parts or path.is_absolute() or ".." in path.parts:
                        raise RuntimeError(tr("Invalid installation record for {0}", name))
            # Older releases used ready plus an optional pending snapshot.
            info.setdefault("phase", "installed" if info.get("ready") else "applying")
        return info

    def save(self, info):
        info["ready"] = info["phase"] == "installed"
        write_json(self.manifest, info)

    def snapshot(self, roots):
        result = {}
        for path in roots:
            if path.parent.resolve() != path.parent:
                raise RuntimeError(tr("Redirected installation path at {0}", path))
            kind = digest(path)
            if kind is None:
                continue
            result[self.relative(path)] = kind
            if kind == "dir":
                result.update(self.snapshot(path.iterdir()))
        return result

    def prepare(self):
        if self.directory.exists() and any(self.directory.iterdir()):
            raise RuntimeError(tr("Unrelated state at {0}", self.directory))
        self.directory.mkdir(mode=0o700, exist_ok=True)
        self.save({"phase": "preparing", "transaction": uuid4().hex})
        self.stage.mkdir()

    def staged(self, path):
        return self.stage / path.relative_to(self.home)

    def begin(self, paths, shell, previous, *, watched=(), **settings):
        """Record destinations and expected content before any live writes."""
        staged = self.snapshot(self.staged(path) for path in paths)
        plan = {str((self.home / name).relative_to(self.stage)): kind for name, kind in staged.items()}
        expected = previous.get("original", {}) | previous.get("changes", {})
        original = {}
        changes = {}
        parents = set()
        for path in [*paths, *watched]:
            for parent in path.parents:
                if parent.exists():
                    break
                parents.add(self.relative(parent))
        for path in watched:
            if path.resolve() != path:
                raise RuntimeError(tr("Redirected settings file at {0}", path))
            if path.is_file():
                name = self.relative(path)
                original[name] = digest(path)
                copy_file(path, self.backup / name)
        for name, applied in plan.items():
            path = self.home / name
            if path.parent.resolve() != path.parent:
                raise RuntimeError(tr("Redirected destination at {0}", path))
            before = digest(path)
            if before is None:
                changes[name] = applied
                continue
            if name in expected and before != expected[name] and before != applied:
                raise RuntimeError(tr("Local edits at {0}. Kept the previous installation.", path))
            if (before == "dir") != (applied == "dir"):
                raise RuntimeError(tr("Conflicting file type at {0}", path))
            original[name] = before
            if before != applied:
                changes[name] = applied
                copy_file(path, self.backup / name)
        if shell.is_file():
            shutil.copy2(shell, self.shell)
        info = dict(settings, phase="applying", transaction=uuid4().hex, shell_path=str(shell.resolve()),
                    roots=[self.relative(p) for p in paths], parents=sorted(parents),
                    original=original, changes=changes)
        self.save(info)
        return info

    def verify(self, info):
        for name, expected in info["changes"].items():
            if digest(self.home / name) != expected:
                raise RuntimeError(tr("Installation did not publish {0}", name))

    def commit_upgrade(self, info, upgrade, applied):
        """Merge only files touched by this release into the first backup."""
        # Keep the inverse write plan until a newer release commits. A retry
        # of the same release must not evict the last distinct version.
        old_record = info.get("rollback")
        if applied.get("version") != info.get("version") or not info.get("version"):
            record = self.rollback_record(applied["transaction"])
            record.directory.mkdir(mode=0o700)
            for path in (upgrade.backup, upgrade.shell, upgrade.directory / "boot"):
                if path.is_dir():
                    shutil.copytree(path, record.directory / path.name)
                elif path.is_file():
                    copy_file(path, record.directory / path.name)
            record.save(dict(applied, phase="installed"))
            previous = dict(info)
            previous.pop("rollback", None)
            write_json(record.directory / "previous.json", previous)
            info["rollback"] = applied["transaction"]
        info["version"] = applied.get("version")
        for name in applied["changes"]:
            if name in info["changes"]:
                continue
            before = applied["original"].get(name)
            if before is not None:
                if before != "dir":
                    target = self.backup / name
                    if target.parent.resolve() != target.parent or digest(upgrade.backup / name) != before:
                        raise RuntimeError(tr("Invalid upgrade backup for {0}", name))
                    copy_file(upgrade.backup / name, target)
                info["original"][name] = before
        info["changes"].update(applied["changes"])
        info["parents"] = sorted(set(info.get("parents", [])) | set(applied["parents"]))
        info.update(transaction=applied["transaction"], roots=applied["roots"],
                    shell_path=applied["shell_path"])
        for key in ("boot", "boot_dir_created"):
            if key in applied:
                info[key] = applied[key]
        self.save(info)
        # If interrupted here, the transaction id identifies a committed update.
        upgrade.discard()
        if old_record and old_record != info.get("rollback"):
            self.rollback_record(old_record).discard()

    def restore(self, info):
        conflicts = None
        # Restore children before removing newly created directories.
        for name, applied in sorted(info["changes"].items(), reverse=True):
            path = self.home / name
            if not path.is_relative_to(self.home) or ".." in Path(name).parts:
                raise RuntimeError(tr("Invalid installation record for {0}", name))
            redirected = path.parent.resolve() != path.parent
            actual = None if redirected else digest(path)
            before = info["original"].get(name)
            if not redirected and actual == before:
                continue
            if before and before != "dir":
                backup = self.backup / name
                if backup.parent.resolve() != backup.parent or digest(backup) != before:
                    raise RuntimeError(tr("Damaged backup at {0}", backup))
            if redirected or actual != applied:
                print(tr("Kept user change at {0}", path))
                if before and before != "dir":
                    if conflicts is None:
                        conflicts = Path(tempfile.mkdtemp(prefix="luna-originals-", dir=self.state))
                        print(tr("Saved conflicting originals in {0}", conflicts))
                    copy_file(backup, conflicts / name)
                continue
            if before == "dir":
                path.mkdir(parents=True, exist_ok=True)
            elif before is not None:
                copy_file(backup, path)
            elif actual == "dir":
                if not any(path.iterdir()):
                    path.rmdir()
            else:
                path.unlink(missing_ok=True)
        for name in sorted(info.get("parents", []), reverse=True):
            path = self.home / name
            if path.is_relative_to(self.home) and path.resolve() == path and path.is_dir() and not any(path.iterdir()):
                path.rmdir()

    def discard(self):
        shutil.rmtree(self.directory)
