"""Coordinate desktop and boot transactions under the CLI session lock."""
import shutil
import sys

from . import run, tr
from .boot import install_boot, plan_boot, uninstall_boot
from .components import Components
from .diagnostics import preflight
from .legacy import adopt
from .releases import verify_update


def revert(desktop, journal, info, previous=None):
    if info["phase"] == "preparing":
        journal.discard()
        return
    desktop.check_integrations(info)
    journal.verify_backups(info, previous)
    # Legacy journals lack a write plan. Keep files whose owner is uncertain.
    info.pop("pending", None)
    info["phase"] = "removing"
    journal.save(info)
    Components(journal).uninstall(info)
    uninstall_boot(journal, info)
    desktop.deactivate(journal, info)
    journal.discard()


def recover(desktop, installed, upgrade, *, desktop_only=False):
    info = installed.load()
    if info.get("phase") == "rolling_back":
        if desktop_only and info.get("boot"):
            raise RuntimeError(tr("Run ./luna install to recover interrupted boot changes."))
        return rollback(desktop, installed, info)
    pending = upgrade.load()
    if "replaces_rollback" in pending:
        unused = (pending["replaces_rollback"] if pending["transaction"] == info.get("transaction")
                  else pending["transaction"])
        if unused and unused != info.get("rollback"):
            record = installed.rollback_record(unused)
            if record.directory.exists():
                record.discard()
    if pending and pending["transaction"] == info.get("transaction"):
        upgrade.discard()
        pending = {}
    for journal, attempt in ((upgrade, pending), (installed, info)):
        if not attempt or attempt["phase"] == "installed":
            continue
        if desktop_only and (attempt.get("boot") or attempt.get("boot_pending")):
            raise RuntimeError(tr("Run ./luna install to recover interrupted boot changes."))
        revert(desktop, journal, attempt, info if journal is upgrade else None)
    return info if info.get("phase") == "installed" else {}


def install(desktop, installed, upgrade, info, args):
    verify_update(desktop, info)
    print(tr("Checking dependencies and storage…"), flush=True)
    preflight(desktop)
    paths = desktop.paths()
    if info:
        # An installed copy can also be used to rebuild native components.
        paths = list(dict.fromkeys([desktop.home / name for name in info["roots"]] + paths))
    desktop.preflight(paths, info)
    if args.adopt_legacy:
        adopt(installed, info, args.adopt_legacy, desktop)
    if info:
        installed.verify_backups(info)
    changes = None if args.desktop_only else plan_boot(info, desktop.source)
    journal = upgrade if info else installed
    try:
        journal.prepare()
        print(tr("Building desktop components…"), flush=True)
        desktop.prepare(journal, installed.directory)
        desktop.preflight(paths, info)
        if run("omarchy-shell", "lock", "isLocked", capture=True).strip() != "false":
            raise RuntimeError(tr("Unlock the session before activating Luna."))
        verify_update(desktop, info)
        print(tr("Activating and checking the desktop…"), flush=True)
        attempt = desktop.remember_desktop(journal, paths, info)
        desktop.activate(journal, attempt)
        journal.verify(attempt)
        install_boot(journal, attempt, changes, desktop.theme, info)
        if info:
            installed.commit_upgrade(info, upgrade, attempt)
        else:
            shutil.rmtree(journal.stage)
            attempt["phase"] = "installed"
            journal.save(attempt)
    except (Exception, KeyboardInterrupt):
        recover(desktop, installed, upgrade)
        print(tr("Run ./luna doctor before retrying."), file=sys.stderr)
        raise
    print(tr("Omarchy XP installed."))


def rollback(desktop, installed, info):
    record, attempt, previous = installed.load_rollback(info)
    desktop.check_integrations(info)
    if info["phase"] != "rolling_back":
        installed.verify_backups(previous)
        record.verify(attempt)
        info["phase"] = "rolling_back"
        installed.save(info)
    uninstall_boot(record, attempt)
    desktop.deactivate(record, attempt)
    for key in ("mole", "packages", "bundles"):
        if key in info:
            previous[key] = info[key]
    installed.save(previous)
    record.discard()
    print(tr("Restored the previous version."))
    return previous
