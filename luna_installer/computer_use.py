"""Desktop-side facilities shared by two independent native MCP servers."""
import argparse
from contextlib import contextmanager
import errno
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import socket
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit

from . import cua, cua_qt, tr


ACCESSIBILITY = {"GTK_A11Y": "atspi", "QT_LINUX_ACCESSIBILITY_ALWAYS_ON": "1"}


def add_arguments(commands):
    parser = commands.add_parser("computer-use", help=tr("Use Cua and computer-use-linux together"))
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--print-config", action="store_true", help=tr("Print direct MCP server entries"))
    mode.add_argument("--status", action="store_true", help=tr("Check desktop and computer-use capabilities"))
    mode.add_argument("--windows", action="store_true", help=tr("List windows and logical monitor geometry"))
    mode.add_argument("--terminal", metavar="NAME", help=tr("Open an independent Ghostty and tmux session"))
    mode.add_argument("--browser", nargs="?", const="about:blank", metavar="URL",
                      help=tr("Open a temporary browser with loopback DevTools"))
    mode.add_argument("--app", nargs=argparse.REMAINDER, metavar="COMMAND",
                      help=tr("Launch an accessible app on xp-agent by default (put this option last)"))
    mode.add_argument("--workspace", nargs=3, type=int, metavar=("ID", "PID", "N"),
                      help=tr("Move a background window to workspace N without following it"))
    mode.add_argument("--move", nargs=4, type=int, metavar=("ID", "PID", "X", "Y"),
                      help=tr("Move a floating background window in logical pixels"))
    mode.add_argument("--resize", nargs=4, type=int, metavar=("ID", "PID", "W", "H"),
                      help=tr("Resize a floating background window in logical pixels"))
    parser.add_argument("--driver", metavar="PATH", help=tr("Path to cua-driver"))
    parser.add_argument("--linux", metavar="PATH", help=tr("Path to computer-use-linux"))
    parser.add_argument("--cua-live", action="store_true",
                        help=tr("Add cua-live to --print-config or check Live candidates in --windows"))
    parser.add_argument("--on-screen", action="store_true",
                        help=tr("Place the new window on the current workspace (use before --app)"))
    parser.add_argument("--grant-existing-profile", action="store_true",
                        help=tr("Allow Cua to attach to existing browser profiles in the printed configuration"))
    parser.add_argument("--cwd", type=Path, metavar="DIR", help=tr("Working directory for --terminal"))


def executable(explicit, name, *packages):
    if explicit is not None:
        return shutil.which(explicit)
    data = Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share")
    mise = Path(os.getenv("MISE_DATA_DIR") or data / "mise") / "installs"
    # Keep the package manager's alias in the client, including npm's own shim.
    for package in packages:
        folder = "node_modules/.bin" if package.startswith("npm-") else "bin"
        for alias in ("latest", "global"):
            command = shutil.which(str(mise / package / alias / folder / name))
            if command:
                return command
    return shutil.which(name)


BROWSER_PROFILES = {
    "brave": "BraveSoftware/Brave-Browser",
    "chromium": "chromium",
    "google-chrome-stable": "google-chrome",
}


def browser_profile(env):
    return Path(env["XDG_RUNTIME_DIR"]) / "omarchy-xp-browser"


def browser_executable():
    for name in BROWSER_PROFILES:
        if executable := shutil.which(name):
            return executable
    return None


def guest_browser_name(profile):
    # Chromium's singleton lock points to <hostname>-<pid>. The running
    # browser can predate an XP upgrade or a change in browser preference.
    if profile.is_symlink() or not (profile / "SingletonSocket").is_socket():
        return None
    try:
        host, _, pid = str((profile / "SingletonLock").readlink()).rpartition("-")
        if host != socket.gethostname() or not pid.isdecimal():
            return None
        name = Path(f"/proc/{pid}/exe").readlink().name
    except OSError:
        return None
    if name == "chrome":
        return "google-chrome-stable"
    return name if name in BROWSER_PROFILES else None


@contextmanager
def theme_environment(env):
    """Keep Omarchy's browser policy refresh in the running guest profile."""
    options = {"OMARCHY_THEME_WAIT": "1", "LUNA_THEME_TRANSACTION": "1"}
    runtime = env.get("XDG_RUNTIME_DIR")
    profile = browser_profile(env) if runtime else None
    name = guest_browser_name(profile) if profile else None
    executable = shutil.which(name, path=env.get("PATH")) if name else None
    if not executable:
        yield options
        return

    # Omarchy detects running browsers by process name. A guest alone would
    # otherwise start the default profile and wait for its keyring prompt.
    # Scope the profile flags to this command. Refresh both instances when
    # a regular window is open as well, without redirecting other launches.
    config = env.get("CHROME_CONFIG_HOME") or env.get("XDG_CONFIG_HOME") or Path(env["HOME"]) / ".config"
    default = Path(env.get("CHROME_USER_DATA_DIR") or Path(config) / BROWSER_PROFILES[name])
    with tempfile.TemporaryDirectory(dir=runtime, prefix="xp-retint-") as folder:
        launcher = Path(folder) / name
        launcher.write_text(f"""#!/bin/sh
browser={shlex.quote(str(Path(executable).absolute()))}
guest={shlex.quote(str(profile))}
regular={shlex.quote(str(default))}
if [ "$#" != 2 ] || [ "$1" != --refresh-platform-policy ] || [ "$2" != --no-startup-window ]; then
    exec "$browser" "$@"
fi
if [ -S "$guest/SingletonSocket" ]; then
    XDG_CONFIG_HOME="$guest/config" XDG_CACHE_HOME="$guest/cache" \\
        timeout -k 1 5 "$browser" --user-data-dir="$guest" --password-store=basic "$@"
fi
if [ -S "$regular/SingletonSocket" ]; then
    exec timeout -k 1 5 "$browser" "$@"
fi
""")
        launcher.chmod(0o700)
        yield dict(options, PATH=folder + os.pathsep + env.get("PATH", os.defpath))


def linux_pointer_routes(server, env):
    """Report advertised absolute pointer routes without requesting portal access."""
    if not server:
        return None
    report = cua.query({**env, **server["env"]}, server["command"], "doctor")
    if not isinstance(report, dict):
        return None
    capabilities = report.get("capabilities")
    inputs = capabilities.get("input") if isinstance(capabilities, dict) else None
    if not isinstance(inputs, list):
        return None
    routes = ["abs_pointer"] if "abs_pointer" in inputs else []
    # A keyboard-only portal also appears as "portal" in capabilities.input.
    portals = report.get("portals")
    if "portal" in inputs and isinstance(portals, dict) and all(
            isinstance(portals.get(key), dict) and portals[key].get("ok") is True
            for key in ("remote_desktop", "screencast")):
        routes.append("portal")
    return routes


def connections(args, env):
    servers = {}
    errors = {}
    path = executable(args.driver, "cua-driver", "pipx-cua-driver")
    linux = executable(args.linux, "computer-use-linux", "npm-avifen-computer-use-linux",
                       "npm-agent-sh-computer-use-linux")
    driver = None
    try:
        driver = cua.probe_driver(path, env, direct_config=True)
        servers["cua"] = driver.direct_config(grant_existing_profile=args.grant_existing_profile)
        servers["cua"]["env"].update(ACCESSIBILITY)
        if args.cua_live:
            # The second runtime owns its own views and gets no profile grant.
            servers["cua-live"] = driver.direct_config(live=True)
            servers["cua-live"]["env"].update(ACCESSIBILITY)
    except RuntimeError as error:
        errors["cua"] = str(error)
    if linux:
        servers["computer-use-linux"] = {
            "command": str(Path(linux).absolute()), "args": ["mcp"],
            "env": {
                "COMPUTER_USE_LINUX_HYPRLAND_BACKGROUND": "1",
                "COMPUTER_USE_LINUX_INDICATOR_HIDE_TEXT": "1",
                "COMPUTER_USE_LINUX_DEVTOOLS": str(browser_profile(env) / "DevToolsActivePort"),
            },
        }
    else:
        errors["computer-use-linux"] = tr("computer-use-linux was not found. Specify its path with --linux.")
    return servers, errors, driver


def live_candidates(windows, path, env):
    driver = cua.probe_driver(path, env)
    if not driver.live_supported:
        raise RuntimeError(tr("This Cua Driver does not advertise live MCP support."))
    # Use Cua's own on-screen flag. Even on the current workspace a window
    # may be hidden. Live's apps tool selects a process, not a window.
    data = cua.check_tool(driver, env, "list_windows", {"on_screen_only": True})
    if not isinstance(data, dict) or not isinstance(data.get("windows"), list):
        raise RuntimeError(tr("Could not read visible windows from Cua."))
    visible = {(w.get("pid"), w.get("window_id")) for w in data["windows"]
               if isinstance(w, dict) and w.get("is_on_screen") is True}
    for window in windows:
        window["cua_live_candidate"] = (window["pid"], window["id"]) in visible


def launch_app(argv, env, *, on_screen):
    executable = shutil.which(argv[0]) if argv else None
    if not executable or any(not value.isprintable() for value in argv):
        raise RuntimeError(tr("Specify an executable and its arguments after --app."))
    # Hyprland tracks the launched PID for the first window. Quote the shell
    # arguments first, then encode the resulting single Lua string.
    command = ["/usr/bin/env", *(f"{key}={value}" for key, value in ACCESSIBILITY.items()),
               str(Path(executable).absolute()), *argv[1:]]
    literal = json.dumps("exec " + shlex.join(command), ensure_ascii=False)
    workspace = "" if on_screen else 'workspace="name:xp-agent silent", '
    dispatch = f'hl.dsp.exec_cmd({literal}, {{ {workspace}no_initial_focus=true, float=true }})'
    try:
        result = subprocess.run(["hyprctl", "dispatch", dispatch], env=env, capture_output=True,
                                timeout=4, text=True, check=True)
        if result.stdout.strip() == "ok":
            return
    except subprocess.SubprocessError as error:
        raise RuntimeError(tr("Could not confirm app launch. Refresh the window list.")) from error
    raise RuntimeError(tr("Could not confirm app launch. Refresh the window list."))


def cleanup_terminal(folder, owned):
    if not folder.is_dir() or folder.is_symlink() or not os.path.samestat(folder.stat(), owned):
        return
    # tmux can leave a socket after exit. Preserve a detached live server.
    endpoint = folder / "tmux"
    if not endpoint.is_symlink() and endpoint.is_socket():
        with socket.socket(socket.AF_UNIX) as probe:
            probe.settimeout(1)
            if probe.connect_ex(str(endpoint)) == errno.ECONNREFUSED:
                endpoint.unlink(missing_ok=True)
    if not any(folder.iterdir()):
        folder.rmdir()


def terminal(name, directory, env):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,31}", name):
        raise RuntimeError(tr("Use a short terminal name with letters, digits, underscores or hyphens."))
    ghostty, tmux = shutil.which("ghostty"), shutil.which("tmux")
    if not ghostty or not tmux:
        raise RuntimeError(tr("The XP terminal requires Ghostty and tmux."))
    directory = directory.resolve(strict=True)
    if not directory.is_dir():
        raise RuntimeError(tr("Invalid working directory at {0}", directory))
    # One private server per task. A name collision must never attach to a
    # running program, even if the launcher itself runs from inside tmux.
    env.pop("TMUX", None)
    env.pop("TMUX_PANE", None)
    folder = Path(env["XDG_RUNTIME_DIR"]) / ("omarchy-xp-terminal-" + name)
    try:
        folder.mkdir(mode=0o700)
    except FileExistsError as error:
        raise RuntimeError(tr("This XP terminal name is in use. Choose a different name.")) from error
    owned = folder.stat()
    endpoint = folder / "tmux"
    try:
        return subprocess.call([
            ghostty, "--gtk-single-instance=false", "--class=org.omarchy.XP.Ghostty",
            "--title=XP · " + name, "--working-directory=" + str(directory),
            "-e", tmux, "-u", "-S", str(endpoint), "-f", "/dev/null", "new-session", "-s", name,
        ], env=env)
    finally:
        cleanup_terminal(folder, owned)


def browser(url, env):
    if url != "about:blank":
        parsed = urlsplit(url)
        if parsed.scheme not in ("http", "https") or not parsed.hostname or not url.startswith(("http://", "https://")):
            raise RuntimeError(tr("Enter an HTTP or HTTPS address for the XP browser."))
    executable = browser_executable()
    if not executable:
        raise RuntimeError(tr("The XP browser requires Brave, Chromium or Google Chrome."))
    profile = browser_profile(env)
    # Never attach to or clean an existing profile. Only this invocation
    # owns the temporary directory, until the browser exits.
    try:
        profile.mkdir(mode=0o700)
    except FileExistsError as error:
        raise RuntimeError(tr("The XP browser profile is already in use at {0}", profile)) from error
    owned = profile.stat()
    try:
        # A disposable guest must not request the user's desktop keyring.
        return subprocess.call([
            executable, "--user-data-dir=" + str(profile), "--no-first-run", "--no-default-browser-check",
            "--guest", "--password-store=basic", "--disable-background-mode",
            "--force-renderer-accessibility", "--ozone-platform=wayland",
            "--class=omarchy-xp-browser", "--remote-debugging-address=127.0.0.1",
            "--remote-debugging-port=0", url
        ], env=dict(env, XDG_CONFIG_HOME=str(profile / "config"), XDG_CACHE_HOME=str(profile / "cache")))
    finally:
        if not profile.is_symlink() and profile.exists() and os.path.samestat(profile.stat(), owned):
            shutil.rmtree(profile)


def run_computer_use(desktop, args):
    if args.cwd is not None and args.terminal is None:
        raise RuntimeError(tr("Use --cwd with --terminal."))
    if args.grant_existing_profile and not args.print_config:
        raise RuntimeError(tr("Use --grant-existing-profile with --print-config."))
    if args.cua_live and not (args.print_config or args.windows):
        raise RuntimeError(tr("Use --cua-live with --print-config or --windows."))
    if args.on_screen and args.app is None:
        raise RuntimeError(tr("Use --on-screen before --app."))
    env = cua.session_environment()
    cua.check_desktop(desktop, env, check_shell=True)
    if args.print_config or args.status:
        servers, errors, driver = connections(args, env)
        if args.print_config:
            require_cua = args.driver is not None or args.grant_existing_profile or args.cua_live
            if (not servers or (require_cua and "cua" in errors)
                    or (args.linux is not None and "computer-use-linux" in errors)):
                raise RuntimeError(" ".join(errors.values()))
            for reason in errors.values():
                print(reason, file=sys.stderr)
            result = {"mcpServers": servers}
        else:
            result = {
                "commands": {name: config["command"] for name, config in servers.items()},
                "errors": errors,
                "cua_version": driver.version if driver else None,
                "cua_live_supported": driver is not None and driver.live_supported,
                "cua_input_v3": cua.input_ready(cua.plugin_status(env)),
                "cua_qt_keys": cua_qt.status(desktop, env, driver=driver),
                "linux_pointer_routes": linux_pointer_routes(servers.get("computer-use-linux"), env),
                "grim": shutil.which("grim"),
                "terminal": all(shutil.which(tool) for tool in ("ghostty", "tmux")),
                "browser": browser_executable(),
                "devtools_file": (browser_profile(env) / "DevToolsActivePort").is_file(),
                "skill_registered": (desktop.skill / "SKILL.md").is_file(),
            }
    elif args.terminal is not None:
        return terminal(args.terminal, args.cwd or desktop.home, env)
    elif args.browser is not None:
        return browser(args.browser, env)
    elif args.app is not None:
        return launch_app(args.app, env, on_screen=args.on_screen)
    else:
        from .computer_windows import window_command
        result = window_command(args, env)
        if args.windows:
            cua_qt.mark_windows(desktop, result["windows"])
            if args.cua_live:
                path = executable(args.driver, "cua-driver", "pipx-cua-driver")
                live_candidates(result["windows"], path, env)
    print(json.dumps(result, indent=2, ensure_ascii=False))
