"""Coordinate manual and scheduled release checks across taskbars and shell restarts."""
import fcntl
import os
from pathlib import Path
import subprocess
import time

from . import read_json, run, tr, write_json
from .journal import Journal, Phase


def preferences(home):
    config = Path(os.getenv("XDG_CONFIG_HOME") or home / ".config")
    settings = read_json(config / "omarchy/luna-settings.json")
    minutes = settings.get("themeUpdateMinutes") if isinstance(settings, dict) else None
    if type(minutes) is not int or not 15 <= minutes <= 10080:
        return 0, False
    return minutes, settings.get("themeAutoInstall") is True


def verify_update(desktop, info):
    # Re-check under the install lock, including after a long native build.
    expected = os.getenv("LUNA_UPDATE_FROM")
    if expected is None:
        return
    # Only the taskbar requires Luna to remain the active theme.
    auto = os.getenv("LUNA_UPDATE_AUTO")
    if ((info.get("version") or "") != expected
            or (auto is not None and (not info or desktop.current_theme() != desktop.theme.name))
            or (auto == "1" and not preferences(desktop.home)[1])):
        raise RuntimeError(tr("Theme or update preferences changed. Check again."))


def install_release(desktop, version, desktop_only, non_interactive, **env):
    # Only the verified package installer takes the installation lock.
    command = ["bash", desktop.source / "install.sh", "--version", version]
    if desktop_only:
        command.append("--desktop-only")
    if non_interactive:
        command.append("--non-interactive")
    return subprocess.call(command, env=dict(os.environ, **env))


def check(desktop, current):
    try:
        return subprocess.check_output(["bash", desktop.source / "install.sh", "--check", current],
                                       text=True, timeout=75).strip()
    except (subprocess.TimeoutExpired, subprocess.CalledProcessError) as error:
        raise RuntimeError(tr("Could not check for theme updates.")) from error


def previous_report(path, current, now):
    # Only a report the taskbar can display may delay a check or identify
    # the version the user confirmed.
    try:
        data = read_json(path)
    except ValueError:
        return {}
    if not isinstance(data, dict) or data.get("current") != current:
        return {}
    checked = data.get("checkedAt")
    if type(checked) is not int or not 0 < checked <= now:
        return {}
    if data.get("status") not in ("available", "current", "checking", "installing", "failed"):
        return {}
    if not isinstance(data.get("latest", ""), str) or (data["status"] == "available" and not data.get("latest")):
        return {}
    return data


def run_update(desktop, args):
    if args.version is not None:
        return install_release(desktop, args.version, args.desktop_only, args.non_interactive)
    installed = Journal(desktop.home)
    recorded = installed.load().get("version")
    current = recorded or (desktop.source / "VERSION").read_text().strip()
    if not (args.check or args.scheduled or args.apply):
        latest = check(desktop, current)
        if latest == current:
            print(current)
            return 0
        return install_release(desktop, latest, args.desktop_only, args.non_interactive,
                               LUNA_UPDATE_FROM=recorded or "")
    runtime = os.getenv("XDG_RUNTIME_DIR")
    if not runtime:
        if args.check:
            print(check(desktop, current))
            return 0
        raise RuntimeError(tr("Run Luna from a logged-in Omarchy session."))
    report = Path(runtime) / "alextjy.luna-release.json"
    with report.with_suffix(".lock").open("a") as guard:
        try:
            fcntl.flock(guard, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as error:
            if args.scheduled:
                return 0
            raise RuntimeError(tr("Luna is busy. Retry after the current operation.")) from error
        now = int(time.time() * 1000)
        previous = previous_report(report, current, now)
        if args.scheduled:
            minutes, _ = preferences(desktop.home)
            if not minutes or now - previous.get("checkedAt", 0) < minutes * 60000:
                return 0
        if not args.check and (desktop.current_theme() != desktop.theme.name
                               or run("omarchy-shell", "lock", "isLocked", capture=True).strip() != "false"):
            return 0
        data = {"checkedAt": now, "current": current, "status": "checking"}
        write_json(report, data)
        try:
            latest = check(desktop, current)
            data.update(latest=latest, status="available" if latest != current else "current")
            if args.check:
                print(latest)
                return 0
            if latest == current:
                return 0
            if args.scheduled and not preferences(desktop.home)[1]:
                if latest != previous.get("latest"):
                    subprocess.run(["omarchy-notification-send", "Omarchy XP",
                                    tr("Theme update available: {0}", latest)], check=False)
                return 0
            if args.apply and latest != previous.get("latest"):
                raise RuntimeError(tr("Theme or update preferences changed. Check again."))
            info = installed.load()
            # VERSION is a comparison fallback, never a value read from a legacy journal.
            if info.get("version") != recorded or info.get("phase") != Phase.INSTALLED:
                raise RuntimeError(tr("Theme or update preferences changed. Check again."))
            data["status"] = "installing"
            write_json(report, data)
            code = install_release(desktop, latest, args.desktop_only or not info.get("boot"),
                                   args.non_interactive or args.scheduled,
                                   LUNA_UPDATE_FROM=recorded or "", LUNA_UPDATE_AUTO="1" if args.scheduled else "0")
            data["status"] = "failed" if code else "current"
            if not code:
                data["current"] = latest
            return code
        except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError):
            data["status"] = "failed"
            raise
        finally:
            if args.check or (desktop.theme.exists() and desktop.current_theme() == desktop.theme.name):
                write_json(report, data)
