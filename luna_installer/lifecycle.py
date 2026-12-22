"""Coordinate desktop and boot transactions under the CLI session lock."""
import shutil
import subprocess
import sys

from . import run, tr
from .boot import boot_changes, check_cleanup, retire_boot, uninstall_boot
from .components import Components
from .diagnostics import preflight
from .cua_apps import AppList
from .journal import Phase, UpgradeState, upgrade_state
from .legacy import adopt
from .releases import verify_update
from . import widgets


def resume_input(desktop, installed):
    # Theme hooks inside an installation cannot take the lock. Reconcile
    # once the new (or restored) executable and its manifest are both live.
    qt = (installed.directory / "cua-qt.json").exists()
    if not qt and not (installed.directory / "cua-input.json").exists():
        return
    try:
        if qt and not (desktop.state / "luna-files/luna-qt-keys").is_file():
            AppList(installed).suspend(remove=True)
            return
        from . import cua, cua_qt
        cua.set_input(desktop, None, "theme-set")
        if qt:
            cua_qt.configure(desktop, event="theme-set")
    except (RuntimeError, ValueError, OSError, subprocess.SubprocessError) as error:
        print(error, file=sys.stderr)


def revert(desktop, journal, info, previous=None):
    if info["phase"] == Phase.PREPARING:
        journal.discard()
        return
    desktop.check_integrations(info)
    journal.verify_backups(info, previous)
    AppList(journal).suspend()
    # Legacy journals lack a write plan. Keep files whose owner is uncertain.
    info.pop("pending", None)
    info["phase"] = Phase.REMOVING
    journal.save(info)
    desktop.restore_input()
    Components(journal).uninstall(info)
    uninstall_boot(journal, info)
    if journal.directory.name == "luna-install" and info.get("uninstall_widgets"):
        with widgets.widget_lock(desktop.home):
            widgets.packages.manage_skill(desktop.home, "remove")
    desktop.deactivate(journal, info)
    journal.discard()


def recover(desktop, installed, upgrade, *, desktop_only=False, rollback_requested=False):
    info = installed.load()
    if info.get("phase") == Phase.ROLLING_BACK:
        if desktop_only and (boot_changes(info) or boot_changes(installed.load_rollback(info)[1])):
            raise RuntimeError(tr("Run ./luna install to recover interrupted boot changes."))
        return rollback(desktop, installed, info)
    pending = upgrade.load()
    state = upgrade_state(info, pending)
    if "replaces_rollback" in pending:
        unused = pending["replaces_rollback"] if state is UpgradeState.COMMITTED else pending["transaction"]
        if unused and unused != info.get("rollback"):
            record = installed.rollback_record(unused)
            if record.directory.exists():
                record.discard()
    if state is UpgradeState.COMMITTED:
        upgrade.discard()
        resume_input(desktop, installed)
        pending = {}
    for journal, attempt in ((upgrade, pending), (installed, info)):
        if not attempt or attempt["phase"] == Phase.INSTALLED:
            continue
        if desktop_only and boot_changes(attempt):
            raise RuntimeError(tr("Run ./luna install to recover interrupted boot changes."))
        revert(desktop, journal, attempt, info if journal is upgrade else None)
        if journal is upgrade and info.get("phase") == Phase.INSTALLED:
            resume_input(desktop, installed)
    current = info if info.get("phase") == Phase.INSTALLED else {}
    if rollback_requested:
        return rollback(desktop, installed, current)
    return current


def install(desktop, installed, upgrade, info, args):
    verify_update(desktop, info)
    print(tr("Checking dependencies and storage…"), flush=True)
    preflight(desktop)
    paths = desktop.paths()
    if args.agent_skill or str(desktop.skill.relative_to(desktop.home)) in info.get("roots", ()):
        paths.extend(desktop.skills)
    if info:
        # An installed copy can also be used to rebuild native components.
        paths = list(dict.fromkeys([desktop.home / name for name in info["roots"]] + paths))
    desktop.preflight(paths, info)
    if args.adopt_legacy:
        adopt(installed, info, args.adopt_legacy, desktop)
    if info:
        installed.verify_backups(info)
    if not args.desktop_only:
        check_cleanup(info)
    journal = upgrade if info else installed
    try:
        journal.prepare()
        print(tr("Building desktop components…"), flush=True)
        desktop.prepare(journal, installed.directory, register_skill=desktop.skill in paths)
        desktop.preflight(paths, info)
        if run("omarchy-shell", "lock", "isLocked", capture=True).strip() != "false":
            raise RuntimeError(tr("Unlock the session before activating Luna."))
        verify_update(desktop, info)
        print(tr("Activating and checking the desktop…"), flush=True)
        attempt = desktop.remember_desktop(journal, paths, info)
        Components(journal).ensure_packages(attempt, "fcitx5-rime", "rime-luna-pinyin", "python-yaml")
        if info:
            AppList(installed).suspend()
        desktop.activate(journal, attempt)
        journal.verify(attempt)
        if not args.desktop_only:
            retire_boot(journal, attempt, info)
        if info:
            installed.commit_upgrade(info, upgrade, attempt)
        else:
            shutil.rmtree(journal.stage)
            attempt["phase"] = Phase.INSTALLED
            journal.save(attempt)
    except (Exception, KeyboardInterrupt):
        recover(desktop, installed, upgrade)
        print(tr("Run ./luna doctor before retrying."), file=sys.stderr)
        raise
    resume_input(desktop, installed)
    print(tr("Omarchy XP installed."))


def rollback(desktop, installed, info):
    record, attempt, previous = installed.load_rollback(info)
    desktop.check_integrations(info)
    if info["phase"] != Phase.ROLLING_BACK:
        installed.verify_backups(previous)
        record.verify(attempt)
        info["phase"] = Phase.ROLLING_BACK
        installed.save(info)
    AppList(installed).suspend()
    desktop.restore_input()
    Components(record).uninstall(attempt)
    uninstall_boot(record, attempt)
    desktop.deactivate(record, attempt)
    for key in ("mole", "image_host", "packages", "bundles"):
        if key in info:
            previous[key] = info[key]
    for name in attempt.get("packages", {}):
        previous["packages"].pop(name, None)
    installed.save(previous)
    record.discard()
    resume_input(desktop, installed)
    print(tr("Restored the previous version."))
    return previous
