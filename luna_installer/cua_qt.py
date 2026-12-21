"""Qualify a Qt Widgets runtime on a private window, then track matching clients."""
from collections import Counter
import os
from pathlib import Path
import subprocess
import tempfile
import time

from . import cua, digest, tr
from .cua_apps import AppList, config_file, contents, split_list
from .journal import Journal


LIBRARIES = ("libQt6Core.so.6", "libQt6Gui.so.6", "libQt6Widgets.so.6",
             "libQt6WaylandClient.so.6", "qt6/plugins/platforms/libqwayland.so")
PROBE_CLASS = "org.omarchy.XP.KeyCheck"


def identity(path):
    info = path.stat()
    return [info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns]


def runtime():
    return {str((Path("/usr/lib") / name).resolve(strict=True)): identity(Path("/usr/lib") / name)
            for name in LIBRARIES}


def matches_runtime(maps, libraries, root, *, explorer=False):
    remaining = set(libraries)
    for line in maps:
        fields = line.split(maxsplit=5)
        if len(fields) != 6 or "x" not in fields[1]:
            continue
        name = fields[5].rstrip("\n")
        # Explorer links WebEngineWidgets for the optional Syncthing panel.
        # Even its plain file windows map Quick and WebEngine at startup.
        if "/libQt5Gui" in name or (not explorer and ("/libQt6Quick" in name or "/libQt6WebEngine" in name)):
            return False
        if name in remaining:
            # On Btrfs the device in maps can differ from stat's subvolume
            # device. Check the mapped inode and stat through the client's root.
            if int(fields[4]) != libraries[name][1] or identity(root / name[1:]) != libraries[name]:
                return False
            remaining.remove(name)
    return not remaining


def candidates(clients, libraries, scope, *, explorer=None):
    # The upstream exception applies to an entire executable. A shared
    # interpreter or multiple windows in one Qt process are ambiguous.
    counts = Counter(w.get("pid") for w in clients if w.get("mapped"))
    accepted, refused = set(), set()
    for w in clients:
        pid = w.get("pid")
        if not w.get("mapped") or type(pid) is not int or pid <= 0:
            continue
        proc = Path("/proc") / str(pid)
        name = None
        try:
            exe = (proc / "exe").readlink()
            name = str(exe)
            if scope and exe != scope:
                continue
            if (not exe.is_absolute() or not name.isprintable() or name != name.strip()
                    or name.endswith(" (deleted)") or w.get("class") == PROBE_CLASS
                    or exe.name.startswith(("python", "pypy", "java", "ruby", "perl", "qml", "node",
                                            "quickshell", "wine", "electron", "luna-qt-keys"))):
                continue
            if (w.get("xwayland") is not False or counts[pid] != 1 or proc.stat().st_uid != os.getuid()
                    or not exe.samefile(proc / "exe")):
                refused.add(name)
                continue
            with (proc / "maps").open(errors="replace") as maps:
                compatible = matches_runtime(maps, libraries, proc / "root", explorer=exe == explorer)
                if compatible and exe.samefile(proc / "exe"):
                    accepted.add(name)
                else:
                    refused.add(name)
        except (OSError, ValueError):
            if name:
                refused.add(name)
    return accepted - refused


def send_test(driver, env, pid, window_id):
    # A short-lived native MCP client. Only this test process sees the
    # temporary list. The agent's own MCP connections have no intermediary.
    actions = [{"tool": "press_key", "args": {"key": "F6"}},
               {"tool": "hotkey", "args": {"keys": ["ctrl", "k"]}},
               {"tool": "press_key", "args": {"key": "left"}}]
    result = cua.check_tool(driver, env, "run_steps", {
        "pid": pid, "window_id": window_id, "steps": actions,
        "delivery_mode": "background", "foreground_fallback": False})
    return isinstance(result, dict) and result.get("ok") is True and result.get("executed") == len(actions)


def foreground(env):
    window = cua.query(env, "hyprctl", "-j", "activewindow")
    monitors = cua.query(env, "hyprctl", "-j", "monitors")
    cursor = cua.query(env, "hyprctl", "-j", "cursorpos")
    if not isinstance(window, dict) or not isinstance(monitors, list) or not monitors or not cursor:
        raise RuntimeError(tr("Could not read the current Hyprland window state."))
    workspaces = [m.get("activeWorkspace", {}).get("name") for m in monitors]
    if None in workspaces or "xp-key-check" in workspaces:
        raise RuntimeError(tr("Could not read the current Hyprland window state."))
    return window.get("address"), workspaces, cursor


def qualify(desktop, driver, helper, env, libraries):
    original = foreground(env)
    with tempfile.TemporaryDirectory(dir=env["XDG_RUNTIME_DIR"]) as folder:
        config = Path(folder) / "cua-driver"
        config.mkdir()
        (config / "hyprland-apps.txt").write_text(str(helper) + "\n")
        with subprocess.Popen([helper], env=dict(env, QT_QPA_PLATFORM="wayland"),
                              stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                              stderr=subprocess.DEVNULL) as child:
            try:
                deadline = time.monotonic() + 3
                while time.monotonic() < deadline and child.poll() is None:
                    clients = cua.query(env, "hyprctl", "-j", "clients") or []
                    window = next((w for w in clients if w.get("pid") == child.pid and w.get("mapped")), None)
                    if window:
                        break
                    time.sleep(0.06)
                else:
                    return False
                if (window.get("class") != PROBE_CLASS or window.get("xwayland") is not False
                        or window.get("workspace", {}).get("name") != "xp-key-check"
                        or not window.get("address") or foreground(env) != original):
                    return False
                proc = Path("/proc") / str(child.pid)
                with (proc / "maps").open(errors="replace") as maps:
                    if not matches_runtime(maps, libraries, proc / "root"):
                        return False
                cua.check_desktop(desktop, env, check_shell=True)
                ok = send_test(driver, dict(env, XDG_CONFIG_HOME=folder), child.pid, int(window["address"], 16))
                return ok and child.wait(timeout=1) == 0 and foreground(env) == original
            except subprocess.TimeoutExpired:
                return False
            finally:
                if child.poll() is None:
                    child.kill()


def environment(desktop, env, apps):
    from .computer_use import executable

    if config_file(desktop.home) != apps.path:
        raise RuntimeError(tr("Kept user change at {0}", apps.path))
    plugin = cua.plugin_status(env)
    if not cua.input_ready(plugin):
        raise RuntimeError(tr("Enable Cua input with omarchy-xp cua --input auto first."))
    helper = desktop.state / "luna-files/luna-qt-keys"
    path = executable(apps.state["driver"], "cua-driver", "pipx-cua-driver")
    if not path:
        raise RuntimeError(tr("Cua Driver was not found. Specify its path with --driver."))
    return dict(session=env["HYPRLAND_INSTANCE_SIGNATURE"], plugin=plugin.get("compositor_epoch"),
                qt=runtime(), helper=digest(helper), entry=path, driver=identity(Path(path)))


def current_proof(state, signature):
    if state.get("proof") != signature:
        return False
    # A pipx launcher may be unchanged while its native program was replaced.
    try:
        return identity(Path(state["binary"])) == state.get("binary_id")
    except (OSError, KeyError, TypeError):
        return False


def refresh(desktop, journal, info, env, apps, *, event=None):
    cua.check_desktop(desktop, env, check_shell=True, event=event)
    signature = environment(desktop, env, apps)
    if not current_proof(apps.state, signature):
        # A failed probe may itself have generated a window event. Retry on a
        # later event or an explicit request, without creating a probe loop.
        if event == "qt-windows" and time.time() < apps.state.get("retry_after", 0):
            return
        apps.suspend()
        helper = desktop.state / "luna-files/luna-qt-keys"
        name = journal.relative(helper)
        expected = info.get("changes", {}).get(name, info.get("original", {}).get(name))
        if not expected or helper.resolve() != helper or signature["helper"] != expected:
            raise RuntimeError(tr("Could not verify the XP keyboard test program."))
        cua.check_running_session(desktop, env)
        driver = cua.probe_driver(signature["entry"], env)
        binary_id = identity(Path(driver.command))
        if (not qualify(desktop, driver, helper, env, signature["qt"])
                or identity(Path(driver.command)) != binary_id or environment(desktop, env, apps) != signature):
            raise RuntimeError(tr("The Qt background key test failed."))
        cua.check_desktop(desktop, env, check_shell=True)
        apps.state.update(proof=signature, version=driver.version, binary=driver.command, binary_id=binary_id)
        apps.state.pop("retry_after", None)
    clients = cua.query(env, "hyprctl", "-j", "clients")
    if not isinstance(clients, list):
        raise RuntimeError(tr("Could not read the current Hyprland window state."))
    explorer = desktop.state / "luna-files/luna-files"
    scope = explorer if apps.state["mode"] == "xp" else None
    paths = candidates(clients, signature["qt"], scope, explorer=explorer)
    if str(explorer) in paths:
        name = journal.relative(explorer)
        expected = info.get("changes", {}).get(name, info.get("original", {}).get(name))
        if not expected or explorer.resolve() != explorer or digest(explorer) != expected:
            paths.remove(str(explorer))
    apps.sync(paths, "ready")


def configure(desktop, *, mode=None, driver=None, event=None):
    journal = Journal(desktop.home)
    apps = AppList(journal)
    if mode == "off":
        apps.suspend(remove=True)
        return
    if not apps.state and not mode:
        return
    info = journal.load()
    if info.get("phase") != "installed":
        raise RuntimeError(tr("Finish installing Luna before adding components."))
    if not mode and (desktop.current_theme() != desktop.theme.name or not desktop.toggle.is_file()):
        apps.suspend()
        return
    try:
        env = cua.session_environment()
        saved = cua.input_preference(journal.directory / "cua-input.json")
        if saved is not True and saved != "auto:" + env["HYPRLAND_INSTANCE_SIGNATURE"]:
            if mode:
                raise RuntimeError(tr("Enable Cua input with omarchy-xp cua --input auto first."))
            apps.suspend()
            return
        if mode:
            cua.check_desktop(desktop, env, check_shell=True)
            if driver and "/" in driver:
                driver = str(Path(driver).absolute())
            apps.enable(mode, driver)
        refresh(desktop, journal, info, env, apps, event=event)
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError, KeyboardInterrupt):
        if apps.state:
            apps.state.update(proof=None, retry_after=time.time() + 5)
            apps.sync([], "failed")
        raise


def status(desktop, env=None, *, driver=None):
    apps = AppList(Journal(desktop.home))
    state = apps.state
    if not state:
        return {"mode": "off", "status": "off", "paths": []}
    result = {"mode": state["mode"], "status": state["status"], "paths": [],
              "tested_driver": state.get("version")}
    if state["status"] != "ready":
        return result
    try:
        signature = environment(desktop, env or cua.session_environment(), apps)
        _, found = split_list(contents(apps.path), state)
        matches = current_proof(state, signature) and found == set(state["added"]) and "pending" not in state
        if env is not None:
            matches = (matches and driver is not None and driver.version == state.get("version")
                       and identity(Path(driver.command)) in (state["binary_id"], signature["driver"]))
        if matches:
            result["paths"] = sorted(found)
            return result
    except (OSError, ValueError, RuntimeError):
        pass
    result["status"] = "stale"
    return result


def mark_windows(desktop, windows):
    paths = set(status(desktop)["paths"])
    for window in windows:
        window["xp_qt_listed"] = False
        if paths and not window["xwayland"]:
            try:
                exe = (Path("/proc") / str(window["pid"]) / "exe").readlink()
                window["xp_qt_listed"] = str(exe) in paths
            except OSError:
                pass  # The process may have exited since hyprctl listed it.
