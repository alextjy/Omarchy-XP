"""Retire the optional XP initcpio hook and recover earlier installations."""
from pathlib import Path

from . import copy_file, digest, run, tr


boot_assets = Path("/etc/initcpio/omarchy-xp")
boot_files = (
    boot_assets / "boot.png", boot_assets / "blocks.png",
    boot_assets / "LunaBoot.qml", boot_assets / "Splash.qml",
    Path("/etc/initcpio/install/omarchy-xp"),
    Path("/etc/mkinitcpio.conf.d/zz-omarchy-xp.conf"),
)
boot_rebuild = Path("/usr/bin/omarchy-update-boot-splash")


def desktop_only_help():
    return tr("Skip cleanup of the old XP boot screen")


def boot_changes(info):
    # An empty boot map with an inverse plan represents a removed splash.
    return bool(info.get("boot") or info.get("boot_pending") or info.get("boot_upgrade"))


def check_cleanup(info):
    if not info.get("boot"):
        return
    if not boot_rebuild.is_file():
        raise RuntimeError(tr("Check boot splash files and omarchy-update-boot-splash before rebuilding."))
    print(tr("Luna needs sudo to remove the old XP boot screen and rebuild the boot images."), flush=True)
    run("sudo", "-v")


def retire_boot(journal, attempt, previous):
    saved = previous.get("boot", {})
    if not saved:
        return
    # Only fixed targets recorded by the old installer can be removed. Record
    # absences too, so rollback never recreates a previously missing asset.
    before = {}
    for path in boot_files:
        if path.name not in saved:
            continue
        before[path.name] = None
        if path.resolve() != path:
            print(tr("Kept redirected boot path at {0}", path))
        elif path.exists():
            if not path.is_file() or digest(path) != saved[path.name]:
                print(tr("Kept user change at {0}", path))
                continue
            backup = journal.directory / "boot" / path.name
            copy_file(path, backup)
            before[path.name] = digest(backup)
    attempt.update(boot={}, boot_upgrade=before)
    journal.verify_boot_backups(attempt, previous)
    journal.save(attempt)
    # Disable the drop-in before its hook and assets. A retry can restore
    # whichever subset was removed before an interruption.
    for path in reversed(boot_files):
        if before.get(path.name) is None:
            continue
        if path.resolve() != path or digest(path) != before[path.name]:
            raise RuntimeError(tr("Unmanaged boot file or local edits at {0}", path))
        run("sudo", "/usr/bin/rm", "-f", "--", path)
    remove_empty_directory(previous)
    run("sudo", boot_rebuild)


def remove_empty_directory(info):
    if info.get("boot_dir_created") and boot_assets.resolve() == boot_assets and boot_assets.is_dir():
        run("sudo", "/usr/bin/rmdir", "--ignore-fail-on-non-empty", boot_assets)


def uninstall_boot(journal, info):
    if not boot_changes(info):
        return
    # Restore retired assets before re-enabling their hook. Older journals
    # reverse an install, so the drop-in must be removed first.
    before = info.get("boot_upgrade")
    installed = info.get("boot", {})
    pending = info.get("boot_pending", {})
    restoring = before is not None and not installed and not pending
    for path in boot_files if restoring else reversed(boot_files):
        if before is not None and path.name not in before:
            continue
        if path.resolve() != path:
            print(tr("Kept redirected boot path at {0}", path))
            continue
        original = before.get(path.name) if before else None
        actual = digest(path)
        if actual == original:
            continue
        if restoring:
            if path.exists():
                print(tr("Kept user change at {0}", path))
                continue
        elif actual is None:
            continue
        elif actual not in (installed.get(path.name), pending.get(path.name)):
            print(tr("Kept user change at {0}", path))
            continue
        if original is None:
            run("sudo", "/usr/bin/rm", "-f", "--", path)
        else:
            saved = journal.directory / "boot" / path.name
            if saved.resolve() != saved or not saved.is_file() or digest(saved) != original:
                raise RuntimeError(tr("Damaged backup at {0}", saved))
            run("sudo", "/usr/bin/install", "-DTm644", saved, path)
    if not restoring:
        remove_empty_directory(info)
    if restoring or installed:
        run("sudo", boot_rebuild)
    for key in ("boot", "boot_pending", "boot_dir_created", "boot_upgrade"):
        info.pop(key, None)
    journal.save(info)
