"""Durable checkpoints for installation, upgrade and removal."""
from enum import Enum, StrEnum, auto
from pathlib import Path
import re
import shutil
import tempfile
from uuid import uuid4

from . import copy_file, digest, read_json, write_json, tr
from .boot import boot_changes


class Phase(StrEnum):
    PREPARING = "preparing"
    APPLYING = "applying"
    INSTALLED = "installed"
    REMOVING = "removing"
    ROLLING_BACK = "rolling_back"


class UpgradeState(Enum):
    ABSENT = auto()
    INTERRUPTED = auto()
    COMMITTED = auto()


def upgrade_state(installed, pending):
    """Only the atomic replacement of the main journal commits an upgrade."""
    if not pending:
        return UpgradeState.ABSENT
    if pending["transaction"] == installed.get("transaction"):
        return UpgradeState.COMMITTED
    return UpgradeState.INTERRUPTED


class Journal:
    def __init__(self, home, *, upgrade=False):
        self.home = home
        self.upgrade = upgrade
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
        if not isinstance(transaction, str) or not re.fullmatch("[0-9a-f]{32}", transaction):
            raise RuntimeError(tr("No previous version available."))
        record = Journal(self.home)
        record.directory = self.directory / ("rollback-" + transaction)
        record._set_paths()
        return record

    def load_rollback(self, info):
        record = self.rollback_record(info.get("rollback", ""))
        plan = record.load()
        previous = record._read_manifest(record.directory / "previous.json")
        if (plan.get("transaction") != info["rollback"] or previous.get("phase") != Phase.INSTALLED
                or any("original" not in data or "changes" not in data for data in (plan, previous))):
            raise RuntimeError(tr("No previous version available."))
        # Older same-version rebuilds could update the main record alone.
        # Never discard ownership of writes missing from the inverse plan.
        if info["phase"] != Phase.ROLLING_BACK and (
                previous["changes"] | plan["changes"] != info.get("changes")
                or plan.get("boot", previous.get("boot", {})) != info.get("boot", {})):
            raise RuntimeError(tr("No previous version available."))
        record.verify_backups(plan, previous)
        return record, plan, previous

    def relative(self, path):
        return str(path.relative_to(self.home))

    def load(self):
        for path in (self.shell, self.backup, self.directory / "boot"):
            if path.resolve() != path:
                raise RuntimeError(tr("Redirected installation record at {0}", path))
        return self._read_manifest(self.manifest)

    def _read_manifest(self, path):
        if path.resolve() != path:
            raise RuntimeError(tr("Redirected installation record at {0}", path))
        if not path.exists():
            return {}
        info = read_json(path)
        invalid = tr("Invalid changes.json. Restore the installation journal from a trusted backup.")
        if not isinstance(info, dict) or not info:
            raise RuntimeError(invalid)
        # Older main records used ready plus an optional pending snapshot.
        # Separate upgrade journals have always required a transaction.
        legacy = Phase.INSTALLED if info.get("ready") else Phase.APPLYING
        try:
            info["phase"] = Phase(info.get("phase", legacy))
        except ValueError:
            raise RuntimeError(invalid) from None
        if self.upgrade and (not info.get("transaction") or info["phase"] in (Phase.INSTALLED, Phase.ROLLING_BACK)):
            raise RuntimeError(invalid)
        if (("transaction" in info and not isinstance(info["transaction"], str))
                or (info.get("version") is not None and not isinstance(info["version"], str))):
            raise RuntimeError(invalid)
        fields = {"roots": list, "parents": list, "original": dict, "changes": dict, "mole": dict, "image_host": dict,
                  "boot": dict, "boot_pending": dict, "boot_upgrade": (dict, list)}
        for field, expected in fields.items():
            if field not in info:
                continue
            if not isinstance(info[field], expected):
                raise RuntimeError(invalid)
            for name in info[field]:
                if not isinstance(name, str):
                    raise RuntimeError(invalid)
                relative = Path(name)
                if (not relative.parts or relative.is_absolute() or ".." in relative.parts
                        or (field.startswith("boot") and name != relative.name)):
                    raise RuntimeError(tr("Invalid installation record for {0}", name))
        return info

    def save(self, info):
        info["ready"] = info["phase"] == Phase.INSTALLED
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
        self.save({"phase": Phase.PREPARING, "transaction": uuid4().hex})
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
        info = dict(settings, phase=Phase.APPLYING, transaction=uuid4().hex, shell_path=str(shell.resolve()),
                    shell_digest=digest(self.shell),
                    roots=[self.relative(p) for p in paths], parents=sorted(parents),
                    original=original, changes=changes)
        self.save(info)
        return info

    def verify(self, info):
        for name, expected in info["changes"].items():
            if digest(self.home / name) != expected:
                raise RuntimeError(tr("Installation did not publish {0}", name))

    def _checked_backup(self, name, before):
        backup = self.backup / name
        if backup.parent.resolve() != backup.parent or digest(backup) != before:
            raise RuntimeError(tr("Damaged backup at {0}", backup))
        return backup

    def verify_backups(self, info, previous=None):
        # Check the complete set before disabling integrations or removing files.
        if "shell_digest" in info and digest(self.shell) != info["shell_digest"]:
            raise RuntimeError(tr("Damaged backup at {0}", self.shell))
        if self.shell.exists() and (not self.shell.is_file() or not isinstance(read_json(self.shell), dict)):
            raise RuntimeError(tr("Damaged backup at {0}", self.shell))
        if "changes" not in info or "original" not in info:
            raise RuntimeError(tr("Invalid changes.json. Restore the installation journal from a trusted backup."))
        for name in info["changes"].keys() & info["original"].keys():
            before = info["original"][name]
            if before != "dir":
                self._checked_backup(name, before)
        if previous is not None:
            self.verify_boot_backups(info, previous)

    def verify_boot_backups(self, info, previous):
        if not boot_changes(info) and not (info.get("boot") == {} and previous.get("boot")):
            return
        # Older upgrade records only listed names. Recover their original
        # digests from the previous installation, before any privileged write.
        original = previous.get("boot", {})
        touched = info.get("boot_upgrade")
        if isinstance(touched, list):
            touched = info["boot_upgrade"] = {name: original.get(name) for name in touched}
        planned = info.get("boot", {}) | info.get("boot_pending", {})
        if not touched:
            raise RuntimeError(tr("Invalid changes.json. Restore the installation journal from a trusted backup."))
        if not planned and info.get("boot") == {}:
            # Every old target needs an inverse entry when retiring the hook.
            valid = original.keys() <= touched.keys()
        else:
            valid = planned.keys() == original.keys() | touched.keys() and all(
                planned[name] == original[name] for name in original.keys() - touched.keys())
        if not valid:
            raise RuntimeError(tr("Invalid changes.json. Restore the installation journal from a trusted backup."))
        for name, before in touched.items():
            saved = self.directory / "boot" / name
            if digest(saved) != before or (before is not None and before != original.get(name)):
                raise RuntimeError(tr("Damaged backup at {0}", saved))

    def _merge_changes(self, info, upgrade, applied):
        """Keep the first pre-write copy of each file and the latest installed digest."""
        for name in applied["changes"]:
            if name in info["changes"]:
                continue
            before = applied["original"].get(name)
            if before is None:
                # An initially identical file may have been removed before
                # Luna ever wrote it. Its old digest has no backup to restore.
                info["original"].pop(name, None)
                continue
            if before != "dir":
                target = self.backup / name
                if target.parent.resolve() != target.parent or digest(upgrade.backup / name) != before:
                    raise RuntimeError(tr("Invalid upgrade backup for {0}", name))
                copy_file(upgrade.backup / name, target)
            info["original"][name] = before
        info["changes"].update(applied["changes"])
        if applied.get("packages"):
            info.setdefault("packages", {}).update(applied["packages"])
        info["parents"] = sorted(set(info.get("parents", [])) | set(applied["parents"]))
        info.update(transaction=applied["transaction"], roots=applied["roots"],
                    shell_path=applied["shell_path"])
        for key in ("boot", "boot_dir_created"):
            if key in applied:
                info[key] = applied[key]

    def _save_rollback(self, info, upgrade, applied):
        # A rebuild can replace binaries and add files without changing VERSION.
        # Compose the inverse writes in a new record so the previous one stays
        # usable until the main journal commits.
        if info.get("version") and info["version"] == applied.get("version"):
            if not info.get("rollback") or not (applied["changes"] or applied.get("boot_upgrade")):
                return
            source, plan, previous = self.load_rollback(info)
        else:
            source = upgrade
            plan = applied
            previous = dict(info)
            previous.pop("rollback", None)

        record = self.rollback_record(applied["transaction"])
        record.directory.mkdir(mode=0o700)
        # Identify both records before copying any data. Recovery can discard
        # the unused one on either side of the atomic manifest replacement.
        upgrade.save(dict(applied, replaces_rollback=info.get("rollback")))
        for path in (source.backup, source.shell, source.directory / "boot"):
            if path.is_dir():
                shutil.copytree(path, record.directory / path.name, symlinks=True)
            elif path.is_file():
                copy_file(path, record.directory / path.name)
        if source is not upgrade:
            record._merge_changes(plan, upgrade, applied)
            for name, before in applied.get("boot_upgrade", {}).items():
                touched = plan.setdefault("boot_upgrade", {})
                if name in touched:
                    continue
                if before is not None:
                    copy_file(upgrade.directory / "boot" / name, record.directory / "boot" / name)
                touched[name] = before
        record.save(dict(plan, phase=Phase.INSTALLED))
        write_json(record.directory / "previous.json", previous)
        info["rollback"] = applied["transaction"]

    def commit_upgrade(self, info, upgrade, applied):
        """Merge the upgrade into the previous version and original backups."""
        upgrade.verify_backups(applied, info)
        old_record = info.get("rollback")
        self._save_rollback(info, upgrade, applied)
        self._merge_changes(info, upgrade, applied)
        if applied.get("boot") == {} and applied.get("boot_upgrade"):
            info.pop("boot", None)
            info.pop("boot_dir_created", None)
        info["version"] = applied.get("version")
        self.save(info)
        # If interrupted here, the transaction id identifies a committed update.
        if old_record and old_record != info.get("rollback"):
            self.rollback_record(old_record).discard()
        upgrade.discard()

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
                backup = self._checked_backup(name, before)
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
