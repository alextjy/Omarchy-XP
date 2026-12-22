"""Exercise the MCP entry point with disposable session and driver endpoints."""
from contextlib import chdir
import json
import os
from pathlib import Path
import select
import shutil
import socket
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from luna_installer import copy_file, digest
from luna_installer.desktop import Desktop
from luna_installer.journal import Journal
from luna_installer.cua import input_ready, set_input
from luna_installer.computer_use import theme_environment
from luna_installer import cua_plugin


ROOT = Path(__file__).resolve().parents[1]


class CuaTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.home = Path(scratch.name)
        self.env = {"HOME": str(self.home), "PATH": f"{self.home}:/usr/bin",
                    "XDG_RUNTIME_DIR": str(self.home)}
        desktop = Desktop(ROOT, self.home)
        desktop.toggle.parent.mkdir(parents=True)
        desktop.toggle.touch()
        self.theme = desktop.state / "current/theme.name"
        self.theme.parent.mkdir(parents=True)
        self.theme.write_text(desktop.theme.name)
        for name in ("wayland-1", "wayland-2", "bus"):
            endpoint = socket.socket(socket.AF_UNIX)
            self.addCleanup(endpoint.close)
            with chdir(self.home):  # Keep AF_UNIX names short in deep worktrees.
                endpoint.bind(name)
        self.sessions = self.home / "instances"
        self.sessions.write_text('[{"instance":"one","wl_socket":"wayland-1"}]')
        self.lock = self.home / "locked"
        self.lock.write_text('{"locked":false}')
        self.script("hyprctl", 'cat "$HOME/$2"')
        self.script("omarchy-shell", "echo false")
        self.manifest = {"mcp_invocation": {"command": str(self.home / "native")},
                         "features": {"wayland_native": True},
                         "subcommands": [{"name": "mcp", "args": [{"name": "--direct"}]}]}
        self.script("cua-driver", f"""test "$1" = manifest
echo '{json.dumps(self.manifest)}'""")
        self.script("native", """test "$*" = 'mcp --direct'
test "$WAYLAND_DISPLAY" = wayland-1
test "$HYPRLAND_INSTANCE_SIGNATURE" = one
test "$DBUS_SESSION_BUS_ADDRESS" = "unix:path=$HOME/bus"
test "$CUA_DRIVER_RS_ENABLE_WAYLAND" = 1
exec cat""")

    def script(self, name, body):
        path = self.home / name
        path.write_text("#!/bin/sh\nset -eu\n" + body + "\n")
        path.chmod(0o700)

    def invoke(self, *args, **env):
        return subprocess.run([ROOT / "luna", "cua", *args], env={**self.env, **env},
                              input=b"request\n" * 1024, capture_output=True, timeout=5)

    def computer_use(self, *args):
        return subprocess.run([ROOT / "luna", "computer-use", *args], env=self.env,
                              capture_output=True, timeout=6, text=True)

    def test_direct_pair_uses_mise_aliases_and_limits_access_to_the_requested_profile_mode(self):
        mise = self.home / ".local/share/mise/installs"
        driver = mise / "pipx-cua-driver/latest/bin/cua-driver"
        driver.parent.mkdir(parents=True)
        native = driver.parent.parent / "native"
        self.script(native, "exit 0")
        self.manifest["mcp_invocation"]["command"] = str(native)
        self.manifest["subcommands"][0]["args"].append({"name": "--grant"})
        self.script(driver, f"echo '{json.dumps(self.manifest)}'")
        for package in ("agent-sh", "avifen"):
            folder = mise / f"npm-{package}-computer-use-linux"
            for version in ("first", "next"):
                binary = folder / version / "node_modules/.bin/computer-use-linux"
                binary.parent.mkdir(parents=True)
                self.script(binary, f'echo "{version} $*"')
                latest = folder / "latest"
                latest.unlink(missing_ok=True)
                latest.symlink_to(binary.parents[2])
                if version == "first":
                    result = self.computer_use("--print-config")
                    self.assertEqual(result.returncode, 0, result.stderr)
                    entries = json.loads(result.stdout)["mcpServers"]
                    self.assertEqual(set(entries), {"cua", "computer-use-linux"})
                    self.assertEqual(entries["cua"]["command"], str(driver))
                    self.assertEqual(entries["cua"]["args"], ["mcp", "--direct"])
                    self.assertEqual(entries["cua"]["env"]["QT_LINUX_ACCESSIBILITY_ALWAYS_ON"], "1")
                    linux = entries["computer-use-linux"]
                    self.assertEqual(linux["command"], str(latest / "node_modules/.bin/computer-use-linux"))
                    self.assertEqual(linux["env"]["COMPUTER_USE_LINUX_HYPRLAND_BACKGROUND"], "1")
                    self.assertNotIn("COMPUTER_USE_LINUX_ENABLE_SHELL", linux["env"])
                    self.assertNotIn("HYPRLAND_INSTANCE_SIGNATURE", linux["env"])
                self.assertEqual(subprocess.check_output([linux["command"], *linux["args"]], text=True),
                                 f"{version} mcp\n")
        result = self.computer_use("--print-config", "--grant-existing-profile")
        self.assertEqual(json.loads(result.stdout)["mcpServers"]["cua"]["args"][-2:], ["--grant", "existing-profile"])
        self.assertFalse((self.home / "omarchy-xp-browser").exists())

    def test_independent_degradation_and_explicit_paths(self):
        self.script("computer-use-linux", "exit 90")
        self.script("cua-driver", "echo '{}'")
        result = self.computer_use("--print-config")
        self.assertEqual(list(json.loads(result.stdout)["mcpServers"]), ["computer-use-linux"])
        self.assertIn("Cua Driver", result.stderr)
        status = json.loads(self.computer_use("--status").stdout)
        self.assertIn("cua", status["errors"])
        self.assertFalse(status["cua_input_v3"])
        self.assertIsNone(status["cua_version"])
        self.assertFalse(status["cua_live_supported"])
        self.assertIsNone(status["linux_pointer_routes"])
        for option in (["--linux", "/missing"], ["--driver", "/missing"], ["--grant-existing-profile"],
                       ["--cua-live"]):
            self.assertNotEqual(self.computer_use("--print-config", *option).returncode, 0)
        self.lock.write_text('{"locked":true}')
        for action in (["--print-config"], ["--windows"], ["--terminal", "test"], ["--browser"]):
            self.assertNotEqual(self.computer_use(*action).returncode, 0)
        self.lock.write_text('{"locked":false}')
        self.theme.write_text("nord")
        self.assertNotEqual(self.computer_use("--print-config").returncode, 0)

    def test_pointer_routes_require_absolute_input_or_a_pointer_portal_with_streams(self):
        report = {"capabilities": {"input": ["wtype", "portal", "ydotool"]},
                  "portals": {"remote_desktop": {"ok": False}, "screencast": {"ok": True}}}

        def routes():
            self.script("computer-use-linux", f"""test "$1" = doctor
test "$COMPUTER_USE_LINUX_HYPRLAND_BACKGROUND" = 1
echo '{json.dumps(report)}'""")
            return json.loads(self.computer_use("--status").stdout)["linux_pointer_routes"]

        self.assertEqual(routes(), [])
        report["portals"]["remote_desktop"]["ok"] = True
        self.assertEqual(routes(), ["portal"])
        report["capabilities"]["input"].append("abs_pointer")
        self.assertEqual(routes(), ["abs_pointer", "portal"])
        report["portals"]["screencast"]["ok"] = False
        self.assertEqual(routes(), ["abs_pointer"])

    def test_retint_refreshes_only_running_browser_profiles(self):
        self.script("brave", 'echo "$@"')
        guest = self.home / "omarchy-xp-browser"
        guest.mkdir()
        # Let the real /proc lookup distinguish the browser from its launcher.
        binary = guest / "brave"
        shutil.copy("/usr/bin/sleep", binary)
        browser = subprocess.Popen([binary, "30"])
        self.addCleanup(browser.wait)
        self.addCleanup(browser.terminate)
        regular = self.home / "BraveSoftware/Brave-Browser"
        regular.mkdir(parents=True)
        refresh = ["--refresh-platform-policy", "--no-startup-window"]
        env = dict(self.env, XDG_CONFIG_HOME=str(self.home))
        with socket.socket(socket.AF_UNIX) as active, socket.socket(socket.AF_UNIX) as other:
            with chdir(guest):
                active.bind("SingletonSocket")
            lock = guest / "SingletonLock"
            lock.symlink_to("invalid")
            with theme_environment(env) as options:
                self.assertNotIn("PATH", options)
            lock.unlink()
            lock.symlink_to(f"{socket.gethostname()}-{browser.pid}")
            with theme_environment(env) as options:
                child = dict(env, **options)
                launcher = Path(options["PATH"].split(os.pathsep)[0]) / "brave"
                self.assertTrue(launcher.is_file())

                def launch(*args):
                    return subprocess.check_output(["brave", *args], env=child, text=True).strip()

                self.assertIn("--user-data-dir=" + str(guest), launch(*refresh))
                self.assertEqual(launch("about:blank"), "about:blank")
                with chdir(regular):
                    other.bind("SingletonSocket")
                both = launch(*refresh).splitlines()
                self.assertIn("--user-data-dir=" + str(guest), both[0])
                self.assertEqual(both[1], " ".join(refresh))
                (guest / "SingletonSocket").unlink()
                self.assertEqual(launch(*refresh), " ".join(refresh))
            self.assertFalse(launcher.exists())
        with theme_environment(env) as options:
            self.assertNotIn("PATH", options)

    def test_launchers_preserve_existing_sessions_and_cleanup_own_resources(self):
        self.script("tmux", "exit 1")
        self.script("ghostty", 'echo "$@"')
        self.script("brave", 'echo "$XDG_CONFIG_HOME $@"\nexit 7')
        profile = self.home / "omarchy-xp-browser"
        self.assertNotEqual(self.computer_use("--browser", "file:///tmp").returncode, 0)
        result = self.computer_use("--browser", "https://example.org/")
        self.assertEqual(result.returncode, 7)
        self.assertIn("--remote-debugging-port=0", result.stdout)
        self.assertIn("--guest", result.stdout)
        self.assertFalse(profile.exists())
        profile.mkdir()
        (profile / "data").write_text("user")
        self.assertNotEqual(self.computer_use("--browser").returncode, 0)
        self.assertEqual((profile / "data").read_text(), "user")
        self.assertNotEqual(self.computer_use("--terminal", "../bad").returncode, 0)
        result = self.computer_use("--terminal", "unique", "--cwd", self.home)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("-S " + str(self.home / "omarchy-xp-terminal-unique/tmux"), result.stdout)
        folder = self.home / "omarchy-xp-terminal-unique"
        self.assertFalse(folder.exists())
        folder.mkdir()
        self.assertNotEqual(self.computer_use("--terminal", "unique").returncode, 0)
        self.assertTrue(folder.exists())

    def test_window_placement_is_guarded_and_verified_in_logical_units(self):
        window = dict(address="0xbc", pid=34, title="User window", at=[300, 210], size=[560, 380],
                      workspace={"name": "2"}, mapped=True, monitor=1, xwayland=False, hidden=False,
                      pinned=False, fullscreen=0, floating=True)
        window["class"] = "editor"
        (self.home / "clients").write_text(json.dumps([window]))
        (self.home / "monitors").write_text(json.dumps([dict(id=1, name="one", width=1800, height=2880,
            transform=1, x=0, y=0, scale=2, reserved=[0, 0, 0, 36], activeWorkspace={"name": "1"})]))
        (self.home / "cursorpos").write_text('{"x":10,"y":10}')
        active = self.home / "activewindow"
        active.write_text('{"address":"0xbc"}')
        self.script("hyprctl", """if [ "$1" = dispatch ]; then
    echo "$2" >> "$HOME/dispatched"
    cp "$HOME/updated" "$HOME/clients"
    exit 0
fi
cat "$HOME/$2" """)
        info = json.loads(self.computer_use("--windows").stdout)
        self.assertEqual(info["monitors"][0]["work_area"], [0, 0, 1440, 864])
        self.assertEqual(info["windows"][0]["id"], 188)
        self.assertFalse(info["windows"][0]["on_active_workspace"])
        self.assertNotEqual(self.computer_use("--move", "188", "34", "10", "20").returncode, 0)
        active.write_text('{"address":"0xca"}')
        for args in (["--workspace", "188", "7", "1"], ["--move", "188", "34", "900", "20"],
                     ["--resize", "188", "34", "2000", "100"]):
            self.assertNotEqual(self.computer_use(*args).returncode, 0)
        self.assertFalse((self.home / "dispatched").exists())
        (self.home / "updated").write_text(json.dumps([dict(window, at=[10, 20])]))
        result = self.computer_use("--move", "188", "34", "10", "20")
        self.assertEqual(json.loads(result.stdout)["at"], [10, 20])
        (self.home / "updated").write_text(json.dumps([dict(window, workspace={"name": "1"})]))
        moved = self.computer_use("--workspace", "188", "34", "1")
        self.assertTrue(json.loads(moved.stdout)["on_active_workspace"])
        (self.home / "updated").write_text("[]")
        self.assertNotEqual(self.computer_use("--workspace", "188", "34", "7").returncode, 0)
        self.assertIn("follow=false", (self.home / "dispatched").read_text())

    def test_new_app_preserves_argument_boundaries_and_uses_a_silent_workspace(self):
        self.script("hyprctl", """if [ "$1" = dispatch ]; then
    echo "$2" > "$HOME/dispatched"
    echo ok
else
    cat "$HOME/$2"
fi""")
        result = self.computer_use("--app", "/usr/bin/true", "a b", "--title=Doc", "A&B")
        self.assertEqual(result.returncode, 0, result.stderr)
        dispatch = (self.home / "dispatched").read_text()
        self.assertIn("name:xp-agent silent", dispatch)
        self.assertIn("QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1", dispatch)
        self.assertIn("'a b' --title=Doc 'A&B'", dispatch)
        self.assertNotEqual(self.computer_use("--app", "/usr/bin/true", "a\nb").returncode, 0)
        self.assertNotEqual(self.computer_use("--on-screen", "--windows").returncode, 0)
        visible = self.computer_use("--on-screen", "--app", "/usr/bin/true", "x y")
        self.assertEqual(visible.returncode, 0, visible.stderr)
        dispatch = (self.home / "dispatched").read_text()
        self.assertNotIn("workspace=", dispatch)
        self.assertIn("no_initial_focus=true", dispatch)
        self.assertIn("GTK_A11Y=atspi", dispatch)
        self.assertIn("/usr/bin/true 'x y'", dispatch)

    def test_native_config_uses_driver_flags_and_omits_login_specific_state(self):
        config = json.loads(self.invoke("--print-config").stdout)
        self.assertEqual(config, {"command": str(self.home / "native"), "args": ["mcp", "--direct"],
                                  "env": {"CUA_DRIVER_RS_ENABLE_WAYLAND": "1"}})
        self.manifest["subcommands"][0]["args"].append({"name": "--legacy-mcp"})
        self.script("native", f"""test "$1" = manifest
echo '{json.dumps(self.manifest)}'""")
        latest = self.home / "latest"
        latest.symlink_to(self.home / "native")
        updated = json.loads(self.invoke("--print-config", "--driver", latest).stdout)
        self.assertEqual(updated["command"], str(latest))
        self.assertEqual(updated["args"], ["mcp", "--direct", "--legacy-mcp"])

    def test_live_connection_keeps_individual_tools_and_isolates_the_profile_grant(self):
        self.script("computer-use-linux", "exit 90")
        self.manifest["binary_version"] = "0.81.1"
        self.manifest["mcp_invocation"]["args"] = ["mcp", "--legacy-mcp"]
        self.manifest["subcommands"][0]["args"].extend(
            {"name": flag} for flag in ("--pid", "--legacy-mcp", "--grant", "--foreground"))
        self.script("cua-driver", f"echo '{json.dumps(self.manifest)}'")
        status = json.loads(self.computer_use("--status").stdout)
        self.assertEqual(status["cua_version"], "0.81.1")
        self.assertTrue(status["cua_live_supported"])
        self.assertFalse(status["cua_input_v3"])
        default = json.loads(self.computer_use("--print-config").stdout)["mcpServers"]
        self.assertEqual(set(default), {"cua", "computer-use-linux"})
        self.assertEqual(default["cua"]["args"], ["mcp", "--direct", "--legacy-mcp"])
        result = self.computer_use("--print-config", "--cua-live", "--grant-existing-profile")
        self.assertEqual(result.returncode, 0, result.stderr)
        servers = json.loads(result.stdout)["mcpServers"]
        self.assertEqual(servers["computer-use-linux"], default["computer-use-linux"])
        self.assertEqual(servers["cua"]["args"], default["cua"]["args"] + ["--grant", "existing-profile"])
        live = servers["cua-live"]
        self.assertEqual(live, dict(default["cua"], args=["mcp", "--direct"]))
        single = json.loads(self.invoke("--print-config", "--live").stdout)
        self.assertEqual(single["args"], live["args"])
        self.assertEqual(single["command"], live["command"])
        self.assertEqual(self.invoke("--live").stdout, b"request\n" * 1024)
        self.assertNotEqual(self.invoke("--live", "--input", "off").returncode, 0)
        self.assertNotEqual(self.computer_use("--status", "--cua-live").returncode, 0)

    def test_unavailable_live_mode_does_not_print_a_partial_configuration(self):
        self.script("computer-use-linux", "exit 90")
        self.manifest["binary_version"] = "0.73.7"
        self.script("cua-driver", f"echo '{json.dumps(self.manifest)}'")
        status = json.loads(self.computer_use("--status").stdout)
        self.assertFalse(status["cua_live_supported"])
        self.assertEqual(status["cua_version"], "0.73.7")
        for result in (self.invoke("--print-config", "--live"), self.invoke("--live"),
                       self.computer_use("--print-config", "--cua-live")):
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse(result.stdout)
            self.assertIn("live MCP", str(result.stderr))

    def test_live_candidates_match_exact_cua_windows_and_ignore_notifications(self):
        window = dict(address="0xbc", pid=34, title="Editor", at=[1, 1], size=[20, 20],
                      workspace={"name": "1"}, mapped=True, monitor=1, xwayland=False, hidden=False,
                      pinned=False, fullscreen=0, floating=True)
        window["class"] = "editor"
        (self.home / "clients").write_text(json.dumps([window, dict(window, address="0xbd")]))
        (self.home / "monitors").write_text("[]")
        (self.home / "cursorpos").write_text("{}")
        (self.home / "activewindow").write_text("{}")
        self.manifest["subcommands"][0]["args"].extend([{"name": "--legacy-mcp"}, {"name": "--pid"}])
        self.script("cua-driver", f"echo '{json.dumps(self.manifest)}'")
        self.script("native", """test "$*" = "mcp --direct --legacy-mcp"
read -r init
echo '{"id":1,"result":{"protocolVersion":"2025-06-18"}}'
read -r initialized
read -r tool
echo "$tool" > "$HOME/last-tool"
echo '{"method":"notifications/progress"}'
echo '{"id":2,"result":{"structuredContent":{"windows":[
{"pid":34,"window_id":188,"is_on_screen":true},
{"pid":35,"window_id":189,"is_on_screen":true},
{"pid":34,"window_id":189,"is_on_screen":false}]}}}' | tr -d '\\n'
echo""")
        result = self.computer_use("--windows", "--cua-live")
        self.assertEqual(result.returncode, 0, result.stderr)
        windows = json.loads(result.stdout)["windows"]
        self.assertEqual([w["cua_live_candidate"] for w in windows], [True, False])
        self.assertFalse(any(w["xp_qt_listed"] for w in windows))
        tool = json.loads((self.home / "last-tool").read_text())
        self.assertEqual(tool["params"], {"name": "list_windows", "arguments": {"on_screen_only": True}})
        self.script("native", "exit 1")
        self.assertNotEqual(self.computer_use("--windows", "--cua-live").returncode, 0)
        self.assertEqual(self.computer_use("--windows").returncode, 0)

    def test_mise_configuration_follows_driver_and_python_upgrades(self):
        package = self.home / "pipx-cua-driver"
        latest = package / "latest"
        entry = latest / "bin/cua-driver"
        for version in ("first", "second"):
            directory = package / version
            (directory / "bin").mkdir(parents=True)
            native = directory / "python" / version / "cua-driver"
            native.parent.mkdir(parents=True)
            self.manifest["mcp_invocation"]["command"] = str(native)
            if version == "second":
                self.manifest["subcommands"][0]["args"].extend(
                    [{"name": "--legacy-mcp"}, {"name": "--pid"}])
            self.script(native, f'echo "{version}"')
            self.script(directory / "bin/cua-driver", f"""if [ "$1" = manifest ]; then
    echo '{json.dumps(self.manifest)}'
else
    exec '{native}' "$@"
fi""")
            latest.unlink(missing_ok=True)
            latest.symlink_to(directory)
            if version == "first":
                config = json.loads(self.invoke("--print-config", "--driver", entry).stdout)
                self.assertEqual(config["command"], str(entry))
            result = subprocess.check_output([config["command"], *config["args"]], text=True)
            self.assertEqual(result.strip(), version)
        upgraded = self.computer_use("--print-config", "--driver", entry, "--cua-live")
        self.assertEqual(upgraded.returncode, 0, upgraded.stderr)
        servers = json.loads(upgraded.stdout)["mcpServers"]
        self.assertEqual(servers["cua"]["command"], str(entry))
        self.assertEqual(servers["cua"]["args"], ["mcp", "--direct", "--legacy-mcp"])
        self.assertEqual(servers["cua-live"]["command"], str(entry))
        self.assertEqual(servers["cua-live"]["args"], ["mcp", "--direct"])

    def plugin(self, *, configured=False):
        journal = Journal(self.home)
        journal.prepare()
        journal.save({"phase": "installed"})
        self.preference = journal.directory / "cua-input.json"
        status = {"name": "cua-hyprland-plugin", "abi": {"match": True},
                  "keyboard_layout_independent": True, "foreground_numlock_compatible": True,
                  "ime_popup_guard": True}
        for enabled in (True, False):
            status.update(configured=enabled, transport={"ready": enabled},
                          input={"protocol": 3, "test_only": False, "transport_ready": enabled})
            (self.home / str(enabled).lower()).write_text(json.dumps(status))
        self.status = self.home / "cua:status"
        self.status.write_bytes((self.home / str(configured).lower()).read_bytes())
        self.script("hyprctl", """if [ "$1" = reload ]; then
    option=$(cat "$HOME/.local/state/omarchy/luna-install/cua-input.json")
    echo "$option" >> "$HOME/reloads"
    test "$option" != "${FAIL_ON:-}"
    cp "$HOME/$option" "$HOME/cua:status"
else
    cat "$HOME/$2"
fi""")

    def test_input_is_opt_in_and_disable_can_be_retried_after_reload_failure(self):
        self.plugin()
        for _ in range(2):
            self.assertEqual(self.invoke("--input", "on").returncode, 0)
        self.assertTrue(json.loads(self.preference.read_text()))
        self.assertNotEqual(self.invoke("--input", "off", FAIL_ON="false").returncode, 0)
        self.assertFalse(json.loads(self.preference.read_text()))
        self.assertEqual(self.invoke("--input", "off").returncode, 0)
        self.assertFalse(self.preference.exists())
        self.assertEqual((self.home / "reloads").read_text().splitlines(), ["true", "false", "false"])

    def test_failed_activation_withdraws_input(self):
        self.plugin()
        self.assertNotEqual(self.invoke("--input", "on", FAIL_ON="true").returncode, 0)
        self.assertEqual((self.home / "reloads").read_text().splitlines(), ["true", "false"])
        self.assertFalse(self.preference.exists())

    def test_auto_rechecks_the_session_and_keeps_the_preference_after_failure(self):
        self.plugin()
        desktop = Desktop(ROOT, self.home)
        journal = Journal(self.home)
        lua = desktop.plugin / "luna.lua"
        copy_file(ROOT / "alextjy.luna/luna.lua", lua)
        copy_file(lua, desktop.toggle)
        journal.save({"phase": "installed", "changes": {journal.relative(desktop.toggle): digest(lua)}})
        self.script("hyprctl", r"""if [ "$1" = reload ]; then
    pref=$(cat "$HOME/.local/state/omarchy/luna-install/cua-input.json")
    echo "$pref" >> "$HOME/reloads"
    if [ "$pref" = "\"auto:$HYPRLAND_INSTANCE_SIGNATURE\"" ] && [ -z "${FAIL_ON:-}" ]; then
        cp "$HOME/true" "$HOME/cua:status"
    else
        cp "$HOME/false" "$HOME/cua:status"
    fi
else
    cat "$HOME/$2"
fi""")

        def restore(event="post-boot", **env):
            return self.invoke("--restore-input", event, **env)

        self.assertEqual(self.invoke("--input", "auto").returncode, 0)
        self.assertEqual(json.loads(self.preference.read_text()), "auto:one")
        self.sessions.write_text('[{"instance":"two","wl_socket":"wayland-2"}]')
        self.status.write_bytes((self.home / "false").read_bytes())
        desktop.toggle.unlink()
        self.assertEqual(restore("post-update").returncode, 0)
        self.assertEqual(desktop.toggle.read_bytes(), lua.read_bytes())
        self.assertEqual(json.loads(self.preference.read_text()), "auto:one")
        self.assertEqual((self.home / "reloads").read_text().count("\n"), 1)
        self.theme.write_text("nord")
        self.assertEqual(restore().returncode, 0)
        self.theme.write_text(desktop.theme.name)
        self.lock.write_text('{"locked":true}')
        self.assertNotEqual(restore().returncode, 0)
        self.lock.write_text('{"locked":false}')
        self.assertNotEqual(restore(FAIL_ON="1").returncode, 0)
        self.assertEqual(json.loads(self.preference.read_text()), "auto:one")
        self.assertFalse(json.loads(self.status.read_text())["configured"])
        self.script("omarchy-shell", """if [ ! -e "$HOME/starting" ]; then
    touch "$HOME/starting"
    exit 1
fi
echo false""")
        self.assertEqual(restore("theme-set").returncode, 0)
        self.assertTrue((self.home / "starting").exists())
        self.assertEqual(json.loads(self.preference.read_text()), "auto:two")
        self.assertTrue(input_ready(json.loads(self.status.read_text())))
        self.status.write_bytes((self.home / "false").read_bytes())
        self.assertNotEqual(restore(FAIL_ON="1").returncode, 0)
        self.assertEqual(json.loads(self.preference.read_text()), "auto:pending")
        self.assertEqual(restore().returncode, 0)
        self.assertTrue(input_ready(json.loads(self.status.read_text())))
        desktop.toggle.write_text("local edit")
        self.assertNotEqual(restore("post-update").returncode, 0)
        self.assertEqual(desktop.toggle.read_text(), "local edit")
        self.assertEqual(self.invoke("--input", "off").returncode, 0)
        self.assertFalse(self.preference.exists())
        self.assertEqual(restore().returncode, 0)
        self.assertEqual(desktop.toggle.read_text(), "local edit")
        desktop.toggle.unlink()
        self.assertEqual(restore("post-update").returncode, 0)
        self.assertEqual(desktop.toggle.read_bytes(), lua.read_bytes())
        self.assertFalse(self.preference.exists())

    def test_rebuild_ignores_a_previous_abi_and_rejects_an_unverified_source(self):
        cache = self.home / "cua-plugin"
        cache.mkdir()
        previous = cache / "old.so"
        previous.write_bytes(b"last good module")
        (cache / "old.sha256").write_text(digest(previous))
        with patch.object(cua_plugin, "build_identity", return_value="old"):
            self.assertEqual(cua_plugin.build_plugin(self.home), previous)
        with patch.object(cua_plugin, "build_identity", return_value="new"), patch.object(subprocess, "run"):
            with self.assertRaisesRegex(RuntimeError, "verification failed"):
                cua_plugin.build_plugin(self.home)
        self.assertFalse((cache / "new.so").exists())
        self.assertEqual(previous.read_bytes(), b"last good module")

    def test_post_update_reapplies_a_lost_toggle_only_to_a_matching_running_compositor(self):
        self.plugin()
        desktop = Desktop(ROOT, self.home)
        lua = desktop.plugin / "luna.lua"
        copy_file(ROOT / "alextjy.luna/luna.lua", lua)
        journal = Journal(self.home)
        journal.save({"phase": "installed", "changes": {journal.relative(desktop.toggle): digest(lua)}})
        self.preference.write_text('"auto:one"\n')
        self.sessions.write_text('[{"instance":"one","wl_socket":"wayland-1","pid":123}]')
        self.script("hyprctl", """if [ "$1" = reload ]; then
    cp "$HOME/true" "$HOME/cua:status"
else
    cat "$HOME/$2"
fi""")
        with patch.dict(os.environ, self.env, clear=True), patch.object(cua_plugin, "check_running_compositor") as check:
            desktop.toggle.unlink()
            check.side_effect = RuntimeError("stale compositor")
            set_input(desktop, None, "post-update")
            check.assert_called_once_with(123)
            self.assertEqual(desktop.toggle.read_bytes(), lua.read_bytes())
            self.assertFalse(input_ready(json.loads(self.status.read_text())))
            desktop.toggle.unlink()
            check.side_effect = None
            set_input(desktop, None, "post-update")
            self.assertTrue(input_ready(json.loads(self.status.read_text())))

    def test_skill_registration_respects_existing_unmanaged_directories(self):
        desktop = Desktop(ROOT, self.home)
        desktop.skill.mkdir(parents=True)
        skill = desktop.skill / "SKILL.md"
        skill.write_text("my agent skill")
        desktop.preflight(desktop.paths(), {})
        with self.assertRaisesRegex(RuntimeError, "Kept user change"):
            desktop.preflight([*desktop.paths(), desktop.skill], {})
        self.assertEqual(skill.read_text(), "my agent skill")

    def test_hook_installation_preserves_existing_user_files(self):
        desktop = Desktop(ROOT, self.home)
        paths = desktop.paths()
        hook = desktop.cua_hooks["post-update"]
        hook.parent.mkdir(parents=True)
        hook.write_text("user script")
        with self.assertRaisesRegex(RuntimeError, "Unrelated theme hook"):
            desktop.preflight(paths, {})
        self.assertEqual(hook.read_text(), "user script")

    def test_only_the_ready_production_protocol_is_accepted(self):
        self.plugin(configured=True)
        status = json.loads(self.status.read_text())
        self.assertTrue(input_ready(status))
        for fields in ({"protocol": 2}, {"test_only": True}, {"transport_ready": False}):
            with self.subTest(fields=fields):
                self.assertFalse(input_ready({**status, "input": {**status["input"], **fields}}))
        for fields in ({"input": None}, {"transport": []}, {"ime_popup_guard": False}):
            with self.subTest(fields=fields):
                self.assertFalse(input_ready({**status, **fields}))

    def test_existing_external_input_and_unavailable_plugins_are_left_alone(self):
        self.plugin(configured=True)
        self.assertNotEqual(self.invoke("--input", "on").returncode, 0)
        self.assertEqual(self.invoke("--input", "off").returncode, 0)
        self.assertTrue(json.loads(self.status.read_text())["configured"])
        self.status.write_bytes((self.home / "false").read_bytes())
        status = json.loads(self.status.read_text())
        status["abi"]["match"] = False
        self.status.write_text(json.dumps(status))
        self.assertNotEqual(self.invoke("--input", "on").returncode, 0)
        self.status.unlink()
        self.assertNotEqual(self.invoke("--input", "on").returncode, 0)
        self.assertFalse(self.preference.exists())
        self.assertFalse((self.home / "reloads").exists())

    def test_session_matching_and_stdio(self):
        self.sessions.write_text('[{"instance":"one","wl_socket":"wayland-1"},'
                                 '{"instance":"two","wl_socket":"wayland-2"}]')
        self.assertNotEqual(self.invoke().returncode, 0)
        self.assertNotEqual(self.invoke(HYPRLAND_INSTANCE_SIGNATURE="two", WAYLAND_DISPLAY="wayland-1").returncode, 0)
        result = self.invoke(WAYLAND_DISPLAY=str(self.home / "wayland-1"))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, b"request\n" * 1024)

    def test_unknown_lock_state_and_incompatible_driver_refuse(self):
        self.lock.write_text("unknown request")
        self.assertNotEqual(self.invoke().returncode, 0)
        self.lock.write_text('{"locked":false}')
        self.script("cua-driver", "echo '{}'")
        result = self.invoke()
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(result.stdout, b"")

    def test_connection_stops_on_lock_or_theme_change(self):
        for path, value in ((self.lock, '{"locked":true}'), (self.theme, "nord")):
            with self.subTest(path=path), subprocess.Popen(
                    [ROOT / "luna", "cua"], env=self.env, stdin=subprocess.PIPE,
                    stdout=subprocess.PIPE, stderr=subprocess.PIPE) as client:
                client.stdin.write(b"first\n")
                client.stdin.flush()
                self.assertTrue(select.select([client.stdout], [], [], 5)[0])
                self.assertEqual(client.stdout.readline(), b"first\n")
                path.write_text(value)
                if path == self.lock:
                    client.stdin.write(b"second\n")
                    client.stdin.flush()
                self.assertNotEqual(client.wait(timeout=5), 0)
                self.assertEqual(client.stdout.read(), b"")
                self.lock.write_text('{"locked":false}')
