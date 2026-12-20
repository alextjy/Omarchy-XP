"""Coordinate manual and scheduled release checks across taskbars and shell restarts."""
import fcntl
import os
from pathlib import Path
import subprocess
import time

from . import read_json, run, tr, write_json
from .journal import Journal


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
    if not expected:
        return
    if (info.get("version") != expected or desktop.current_theme() != desktop.theme.name
            or (os.getenv("LUNA_UPDATE_AUTO") == "1" and not preferences(desktop.home)[1])):
        raise RuntimeError(tr("Theme or update preferences changed. Check again."))


def install_release(desktop, version, desktop_only, non_interactive, **env):
    # Only the verified package installer takes the installation lock.
    command = ["bash", desktop.source / "install.sh"]
    if version is not None:
        command.extend(["--version", version])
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


def run_update(desktop, args):
    if not (args.check or args.scheduled or args.apply):
        return install_release(desktop, args.version, args.desktop_only, args.non_interactive)
    current = (desktop.source / "VERSION").read_text().strip()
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
        except BlockingIOError:
            return 0
        now = int(time.time() * 1000)
        try:
            previous = read_json(report)
            last = int(previous.get("checkedAt", 0)) if previous.get("current") == current else 0
        except (AttributeError, TypeError, ValueError, OverflowError):
            previous, last = {}, 0
        if args.scheduled:
            minutes, _ = preferences(desktop.home)
            if not minutes or 0 <= now - last < minutes * 60000:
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
            if args.apply and (latest != previous.get("latest") or previous.get("current") != current):
                raise RuntimeError(tr("Theme or update preferences changed. Check again."))
            info = Journal(desktop.home).load()
            if info.get("version") != current or info.get("phase") != "installed":
                raise RuntimeError(tr("Theme or update preferences changed. Check again."))
            data["status"] = "installing"
            write_json(report, data)
            code = install_release(desktop, latest, args.desktop_only or not info.get("boot"),
                                   args.non_interactive or args.scheduled,
                                   LUNA_UPDATE_FROM=current, LUNA_UPDATE_AUTO="1" if args.scheduled else "0")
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
