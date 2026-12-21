"""Configure native Cua input and optional supervised MCP sessions."""
from dataclasses import dataclass
import fcntl
import json
import os
from pathlib import Path
import re
import select
import shutil
import signal
import subprocess
import sys
import time

from . import copy_file, cua_plugin, digest, tr, write_json
from .journal import Journal


def query(env, *command):
    # Probes must never consume MCP input or write to the protocol stream.
    try:
        reply = subprocess.run(command, env=env, stdin=subprocess.DEVNULL, capture_output=True,
                               timeout=2, check=True)
        return json.loads(reply.stdout)
    except (OSError, subprocess.SubprocessError, ValueError):
        return None


def session_environment():
    # An MCP host started outside the desktop may lack both display variables.
    # Respect either hint and never choose between multiple sessions.
    env = os.environ.copy()
    runtime = Path(env.get("XDG_RUNTIME_DIR") or f"/run/user/{os.getuid()}")
    env["XDG_RUNTIME_DIR"] = str(runtime)
    signature = env.get("HYPRLAND_INSTANCE_SIGNATURE")
    display = env.get("WAYLAND_DISPLAY")
    sessions = query(env, "hyprctl", "-j", "instances")
    matches = []
    if not isinstance(sessions, list) or env.get("CUA_INJECT_SOCKET") or env.get("WAYLAND_SOCKET"):
        raise RuntimeError(tr("Start Cua from the intended Hyprland session."))
    for session in sessions:
        if not isinstance(session, dict):
            continue
        instance, name = session.get("instance"), session.get("wl_socket")
        if not isinstance(instance, str) or not instance or not isinstance(name, str) or not name:
            continue
        if (signature and signature != instance) or (display and runtime / display != runtime / name):
            continue
        if (runtime / name).is_socket():
            matches.append((instance, name))
    if len(matches) != 1:
        raise RuntimeError(tr("Start Cua from the intended Hyprland session."))
    env["HYPRLAND_INSTANCE_SIGNATURE"], env["WAYLAND_DISPLAY"] = matches[0]
    if not env.get("DBUS_SESSION_BUS_ADDRESS") and (runtime / "bus").is_socket():
        env["DBUS_SESSION_BUS_ADDRESS"] = f"unix:path={runtime / 'bus'}"
    env.setdefault("OMARCHY_PATH", "/usr/share/omarchy")
    env["CUA_DRIVER_RS_ENABLE_WAYLAND"] = "1"
    # Keep version and telemetry caches out of the user's Driver profile.
    env["CUA_DRIVER_RS_UPDATE_CHECK"] = "0"
    env["CUA_DRIVER_RS_TELEMETRY_ENABLED"] = "0"
    return env


def check_desktop(desktop, env, *, check_shell, event=None):
    # The shell may still be publishing IPC at login or after a relaunch
    # during a theme change. Only a restoration hook can wait for it.
    deadline = time.monotonic() + (8 if event in ("post-boot", "theme-set") else 0)
    while True:
        if not desktop.toggle.is_file() or desktop.current_theme() != desktop.theme.name:
            raise RuntimeError(tr("Activate Omarchy XP before connecting Cua."))
        locked = query(env, "omarchy-shell", "lock", "isLocked") if check_shell else False
        state = query(env, "hyprctl", "-j", "locked")
        if not isinstance(state, dict) or state.get("locked") is not False:
            raise RuntimeError(tr("Run Luna from an unlocked Omarchy session."))
        if locked is False:
            return
        if locked is not None or time.monotonic() >= deadline:
            raise RuntimeError(tr("Run Luna from an unlocked Omarchy session."))
        time.sleep(0.25)


def client_entry(executable, command, env):
    # Keep the official mise/pipx launcher even if a client currently points
    # into site-packages. Both the Python and the Cua version may change.
    entry = Path(executable).absolute()
    for package in entry.parents:
        if package.parent.name != "pipx-cua-driver" or package.name not in ("latest", "global"):
            continue
        launcher = package / "bin/cua-driver"
        if launcher == entry and Path(command).resolve().is_relative_to(package.resolve()):
            return str(launcher)
        manifest = query(env, launcher, "manifest")
        invocation = manifest.get("mcp_invocation") if isinstance(manifest, dict) else None
        if isinstance(invocation, dict) and invocation.get("command") == command:
            return str(launcher)
    return str(entry) if entry.samefile(command) else command


@dataclass(frozen=True)
class Driver:
    command: str
    flags: frozenset[str]
    version: str | None

    @property
    def live_supported(self):
        # The packed desktop and process-locked modes share the live engine.
        return {"--legacy-mcp", "--pid"} <= self.flags

    def mcp_args(self, *, live=False, grant_existing_profile=False):
        args = ["mcp", "--direct"]
        if live:
            if not self.live_supported:
                raise RuntimeError(tr("This Cua Driver does not advertise live MCP support."))
        elif "--legacy-mcp" in self.flags:
            # apps only selects visible windows. Keep list_windows and
            # launch_app discoverable for work on the silent XP workspace.
            args.append("--legacy-mcp")
        if grant_existing_profile:
            if "--grant" not in self.flags:
                raise RuntimeError(tr("This Cua Driver does not advertise --grant."))
            args.extend(["--grant", "existing-profile"])
        return args

    def direct_config(self, *, live=False, grant_existing_profile=False):
        # Inherit the live display and D-Bus on each connection.
        args = self.mcp_args(live=live, grant_existing_profile=grant_existing_profile)
        return {"command": self.command, "args": args, "env": {"CUA_DRIVER_RS_ENABLE_WAYLAND": "1"}}


def probe_driver(driver, env, *, direct_config=False):
    executable = shutil.which(driver) if driver else None
    if not executable:
        raise RuntimeError(tr("Cua Driver was not found. Specify its path with --driver."))
    manifest = query(env, executable, "manifest")
    try:
        command = manifest["mcp_invocation"]["command"]
        native = manifest["features"]["wayland_native"] is True
        mcp = next(tool for tool in manifest["subcommands"] if tool["name"] == "mcp")
        flags = frozenset(arg["name"] for arg in mcp["args"])
        if (native and "--direct" in flags and Path(command).is_absolute()
                and Path(command).is_file() and os.access(command, os.X_OK)):
            if direct_config:
                command = client_entry(executable, command, env)
            return Driver(command, flags, manifest.get("binary_version"))
    except (OSError, TypeError, KeyError, StopIteration):
        pass
    raise RuntimeError(tr("Select a Cua Driver with native Wayland and direct MCP support."))


def check_tool(driver, env, name, arguments):
    """One short-lived check, independent of the agent's own MCP sessions."""
    deadline = time.monotonic() + 5
    with subprocess.Popen([driver.command, *driver.mcp_args()], env=env, stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as child:
        def send(method, params, request_id=None):
            message = dict(jsonrpc="2.0", method=method, params=params)
            if request_id is not None:
                message["id"] = request_id
            child.stdin.write((json.dumps(message) + "\n").encode())
            child.stdin.flush()

        def receive(request_id):
            buffer = b""
            while time.monotonic() < deadline:
                if not select.select([child.stdout], [], [], max(0, deadline - time.monotonic()))[0]:
                    break
                chunk = os.read(child.stdout.fileno(), 65536)
                if not chunk:
                    break
                buffer += chunk
                while b"\n" in buffer:
                    line, _, buffer = buffer.partition(b"\n")
                    reply = json.loads(line)
                    if isinstance(reply, dict) and reply.get("id") == request_id:
                        result = reply.get("result")
                        if isinstance(result, dict) and not result.get("isError"):
                            return result
                        return None
            return None

        try:
            send("initialize", dict(protocolVersion="2025-06-18", capabilities={},
                 clientInfo={"name": "omarchy-xp", "version": "1"}), 1)
            if not receive(1):
                return None
            send("notifications/initialized", {})
            send("tools/call", dict(name=name, arguments=arguments), 2)
            result = receive(2)
            return result.get("structuredContent") if result else None
        finally:
            child.stdin.close()
            try:
                child.wait(timeout=0.5)
            except subprocess.TimeoutExpired:
                child.kill()


def plugin_status(env):
    status = query(env, "hyprctl", "-j", "cua:status")
    if isinstance(status, dict) and status.get("name") == "cua-hyprland-plugin":
        return status
    return {}


def compatible_plugin(status):
    try:
        return (status["abi"]["match"] is True
                and status["keyboard_layout_independent"] is True
                and status["foreground_numlock_compatible"] is True
                and status["ime_popup_guard"] is True
                and isinstance(status["configured"], bool))
    except (KeyError, TypeError):
        return False


def input_ready(status):
    # A newly loaded module advertises its input protocol only after activation.
    channel = status.get("input")
    transport = status.get("transport")
    return (compatible_plugin(status) and status["configured"]
            and isinstance(transport, dict) and transport.get("ready") is True
            and isinstance(channel, dict) and channel.get("protocol") == 3
            and channel.get("test_only") is False and channel.get("transport_ready") is True)


def plugin_absent(env):
    plugins = query(env, "hyprctl", "-j", "plugin", "list")
    return isinstance(plugins, list) and all(
        isinstance(item, dict) and item.get("name") != "cua-hyprland-plugin" for item in plugins)


def input_off(status, env):
    if status:
        transport = status.get("transport")
        channel = status.get("input")
        return (status.get("configured") is False and isinstance(transport, dict)
                and transport.get("ready") is False
                and (channel is None or isinstance(channel, dict) and channel.get("transport_ready") is False))
    return plugin_absent(env)


def run_reload(env):
    try:
        subprocess.run(["hyprctl", "reload"], env=env, capture_output=True, check=True, timeout=4)
    except subprocess.TimeoutExpired as error:
        raise RuntimeError(tr("Could not verify Cua input. Check hyprctl -j cua:status.")) from error


def reload_input(env, enabled):
    # Hyprland queues reloads. The setting and both transports change later.
    run_reload(env)
    deadline = time.monotonic() + 3
    while time.monotonic() < deadline:
        status = plugin_status(env)
        confirmed = input_ready(status) if enabled else input_off(status, env)
        if confirmed:
            return
        time.sleep(0.1)
    raise RuntimeError(tr("Could not verify Cua input. Check hyprctl -j cua:status."))


def check_running_session(desktop, env):
    instances = query(env, "hyprctl", "-j", "instances")
    if not isinstance(instances, list):
        raise RuntimeError(tr("Start Cua from the intended Hyprland session."))
    matches = [item for item in instances if isinstance(item, dict)
               and item.get("instance") == env["HYPRLAND_INSTANCE_SIGNATURE"]]
    if len(matches) != 1:
        raise RuntimeError(tr("Start Cua from the intended Hyprland session."))
    cua_plugin.check_running_compositor(matches[0].get("pid"))
    check_desktop(desktop, env, check_shell=True)


def load_plugin(desktop, env, directory):
    check_running_session(desktop, env)
    if cua_plugin.LOADER.is_file():
        subprocess.run([cua_plugin.LOADER], env=env, capture_output=True, timeout=15)
        status = plugin_status(env)
        if status:
            return status

    # Never load a second copy if an older module still owns this session.
    if not plugin_absent(env):
        raise RuntimeError(tr("Could not verify Cua input. Check hyprctl -j cua:status."))
    module = cua_plugin.build_plugin(directory)
    check_running_session(desktop, env)
    if plugin_absent(env):
        subprocess.run(["hyprctl", "plugin", "load", module], env=env, check=True, timeout=10)
    return plugin_status(env)


def restore_toggle(desktop, journal, info):
    # A migration may have removed the generated toggle. Only recreate the
    # exact file recorded by the installer, never replace a local edit.
    toggle = desktop.toggle
    source = desktop.plugin / "luna.lua"
    name = journal.relative(toggle)
    expected = info.get("changes", {}).get(name, info.get("original", {}).get(name))
    if toggle.resolve() != toggle or not expected or source.resolve() != source:
        raise RuntimeError(tr("Could not verify Cua input. Check hyprctl -j cua:status."))
    if not toggle.exists() and name in info.get("changes", {}) and digest(source) == expected:
        copy_file(source, toggle)
        return True
    if digest(toggle) != expected:
        raise RuntimeError(tr("Kept user change at {0}", toggle))
    return False


def input_preference(preference):
    if preference.is_symlink():
        raise RuntimeError(tr("Redirected installation path at {0}", preference))
    if not preference.exists():
        return None
    saved = preference.read_bytes()
    if saved in (b"true\n", b"false\n") or re.fullmatch(rb'"auto:[a-zA-Z0-9_.-]+"\n', saved):
        return json.loads(saved)
    raise RuntimeError(tr("Kept user change at {0}", preference))


def disable_input(desktop, env, preference):
    # Leave an explicit off preference for a retry if the reload fails.
    write_json(preference, False)
    if desktop.toggle.is_file():
        reload_input(env, False)
    preference.unlink()


def apply_repaired_toggle(desktop, saved):
    # Hyprland unwatches a removed Lua file. Recreating it on disk alone
    # leaves both the per-app launch rules and the input channel disabled.
    try:
        env = session_environment()
        check_running_session(desktop, env)
    except (OSError, RuntimeError) as error:
        # A new login will read the restored file with the new shared libraries.
        print(error, file=sys.stderr)
        return
    if saved == "auto:" + env["HYPRLAND_INSTANCE_SIGNATURE"]:
        reload_input(env, True)
    else:
        run_reload(env)


def set_input(desktop, mode, event=None):
    # The private installation directory survives upgrades and theme changes.
    # Uninstall deletes it after withdrawing Luna's Hyprland configuration.
    journal = Journal(desktop.home)
    preference = journal.directory / "cua-input.json"
    info = journal.load()
    if info.get("phase") != "installed":
        raise RuntimeError(tr("Finish installing Luna before adding components."))
    saved = input_preference(preference)
    automatic = isinstance(saved, str)
    if event:
        if desktop.current_theme() != desktop.theme.name:
            return
        # Session launch rules also serve computer-use-linux on its own.
        # With Cua disabled only repair a missing, installer-owned file.
        if not automatic and desktop.toggle.exists():
            return
        restored = restore_toggle(desktop, journal, info)
        if event == "post-update":
            if restored:
                apply_repaired_toggle(desktop, saved)
            if automatic:
                cua_plugin.build_plugin(journal.directory, prepare_only=True)
            return
        if restored:
            env = session_environment()
            check_desktop(desktop, env, check_shell=True, event=event)
            run_reload(env)
        if not automatic:
            return
        mode = "auto"

    env = session_environment()
    session = "auto:" + env["HYPRLAND_INSTANCE_SIGNATURE"]
    current = saved is True or saved == session
    if mode == "off":
        if automatic and not current:
            preference.unlink()
        elif saved is not None:
            disable_input(desktop, env, preference)
        return
    check_desktop(desktop, env, check_shell=True, event=event)
    status = plugin_status(env)
    if mode == "auto" and not status:
        try:
            status = load_plugin(desktop, env, journal.directory)
        except subprocess.TimeoutExpired as error:
            raise RuntimeError(tr("Could not verify Cua input. Check hyprctl -j cua:status.")) from error
    if not compatible_plugin(status):
        raise RuntimeError(tr("Load the matching plugin with cua-hyprland-plugin-load first."))
    if not current and status["configured"]:
        raise RuntimeError(tr("Cua input is already managed outside XP."))
    requested = session if mode == "auto" else True
    if input_ready(status) and current:
        if saved != requested:
            write_json(preference, requested)
        return
    try:
        write_json(preference, requested)
        reload_input(env, True)
    except (Exception, KeyboardInterrupt):
        if automatic:
            # Retain consent for a retry without granting the failing session.
            write_json(preference, "auto:pending" if current else saved)
            reload_input(env, False)
        else:
            disable_input(desktop, env, preference)
        raise


def relay(child, desktop, env):
    # Leave stdout to Cua. A write of at most PIPE_BUF bytes to a writable
    # pipe won't stall the lock check when the driver is busy.
    pending = b""
    while child.poll() is None:
        reads, writes = ([], [child.stdin]) if pending else ([sys.stdin], [])
        readable, writable, _ = select.select(reads, writes, [], 1)
        if readable:
            pending = os.read(sys.stdin.fileno(), select.PIPE_BUF)
            if not pending:
                child.stdin.close()
                try:
                    return child.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    return 1
            continue
        check_desktop(desktop, env, check_shell=bool(writable))
        if writable:
            sent = child.stdin.write(pending)
            pending = pending[sent:]
    return child.returncode


def run_cua(desktop, args):
    if args.input or args.restore_input or args.qt_keys:
        from . import cua_qt
        from .cua_apps import AppList

        if args.live:
            raise RuntimeError(tr("Use --live with a Cua MCP connection or --print-config."))
        # This synchronous hook runs inside install/rollback. The installer
        # reconciles the final state after committing the manifest.
        if args.restore_input == "theme-set" and os.environ.get("LUNA_THEME_TRANSACTION") == "1":
            return
        runtime = Path(os.environ.get("XDG_RUNTIME_DIR") or f"/run/user/{os.getuid()}")
        with (runtime / "omarchy-luna-install.lock").open("a") as guard:
            # Wait for an in-flight check, then read the latest window/theme
            # state. Dropping the final close event would leave a stale entry.
            fcntl.flock(guard, fcntl.LOCK_EX)
            if args.qt_keys:
                driver = None if args.driver == "cua-driver" else args.driver
                cua_qt.configure(desktop, mode=args.qt_keys, driver=driver)
                print(json.dumps(cua_qt.status(desktop), ensure_ascii=False))
                return
            if args.restore_input == "qt-windows":
                return cua_qt.configure(desktop, event=args.restore_input)
            if args.input == "off" or args.restore_input:
                AppList(Journal(desktop.home)).suspend()
            set_input(desktop, args.input, args.restore_input)
            if args.input != "off":
                cua_qt.configure(desktop, event=args.restore_input)
            return
    env = session_environment()
    check_desktop(desktop, env, check_shell=True)
    driver = probe_driver(args.driver, env, direct_config=args.print_config)
    if args.print_config:
        print(json.dumps(driver.direct_config(live=args.live), indent=2))
        return
    command = [driver.command, *driver.mcp_args(live=args.live)]

    def stop(signum, _frame):
        sys.exit(128 + signum)

    signal.signal(signal.SIGTERM, stop)
    with subprocess.Popen(command, env=env, stdin=subprocess.PIPE, bufsize=0) as child:
        try:
            return relay(child, desktop, env)
        finally:
            if child.poll() is None:
                child.terminate()
                try:
                    child.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    child.kill()
