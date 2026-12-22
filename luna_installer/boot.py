"""Optional early boot splash, constrained to the fixed initcpio paths."""
from pathlib import Path
import shutil
import tomllib

from . import digest, run, tr


boot_assets = Path("/etc/initcpio/omarchy-xp")
boot_files = (
    boot_assets / "boot.png", boot_assets / "blocks.png",
    boot_assets / "LunaBoot.qml", boot_assets / "Splash.qml",
    Path("/etc/initcpio/install/omarchy-xp"),
    Path("/etc/mkinitcpio.conf.d/zz-omarchy-xp.conf"),
)
boot_rebuild = Path("/usr/bin/omarchy-update-boot-splash")


def check_boot_file(path, source, previous):
    if path.parent.resolve() != path.parent or path.is_symlink():
        raise RuntimeError(tr("Redirected boot path at {0}", path))
    actual = digest(path)
    if path.exists() and (not path.is_file() or actual != previous.get(path.name)):
        raise RuntimeError(tr("Unmanaged boot file or local edits at {0}", path))
    if source.resolve() != source or not source.is_file():
        raise RuntimeError(tr("Missing boot resource: {0}", source))
    return actual


def plan_boot(info, root):
    # Check machine-wide conflicts before starting a desktop upgrade.
    stock = Path("/etc/initcpio/install/omarchy-splash")
    if not (stock.is_file() and "/usr/lib/omarchy-splash/ui/" in stock.read_text()
            and boot_rebuild.is_file() and shutil.which("sway") and shutil.which("seatd-launch")
            and "wheel" in run("id", "-Gn", capture=True).split()):
        print(tr("Luna: early boot requires the Quickshell splash and wheel access. Using the desktop startup cover only."))
        return None

    previous = info.get("boot", {})
    changes = {}
    for path in boot_files:
        source = root / "alextjy.luna/boot" / path.name
        actual = check_boot_file(path, source, previous)
        if digest(source) != actual:
            changes[path] = source
    if changes:
        print(tr("Luna needs sudo to install the boot screen and rebuild the boot images."), flush=True)
        run("sudo", "-v")
    return changes


def install_boot(journal, info, changes, theme, previous):
    # Omarchy's theme setter publishes the palette to the ESP before the
    # login copy. The latter also records any failure of the former.
    if changes is None:
        return
    colors = tomllib.loads((theme / "colors.toml").read_text())
    expected = "".join(f"{key}={colors['splash_' + key].lower()}\n"
                       for key in ("background", "foreground", "accent", "error"))
    published = Path("/var/lib/omarchy/login/colors")
    if not published.is_file() or published.read_text() != expected:
        raise RuntimeError(tr("Omarchy could not publish the XP boot colors. Check omarchy-theme-set-splash."))
    if not changes:
        return

    # The desktop build may take minutes. Recheck the entire batch before
    # recording ownership, including files that were absent at preflight.
    before = {path: check_boot_file(path, source, previous.get("boot", {}))
              for path, source in changes.items()}

    # Journal both versions until the last file is in place. Install the
    # drop-in last so a partial first install cannot enable a missing hook.
    info["boot_dir_created"] = previous.get("boot_dir_created", not boot_assets.exists())
    info["boot"] = dict(previous.get("boot", {}))
    if previous:
        # Only paths touched by this upgrade belong to its rollback.
        backup = journal.directory / "boot"
        backup.mkdir()
        for path in changes:
            if path.exists():
                shutil.copy2(path, backup / path.name)
        # A managed file may already have been removed before this repair.
        # Its absence is distinct from losing a backup during the upgrade.
        info["boot_upgrade"] = {path.name: digest(backup / path.name) for path in changes}
    info["boot_pending"] = {path.name: digest(source) for path, source in changes.items()}
    journal.save(info)
    for path, source in changes.items():
        if check_boot_file(path, source, info["boot"]) != before[path]:
            raise RuntimeError(tr("Unmanaged boot file or local edits at {0}", path))
        run("sudo", "/usr/bin/install", "-DTm644", source, path)
        if digest(path) != info["boot_pending"][path.name]:
            raise RuntimeError(tr("Could not install {0}", path))
    info["boot"].update(info.pop("boot_pending"))
    journal.save(info)
    run("sudo", boot_rebuild)


def uninstall_boot(journal, info):
    if not (info.get("boot") or info.get("boot_pending")):
        return
    # Use fixed system paths even when recovering from an interrupted update.
    remove = []
    for path in reversed(boot_files):
        if "boot_upgrade" in info and path.name not in info["boot_upgrade"]:
            continue
        if path.parent.resolve() != path.parent:
            print(tr("Kept redirected boot path at {0}", path))
            continue
        actual = digest(path)
        if actual is None:
            continue
        if actual not in (info.get("boot", {}).get(path.name), info.get("boot_pending", {}).get(path.name)):
            print(tr("Kept user change at {0}", path))
            continue
        saved = journal.directory / "boot" / path.name
        if "boot_upgrade" in info and saved.is_file() and not saved.is_symlink():
            run("sudo", "/usr/bin/install", "-DTm644", saved, path)
        else:
            remove.append(path)
    if remove:
        run("sudo", "/usr/bin/rm", "-f", "--", *remove)
    if info.get("boot_dir_created") and boot_assets.resolve() == boot_assets and boot_assets.is_dir():
        run("sudo", "/usr/bin/rmdir", "--ignore-fail-on-non-empty", boot_assets)
    if info.get("boot"):
        run("sudo", boot_rebuild)
    for key in ("boot", "boot_pending", "boot_dir_created", "boot_upgrade"):
        info.pop(key, None)
    journal.save(info)
