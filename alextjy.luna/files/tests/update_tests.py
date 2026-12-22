"""Exercise update reporting and routing without using the machine's package managers."""
import base64
import copy
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

plugin = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(plugin))
import appimages
import appimage_options
import appimage_updates
import layout
import packages
import updates


class UpdateTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.home = Path(temp.name)
        self.plugins = self.home / ".config/omarchy/plugins"
        self.env = dict(HOME=temp.name, PATH=temp.name, OMARCHY_PATH="/usr/share/omarchy")

    def check(self, replies):
        def fake(args, **kwargs):
            self.assertEqual(args[0], "timeout")
            command = args[4]
            if command == "checkupdates":
                self.database = kwargs["env"]["CHECKUPDATES_DB"]
                self.assertTrue(Path(self.database).is_dir())
            if command == "pacman":
                self.assertEqual(args[5:11], ["-Si", "--dbpath", self.database, "--color", "never", "--"])
                self.assertTrue(Path(self.database).is_dir())
            if command == "mise":
                self.assertEqual(kwargs["env"]["MISE_MINIMUM_RELEASE_AGE"], "0")
            return subprocess.CompletedProcess(args, *replies[command])

        with patch.dict(os.environ, self.env, clear=True), patch.object(subprocess, "run", fake):
            return updates.check()

    def test_source_counts_and_versions(self):
        (self.plugins / "test.plugin/.git").mkdir(parents=True)
        with patch.object(updates, "checkout", return_value=[["test.plugin", "aaa", "bbb"]]):
            report = self.check({
                "checkupdates": (0, "omarchy 4.6-1 -> 4.6-2\nlinux 1 -> 2\n", ""),
                "pacman": (0, """Repository : omarchy
Name : omarchy
Version : 4.6-2
Description : Desktop

Repository : testing
Name : linux
Version : 3

Repository : core
Name : linux
Version : 2
Description : Kernel
              and modules
Download Size : 123 MiB
Installed Size : 222 MiB
URL : https://example.org/linux""", ""),
                "yay": (0, "code-bin 1:2.0-3 -> 1:3.0-1\ngcc14 1 -> 2\n", ""),
                "mise": (0, '{"node":{"current":"22.1","requested":"22","latest":"22.8"}}', ""),
            })
        self.assertEqual([report[name]["items"] for name in updates.SOURCES], [
            [["omarchy", "4.6-1", "4.6-2"]], [["linux", "1", "2"]],
            [["code-bin", "1:2.0-3", "1:3.0-1"]], [["node", "22.1", "22.8"]],
            [["test.plugin", "aaa", "bbb"]],
        ])
        self.assertFalse(Path(self.database).exists())
        self.assertEqual(report["Omarchy"]["details"], [dict(repository="omarchy", description="Desktop")])
        self.assertEqual(report["Pacman"]["details"], [
            dict(repository="core", description="Kernel and modules", downloadSize="123 MiB",
                 installedSize="222 MiB", website="https://example.org/linux")])

    def test_failed_metadata_query_keeps_available_versions(self):
        report = self.check({"checkupdates": (0, "linux 1 -> 2\nomarchy 3 -> 4", ""),
                             "pacman": (1, "", "unavailable"), "yay": (1, "", ""), "mise": (0, "{}", "")})
        self.assertEqual(report["Pacman"]["items"], [["linux", "1", "2"]])
        self.assertEqual(report["Omarchy"]["items"], [["omarchy", "3", "4"]])
        self.assertIn("unavailable", report["Pacman"]["error"])
        self.assertFalse(report["AUR"]["error"])

    @unittest.skipUnless(shutil.which("quickshell"), "requires Quickshell")
    def test_start_menu_ignores_damaged_session_reports(self):
        shell = self.home / "shell"
        (shell / "Commons").mkdir(parents=True)
        (shell / "Commons/Util.qml").write_text(
            "pragma Singleton\nimport QtQml\nQtObject { function execArgv(args) {} }\n")
        shutil.copyfile(plugin / "UpdateStatus.qml", shell / "UpdateStatus.qml")
        config = shell / "shell.qml"
        config.write_text("""import QtQuick
import Quickshell
import Quickshell.Io

ShellRoot {
    UpdateStatus {
        id: status
        active: false
        minutes: 0
        program: ""
        Component.onCompleted: {
            observer.target = data.find(item => item instanceof FileView)
            active = true
        }
        function showCount() {
            console.log("Update count " + count + " from " + JSON.stringify(sources))
            Qt.quit()
        }
    }
    Connections {
        id: observer
        target: null
        function onLoaded() { Qt.callLater(status.showCount) }
    }
    Timer { interval: 5000; running: true; onTriggered: Qt.quit() }
}
""")
        report = {source: {"items": [], "error": ""} for source in updates.SOURCES}
        for row, error, checked, count in ((["app", "1", "2"], "offline", 1, 1),
                                           (["app", None, "2"], "", 1, 0),
                                           (["app", "1", "2"], False, 1, 0),
                                           (["app", "1", "2"], "", 1.5, 0)):
            with self.subTest(row=row, error=error, checked=checked):
                report["checkedAt"] = checked
                report["npm"] = {"items": [row], "error": error}
                (self.home / "alextjy.luna-updates.json").write_text(json.dumps(report))
                result = subprocess.run(["quickshell", "-p", config], timeout=10, text=True, check=True,
                                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                        env={"PATH": os.environ["PATH"], "HOME": str(self.home), "LANG": "C.UTF-8",
                                             "XDG_RUNTIME_DIR": str(self.home), "TMPDIR": str(self.home),
                                             "QT_QPA_PLATFORM": "offscreen"})
                names = ["npm"] if count else []
                self.assertIn(f"Update count {count} from {json.dumps(names)}", result.stdout)

    def test_no_updates_and_partial_failure(self):
        report = self.check({"checkupdates": (2, "", ""), "yay": (1, "", ""), "mise": (0, "{}", "")})
        self.assertTrue(all(group == {"items": [], "error": ""} for group in report.values()))
        report = self.check({"checkupdates": (1, "", "offline"), "yay": (0, "app 1 -> 2", ""),
                             "mise": (0, '{"node":{}}', "")})
        self.assertIn("offline", report["Pacman"]["error"])
        self.assertIn("offline", report["Omarchy"]["error"])
        self.assertTrue(report["mise"]["error"])
        self.assertEqual(report["AUR"]["items"], [["app", "1", "2"]])

    def test_optional_sources_and_npm_exit_code(self):
        for name in ("npm", "uv"):
            program = self.home / name
            program.touch(mode=0o700)
        replies = {"checkupdates": (2, "", ""), "yay": (1, "", ""), "mise": (0, "{}", ""),
                   "npm": (1, '{"@scope/app":{"current":"1","latest":"2"}}', ""),
                   "uv": (0, "ruff v0.10.1 [latest: 0.12.0]\n- ruff", "")}
        report = self.check(replies)
        self.assertEqual(report["npm"]["items"], [["@scope/app", "1", "2"]])
        self.assertEqual(report["uv"]["items"], [["ruff", "0.10.1", "0.12.0"]])
        self.assertNotIn("Flatpak", report)
        replies["npm"] = (1, '{"error":{"code":"ENOTFOUND"}}', "")
        self.assertIn("ENOTFOUND", self.check(replies)["npm"]["error"])

    def test_installed_dependencies_and_source_isolation(self):
        info = """Name            : omarchy
Version         : 4.6-1
Depends On      : None
Required By     : None

Name            : libfoo
Version         : 2-1
Provides        : libfoo.so=2-64
Install Reason  : Installed as a dependency for another package
Required By     : editor-bin
Installed Size  : 1.50 MiB
Optional For    : viewer

Name            : editor-bin
Version         : 1-1
Depends On      : libfoo>=1
                  libfoo.so=2-64
Required By     : None"""
        def fake(program, option, *args, **kwargs):
            if program == "mise":
                raise ValueError("offline")
            return {"-Qmq": "editor-bin", "-Qi": info, "-Qdtq": ""}[option]

        with patch.dict(os.environ, self.env, clear=True), patch.object(packages, "query", fake):
            result = packages.collect()
            self.assertFalse(result["Omarchy"]["items"][0]["removable"])
            self.assertEqual(result["AUR"]["items"][0]["depends"], ["libfoo"])
            dependency, = result["Pacman"]["items"]
            self.assertTrue(dependency["automatic"])
            self.assertEqual(dependency["requiredBy"], ["editor-bin"])
            self.assertEqual(dependency["optionalFor"], ["viewer"])
            self.assertEqual(dependency["sizeBytes"], 1572864)
            self.assertFalse(dependency["orphan"])
            self.assertEqual(result["mise"]["error"], "offline")
            self.assertEqual(packages.command("remove", "AUR", "editor-bin", "1-1"),
                             ["sudo", "pacman", "-R", "--", "editor-bin"])
            for source, version in (("Pacman", "1-1"), ("AUR", "0-1")):
                with self.assertRaises(ValueError):
                    packages.command("remove", source, "editor-bin", version)

    def test_optional_and_orphan_dependencies(self):
        info = "\n\n".join(f"""Name            : {name}
Version         : 1
Install Reason  : Installed as a dependency for another package
Required By     : None
Optional For    : {user}""" for name, user in [("extra", "editor"), ("old-lib", "None")])

        def fake(program, option, *args, **kwargs):
            return {"-Qi": info, "-Qmq": "old-lib", "-Qdtq": "old-lib", "ls": "{}"}[option]

        with patch.dict(os.environ, self.env, clear=True), patch.object(packages, "query", fake):
            data = packages.collect()
        self.assertFalse(data["Pacman"]["items"][0]["orphan"])
        self.assertTrue(data["AUR"]["items"][0]["orphan"])
        self.assertIsNone(packages.size_bytes("unknown"))
        self.assertEqual(packages.size_bytes("0.00 B"), 0)

    def test_batch_actions_validate_and_group_installed_targets(self):
        rows = [dict(source=source, name=name, version="1", removable=True)
                for source, name in (("Pacman", "lib"), ("AUR", "app"))]
        selection = ["Pacman", "lib", "1", "AUR", "app", "1"]
        with patch.object(packages, "installed", return_value=rows) as installed:
            steps = packages.commands("remove", selection + selection)
            installed.assert_called_once_with("Pacman")
            self.assertEqual(steps, [("Pacman", ["sudo", "pacman", "-R", "--", "lib", "app"])])
            for stale in (["AUR", "app", "2"], ["Pacman", "app", "1"], ["Pacman"]):
                with self.assertRaises(ValueError):
                    packages.commands("remove", selection + stale)
        with patch.object(subprocess, "run") as run, patch.object(os, "execvpe") as execute:
            with self.assertRaises(ValueError):
                packages.run_actions("install", ["npm", "valid", "", "Pacman", "--bad", ""])
            run.assert_not_called()
            execute.assert_not_called()

    def test_only_installed_git_plugins_can_update(self):
        root = self.plugins / "alextjy.luna"
        root.mkdir(parents=True)
        (root / "manifest.json").write_text('{"id":"alextjy.luna","version":"1"}')
        with patch.dict(os.environ, self.env, clear=True), patch.object(packages, "query", return_value="abcdefghij"):
            with self.assertRaises(ValueError):
                packages.command("update", "Plugins", root.name, "1")
            (root / ".git").mkdir()
            self.assertEqual(packages.command("update", "Plugins", root.name, "abcdefghij"),
                             ["omarchy", "plugin", "update", root.name])
            with self.assertRaises(ValueError):
                packages.command("remove", "Plugins", root.name, "abcdefghij")

    def test_broken_plugin_does_not_block_other_selected_plugins(self):
        broken = self.plugins / "broken"
        broken.mkdir(parents=True)
        (broken / "manifest.json").write_text("{")
        healthy = self.plugins / "weather"
        (healthy / ".git").mkdir(parents=True)
        (healthy / "manifest.json").write_text('{"id":"weather"}')
        with patch.dict(os.environ, self.env, clear=True), patch.object(packages, "query", return_value="0123456789"):
            group = packages.collect()["Plugins"]
            self.assertIn("broken", group["error"])
            self.assertEqual([row["name"] for row in group["items"]], ["weather"])
            target = ["Plugins", "weather", "0123456789"]
            for action in ("update", "remove"):
                self.assertEqual(packages.commands(action, target),
                                 [("Plugins", ["omarchy", "plugin", action, "weather"])])
                with self.assertRaises(ValueError):
                    packages.commands(action, target + ["Plugins", "broken", "1"])
            (healthy / "manifest.json").write_text('{"id":"replacement"}')
            with self.assertRaises(ValueError):
                packages.commands("remove", target)

    def test_mise_active_and_inactive_versions(self):
        tools = '{"node":[{"version":"22.5","requested_version":"22","active":true},{"version":"20.1"}]}'
        with patch.object(packages, "query", return_value=tools):
            self.assertEqual(packages.command("remove", "mise", "node", "22.5"),
                             ["mise", "unuse", "--global", "node@22"])
            self.assertEqual(packages.command("remove", "mise", "node", "20.1"),
                             ["mise", "uninstall", "node@20.1"])

    def test_flatpak_scoped_runtime_and_revision(self):
        ref = "org.example.App/x86_64/stable"
        runtime = "org.example.Platform/x86_64/24"
        installed = (f"user\t{ref}\t1\t{runtime}\tEditor\taaa\n"
                     f"user\t{runtime}\t\t\tLibraries\tbbb\nsystem\t{ref}\t2\t\tEditor\tccc")
        def flatpak(program, verb, *args):
            if verb == "list":
                return installed
            return f"app/{ref}\t1\tddd\tflathub\t4 MB\t9 MB\tEditor" if "--user" in args else ""

        with patch.object(updates, "query", flatpak):
            rows = list(packages.flatpak_packages())
            self.assertEqual(rows[1]["requiredBy"], ["user:" + ref])
            details = {}
            self.assertEqual(updates.flatpak_updates(details=details), [["user:" + ref, "aaa", "ddd"]])
            self.assertEqual(details["user:" + ref], dict(repository="flathub", downloadSize="4 MB",
                                                       installedSize="9 MB", description="Editor", installedVersion="1"))
            self.assertEqual(packages.command("update", "Flatpak", "user:" + ref, "1"),
                             ["flatpak", "update", "--user", ref])

    def test_flatpak_scope_failure_keeps_other_updates(self):
        ref = "org.example.App/x86_64/stable"
        (self.home / "flatpak").touch(mode=0o700)

        def query(program, *args, **kwargs):
            if program != "flatpak":
                return "{}" if program == "mise" else ""
            if args[0] == "list":
                return "\n".join(f"{scope}\t{ref}\t1\t\tEditor\taaa" for scope in ("system", "user"))
            self.assertEqual(args[0], "remote-ls")
            if "--" + failed in args:
                if invalid_version:
                    return f"app/{ref}\t{'x' * 257}\tbbb"
                raise ValueError("offline")
            return f"app/{ref}\t2\tbbb"

        with patch.dict(os.environ, self.env, clear=True), patch.object(updates, "query", query):
            for failed, working in (("system", "user"), ("user", "system")):
                for invalid_version in (False, True):
                    with self.subTest(failed=failed, invalid_version=invalid_version):
                        group = updates.check()["Flatpak"]
                        self.assertEqual(group["items"], [[working + ":" + ref, "1", "2"]])
                        self.assertIn(failed, group["error"])
                        self.assertIn("Invalid update list" if invalid_version else "offline", group["error"])

    def test_discovery_and_command_targets(self):
        with patch.object(packages, "query", return_value="extra/test.app 1-2\n    A test application") as query:
            result = packages.collect("Pacman", "test.app")
            self.assertEqual(result["Pacman"]["items"][0]["name"], "test.app")
            self.assertEqual(query.call_args.args[-1], r"test\.app")
        url = "https://github.com/demo/weather.git"
        with patch.object(packages, "query", side_effect=AssertionError("unexpected registry request")):
            self.assertEqual(packages.collect("", url)["Plugins"]["items"], [{"name": url}])
        self.assertEqual(packages.command("install", "Plugins", url, ""), ["omarchy", "plugin", "add", url])
        self.assertEqual(packages.command("install", "npm", "@scope/name", ""),
                         ["npm", "install", "--global", "--", "@scope/name"])
        for source, invalid in (("Pacman", "--help"), ("Pacman", "omarchy"), ("AUR", "a;b"),
                                ("npm", "file:pkg"), ("Plugins", "../test"), ("uv", "-e")):
            with self.assertRaises(ValueError):
                packages.command("install", source, invalid, "")

    def dispatch(self, *sources, failure="", code=0):
        # The child has a private PATH containing only these stand-ins.
        commands = (
            "omarchy", "omarchy-update-mise", "omarchy-update-aur-pkgs", "omarchy-snapshot",
            "omarchy-update-requires-free-space", "omarchy-update-stay-awake", "omarchy-update-dev",
            "omarchy-update-keyring", "omarchy-update-system-pkgs", "omarchy-update-apple-graphics",
            "omarchy-migrate", "omarchy-restart-shell", "omarchy-update-restart", "omarchy-hook",
            "omarchy-update-boot", "omarchy-update-legacy-mac-check", "sudo", "npm", "flatpak", "uv",
        )
        for command in commands:
            stub = self.home / command
            stub.write_text(f'#!/bin/bash\necho "{command} $*"\nif [[ $FAIL == {command} ]]; then exit 9; fi\n')
            stub.chmod(0o700)
        lock = self.home / "omarchy-update-lock"
        lock.write_text('#!/bin/bash\n[[ $1 == run && $2 == bash ]] || exit 2\nshift 2\nexec /bin/bash "$@"\n')
        lock.chmod(0o700)
        python = self.home / "python3"
        python.write_text(f'#!/bin/bash\nexec "{sys.executable}" "$@"\n')
        python.chmod(0o700)
        systemctl = self.home / "systemctl"
        systemctl.write_text('#!/bin/bash\nif [[ $1 == show ]]; then echo inactive; fi\n')
        systemctl.chmod(0o700)
        result = subprocess.run(["/bin/bash", plugin / "update", *sources], env=dict(self.env, FAIL=failure),
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, code, result.stderr)
        return [line.strip() for line in result.stdout.splitlines() if line.startswith(commands)]

    def test_locked_single_install_and_additional_updates(self):
        self.assertEqual(self.dispatch("package", "install", "Pacman", "ripgrep", ""),
                         ["sudo pacman -S --needed -- ripgrep"])
        self.assertEqual(self.dispatch("all", *updates.SOURCES, "npm", "uv", "Flatpak", failure="npm", code=9),
                         ["omarchy update -y", "omarchy plugin update --yes", "npm update --global",
                          "uv tool upgrade --all", "flatpak update"])

    def test_confirmed_package_actions_have_no_terminal_prompts(self):
        self.env["LUNA_NON_INTERACTIVE"] = "1"
        self.assertEqual(self.dispatch("package", "install", "Pacman", "ripgrep", ""),
                         ["sudo -n pacman -S --needed --noconfirm -- ripgrep"])
        url = "https://github.com/demo/weather.git"
        self.assertEqual(self.dispatch("package", "install", "Plugins", url, ""),
                         [f"omarchy plugin add {url} --yes"])
        self.assertEqual(self.dispatch("Flatpak"), ["flatpak update --noninteractive"])

    def test_batch_dispatch_stops_after_failure(self):
        args = ("package", "install", "Pacman", "editor", "", "npm", "@example/app", "",
                "Pacman", "viewer", "", "uv", "tool", "")
        expected = ["sudo pacman -S --needed -- editor viewer", "npm install --global -- @example/app",
                    "uv tool install tool"]
        self.assertEqual(self.dispatch(*args), expected)
        self.assertEqual(self.dispatch(*args, failure="npm", code=9), expected[:2])

    def test_mixed_update_runs_system_cleanup(self):
        timeout = self.home / "timeout"
        timeout.write_text('#!/bin/bash\n[[ $4 == uv && $5 == tool && $6 == list ]] || exit 2\necho "ruff v1"\n')
        timeout.chmod(0o700)
        for failure, code in [("", 0), ("uv", 9)]:
            commands = self.dispatch("Pacman", "package", "update", "uv", "ruff", "1", failure=failure, code=code)
            self.assertEqual(commands.count("omarchy-update-system-pkgs"), 1)
            self.assertIn("uv tool upgrade ruff", commands)
            self.assertEqual(commands[-1], "omarchy-update-stay-awake stop")

    def test_full_and_individual_updates(self):
        self.assertEqual(self.dispatch("all", *updates.SOURCES), ["omarchy update -y", "omarchy plugin update --yes"])
        self.assertEqual(self.dispatch("all", "AUR", "mise"), ["omarchy-update-aur-pkgs", "omarchy-update-mise"])
        self.assertEqual(self.dispatch("AUR"), ["omarchy-update-aur-pkgs"])
        self.assertEqual(self.dispatch("mise"), ["omarchy-update-mise"])
        self.assertEqual(self.dispatch("Plugins"), ["omarchy plugin update --yes"])
        for source in ("Pacman", "Omarchy"):
            commands = self.dispatch(source)
            self.assertEqual(commands.count("omarchy-update-system-pkgs"), 1)
            self.assertNotIn("omarchy-update-aur-pkgs", commands)
            self.assertNotIn("omarchy-update-mise", commands)
            self.assertIn("omarchy-update-boot", commands)
        self.assertNotIn("omarchy-update-system-pkgs", self.dispatch("dev-only"))

    def test_failed_upgrade_stops_before_migrations(self):
        commands = self.dispatch("Pacman", failure="omarchy-update-system-pkgs", code=9)
        self.assertNotIn("omarchy-migrate", commands)
        self.assertEqual(commands[-1], "omarchy-update-stay-awake stop")
        if Path("/run/systemd/system").is_dir():
            self.assertIn("sudo systemctl stop archlinux-keyring-wkd-sync.timer", commands)
            self.assertIn("sudo systemctl start archlinux-keyring-wkd-sync.timer", commands)

    def test_failed_optional_source_does_not_skip_others(self):
        commands = self.dispatch("all", "AUR", "mise", "Plugins", failure="omarchy-update-aur-pkgs", code=9)
        self.assertEqual(commands, ["omarchy-update-aur-pkgs", "omarchy-update-mise", "omarchy plugin update --yes"])


class AppImageTests(unittest.TestCase):
    source = "zsync|https://download.example.org/files/editor.AppImage.zsync"

    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix="AppImage test ")
        self.addCleanup(directory.cleanup)
        self.home = Path(directory.name)
        self.env = dict(HOME=directory.name, PATH=directory.name, OMARCHY_PATH="/usr/share/omarchy")
        env = patch.dict(os.environ, self.env, clear=True)
        env.start()
        self.addCleanup(env.stop)
        self.file = self.home / "Editor-1.0-x86_64.appimage"
        self.file.write_bytes(self.image())
        self.folder = appimages.app_dir("Editor")
        self.entry = appimages.launcher(self.folder)
        self.stub("bash", 'exec /bin/bash "$@"')
        self.stub("python3", f'exec "{sys.executable}" "$@"')
        self.stub("omarchy-update-lock", '[[ $1 == run ]] || exit 2\nshift\nexec "$@"')

    def stub(self, name, body):
        path = self.home / name
        path.write_text("#!/bin/bash\n" + body + "\n")
        path.chmod(0o700)

    def image(self, source="", revision=1, machine=62):
        # Minimal ELF64 section table with a fixed-size update field and a
        # SquashFS superblock. No executable instructions or external tools.
        data = bytearray(1120)
        data[:11] = b"\x7fELF\x02\x01\x01\x00AI\x02"
        struct.pack_into("<HH", data, 16, 3, machine)
        struct.pack_into("<Q", data, 40, 832)
        struct.pack_into("<HHH", data, 58, 64, 3, 1)
        strings = b"\0.shstrtab\0.upd_info\0"
        data[64:64 + len(strings)] = strings
        data[128:128 + len(source)] = source.encode()
        struct.pack_into("<I20xQQ", data, 896, 1, 64, len(strings))
        struct.pack_into("<I20xQQ", data, 960, 11, 128, 512)
        data[1024:1028] = b"hsqs"
        struct.pack_into("<Q", data, 1064, 96)
        data[-1] = revision
        return bytes(data)

    def dispatch(self, *args, success=True):
        result = subprocess.run(["/bin/bash", plugin / "update", *args], capture_output=True, text=True)
        self.assertEqual(result.returncode == 0, success, result.stderr + result.stdout)
        return result

    def install(self, path=None, success=True):
        path = path or self.file
        self.dispatch("package", "install", "AppImage", path, appimages.identity(path.lstat()), success=success)

    def configured_install(self, options, success=True, **settings):
        request = self.home / "settings.json"
        request.write_text(json.dumps({"name": "Editor", "options": options, **settings}))
        request.chmod(0o600)
        return self.dispatch("package", "install", "AppImage", self.file, appimages.identity(self.file.lstat()),
                             "--options", request, success=success)

    def settings(self):
        app = appimages.record(self.folder)
        result = subprocess.run([sys.executable, "-B", plugin / "appimages.py", "settings",
                                 app["name"], app["version"]], check=True, capture_output=True)
        return json.loads(result.stdout)

    def configure(self, current, success=True, **changes):
        request = self.home / "settings.json"
        values = dict(name=current["name"], revision=current["revision"], options=current["options"],
                      icon=current.get("customIcon", ""), hadShortcut=current["options"]["desktop"])
        request.write_text(json.dumps(values | changes))
        request.chmod(0o600)
        return self.dispatch("package", "configure", "AppImage", current["name"], current["version"],
                             "--options", request, success=success)

    def test_edit_installed_app_and_reapply_preset(self):
        self.stub("omarchy-shell", '''case "$4" in
  status) if [[ -e "$HOME/shortcut" ]]; then echo yes; else echo no; fi ;;
  add) echo "$3" > "$HOME/shortcut"; echo ok ;;
  remove) /bin/rm "$HOME/shortcut"; echo ok ;;
esac''')
        self.file.write_bytes(self.image(self.source))
        self.configured_install(dict(arguments='--name "A B"', environment="QT_DEBUG=1",
                                     directory=str(self.home), updates="file"))
        self.file.unlink()
        before = appimages.record(self.folder)
        preset = dict(desktop=True, terminal="always", updates="manual")
        appimage_options.save_preset(preset, False)
        current = self.settings()
        self.assertTrue(current["online"])
        self.assertEqual(current["options"], before["options"])
        self.assertEqual(current["preset"], preset)
        icon = base64.b64encode((plugin / "art/desktop.png").read_bytes()).decode()
        edited = current["options"] | current["preset"] | dict(autostart=True, customIcon=True)
        self.configure(current, name="编辑器", options=edited, icon=icon, savePreset=True, includeLaunch=True)
        changed = appimages.record(self.folder)
        self.assertNotEqual(changed["icon"], before["icon"])
        self.assertEqual(changed, before | dict(name="编辑器", options=edited, files=changed["files"], icon=changed["icon"]))
        self.assertEqual((self.folder / "app.AppImage").read_bytes(), self.image(self.source))
        self.assertEqual((self.home / "shortcut").read_text().strip(), self.entry.stem)
        startup = self.home / ".config/autostart" / self.entry.name
        self.assertIn('"omarchy-launch-tui" "--title=编辑器"', startup.read_text())
        self.assertIn("Terminal=true", self.entry.read_text())
        self.assertIn('"' + edited["environment"] + '"', self.entry.read_text())
        self.assertIn(f"Path={self.home}", self.entry.read_text())
        again = self.settings()
        self.assertEqual(again["options"], edited)
        self.assertEqual(again["customIcon"], icon)
        self.assertEqual(again["icon"], current["icon"])
        self.assertEqual(again["preset"], preset | dict(arguments=edited["arguments"], environment="QT_DEBUG=1"))
        self.offer(self.image(self.source, revision=2))
        row, = appimages.check()["items"]
        self.assertEqual(row[0], "编辑器")
        self.dispatch("package", "update", "AppImage", *row)
        updated = self.settings()
        self.assertEqual(updated["options"], edited)
        self.assertEqual(updated["customIcon"], icon)
        self.configure(updated, options=edited | dict(autostart=False, desktop=False, customIcon=False, updates="file"))
        self.assertFalse(os.path.lexists(startup))
        self.assertFalse((self.home / "shortcut").exists())
        self.assertEqual((self.folder / before["icon"]).read_bytes(), base64.b64decode(current["icon"]))
        self.assertEqual(appimages.check()["items"], [])
        self.dispatch("package", "remove", "AppImage", "编辑器", updated["version"])
        self.assertFalse(os.path.lexists(self.entry))

    def test_edit_conflicts_stale_requests_and_user_shortcuts(self):
        self.install()
        current = self.settings()
        startup = self.home / ".config/autostart" / self.entry.name
        startup.parent.mkdir(parents=True)
        startup.write_text("personal")
        self.configure(current, success=False, name="Other", options=dict(autostart=True, terminal="always"),
                       savePreset=True)
        self.assertEqual(self.settings(), current)
        self.assertFalse(appimage_options.preset_path().exists())
        self.assertEqual(startup.read_text(), "personal")
        startup.unlink()
        with patch.object(Path, "symlink_to", side_effect=OSError("read-only")):
            with self.assertRaises(OSError):
                appimages.configure(appimages.record(self.folder), dict(current, options=dict(autostart=True)))
        self.assertEqual(self.settings(), current)
        self.configure(current, options=dict(autostart=True, arguments="--original"))
        self.configure(current, success=False, options=dict(arguments="--stale"))
        self.assertIn('"--original"', self.entry.read_text())
        startup.unlink()
        startup.write_text("personal")
        self.stub("omarchy-shell", '[[ $4 == status ]] && echo yes || echo "$4" >> "$HOME/edits"')
        manual = self.settings()
        self.assertFalse(manual["options"]["autostart"])
        self.assertTrue(manual["options"]["desktop"])
        self.configure(manual, name="Other")
        self.assertFalse((self.home / "edits").exists())
        self.assertEqual(startup.read_text(), "personal")
        self.install()
        self.assertEqual({row["name"] for row in appimages.installed()}, {"Other", "Editor"})
        other = self.settings()
        self.configure(other, success=False, name="editor")
        self.assertIn("Name=Other", self.entry.read_text())
        (self.folder / "launcher.desktop").write_text("my launcher")
        self.configure(other, success=False)
        self.assertEqual(self.entry.read_text(), "my launcher")

    def test_edit_legacy_app(self):
        self.install()
        data = appimages.record(self.folder)
        for field in ("id", "options", "terminal"):
            data.pop(field)
        icon = data.pop("icon")
        legacy_icon = self.folder / "icon.png"
        (self.folder / icon).rename(legacy_icon)
        del data["files"][icon]
        data["files"]["icon.png"] = appimages.identity(legacy_icon.stat())
        self.entry.write_text(self.entry.read_text().replace(icon, "icon.png"))
        data["files"]["launcher.desktop"] = appimages.identity(self.entry.stat())
        (self.folder / "record.json").write_text(json.dumps(data))
        current = self.settings()
        self.assertEqual(current["options"], appimage_options.DEFAULTS)
        self.configure(current, name="New name", options=dict(arguments="--open"))
        self.assertIn('"--open"', self.entry.read_text())
        self.file.write_bytes(self.image(revision=2))
        self.dispatch("package", "replace", "AppImage", "New name", current["version"],
                      self.file, appimages.identity(self.file.stat()))
        self.assertIn("Name=New name", self.entry.read_text())
        self.assertIn('"--open"', self.entry.read_text())

    def test_preset_and_custom_shortcuts_follow_local_updates(self):
        self.stub("omarchy-shell", 'echo "$*" >> "$HOME/shortcuts"\necho ok')
        icon = (plugin / "art/desktop.png").read_bytes()
        options = dict(desktop=True, terminal="always", autostart=True, updates="manual", customIcon=True,
                       arguments='--title "My Editor" "$HOME" %u', environment="MODE=a b\nEDITOR_TEST=1",
                       directory=str(self.home))
        self.configured_install(options, name="编辑器", icon=base64.b64encode(icon).decode(), savePreset=True)
        folder = appimages.app_dir("编辑器")
        entry = appimages.launcher(folder)
        startup = self.home / ".config/autostart" / entry.name
        self.assertEqual(startup.readlink(), folder / "startup.desktop")
        login = startup.read_text()
        self.assertIn('Exec="omarchy-launch-tui" "--title=编辑器" "env"', login)
        self.assertIn("Terminal=false", login)
        icon_path = folder / appimages.record(folder)["icon"]
        self.assertEqual(icon_path.read_bytes(), icon)
        text = entry.read_text()
        self.assertIn("Name=编辑器\n", text)
        self.assertIn("Terminal=true", text)
        self.assertIn(f"Path={self.home}\n", text)
        self.assertIn('"MODE=a b" "EDITOR_TEST=1"', text)
        self.assertIn(r'"--title" "My Editor" "\\$HOME" "%%u"', text)
        self.assertEqual(appimage_options.read_preset(), dict(desktop=True, terminal="always", updates="manual"))
        self.assertEqual(appimage_options.preset_path().stat().st_mode & 0o777, 0o600)
        settings = self.home / ".config/omarchy/luna-settings.json"
        settings.write_text('{"showIcons":true}')
        appimage_options.save_preset(appimage_options.DEFAULTS, False)
        self.assertFalse(appimage_options.preset_path().exists())
        self.assertEqual(settings.read_text(), '{"showIcons":true}')
        app = appimages.record(folder)
        self.file.write_bytes(self.image(revision=2))
        self.dispatch("package", "replace", "AppImage", app["name"], app["version"],
                      self.file, appimages.identity(self.file.stat()))
        self.assertEqual(startup.read_text(), login)
        self.assertEqual(entry.read_text(), text)
        self.assertEqual(icon_path.read_bytes(), icon)
        self.assertEqual(appimages.record(folder)["options"], options)
        appimages.remove(appimages.record(folder))
        self.assertFalse(os.path.lexists(startup))
        self.assertEqual((self.home / "shortcuts").read_text().splitlines(),
                         [f"alextjy.luna appImageShortcut {entry.stem} {action}" for action in ("add", "remove")])

    def test_preview_preset_and_invalid_launch_settings(self):
        stamp = appimages.identity(self.file.stat())
        options = dict(arguments='--title "桌面"', environment="QT_QPA_PLATFORM=wayland")
        self.configured_install(options, savePreset=True, includeLaunch=True)
        preset = appimage_options.read_preset()
        self.assertEqual(preset["arguments"], options["arguments"])
        self.assertEqual(preset["environment"], options["environment"])
        result = subprocess.run([sys.executable, "-B", plugin / "appimages.py", "preview", self.file, stamp],
                                check=True, capture_output=True)
        preview = json.loads(result.stdout)
        self.assertEqual(preview["preset"], preset)
        self.assertEqual((preview["name"], preview["version"]), ("Editor", "1.0"))
        self.assertFalse(preview["online"])
        self.configured_install({}, savePreset=True, success=False)
        self.assertEqual(appimage_options.read_preset(), preset)
        appimages.remove(appimages.record(self.folder))
        for invalid in (dict(arguments='"'), dict(environment="not a variable"), dict(environment="A=b\nExec=hi\nx"),
                        dict(directory="relative"), dict(directory=str(self.home / "absent")),
                        dict(terminal=True), dict(updates="wrong"), dict(customIcon=True)):
            self.configured_install(invalid, savePreset=True, success=False)
            self.assertFalse(self.folder.exists())
        self.assertEqual(appimage_options.read_preset(), preset)
        appimage_options.preset_path().write_text('{"autostart": true}')
        preview = appimages.preview(self.file, stamp)
        self.assertEqual(preview["preset"], {})
        self.assertTrue(preview["warning"])
        self.file.write_bytes(self.image(revision=2))
        with self.assertRaises(ValueError):
            appimages.preview(self.file, stamp)

    def test_startup_conflict_and_legacy_records(self):
        startup = self.home / ".config/autostart" / self.entry.name
        startup.parent.mkdir(parents=True)
        startup.write_text("unrelated")
        self.configured_install(dict(autostart=True), success=False)
        self.assertFalse(self.folder.exists())
        self.assertFalse(os.path.lexists(self.entry))
        self.assertEqual(startup.read_text(), "unrelated")
        startup.unlink()
        self.configured_install(dict(autostart=True))
        startup.unlink()
        startup.write_text("changed")
        appimages.remove(appimages.record(self.folder))
        self.assertEqual(startup.read_text(), "changed")
        self.install()
        data = appimages.record(self.folder)
        del data["options"]
        (self.folder / "record.json").write_text(json.dumps(data))
        self.assertEqual(appimages.record(self.folder)["options"], appimage_options.DEFAULTS)
        appimages.remove(appimages.record(self.folder))

    def test_update_policy_is_per_app_and_preserved_online(self):
        self.file.write_bytes(self.image(self.source))
        self.offer(self.image(self.source, revision=2))
        self.configured_install(dict(updates="file"))
        with patch.object(appimages, "latest", side_effect=AssertionError("network request")):
            self.assertEqual(appimages.check(True), {"items": [], "error": ""})
        appimages.remove(appimages.record(self.folder))
        self.configured_install(dict(updates="manual", terminal="always", arguments="--test"))
        with patch.object(appimages, "auto_enabled", return_value=True):
            report = appimages.check(True)
        self.assertEqual(report["error"], "")
        row, = report["items"]
        self.dispatch("package", "update", "AppImage", *row)
        self.assertEqual(appimages.record(self.folder)["options"]["updates"], "manual")
        self.assertIn("Terminal=true", self.entry.read_text())
        self.assertIn('"--test"', self.entry.read_text())

    def test_local_install_replace_remove_and_ownership(self):
        self.install()
        self.install(success=False)
        row, = packages.installed("AppImage")
        self.assertFalse(row["updatable"])
        self.assertEqual(row["name"], "Editor")
        self.assertTrue(row["version"].startswith("1.0"))
        self.assertEqual(row["sizeBytes"], self.file.stat().st_size)
        self.assertFalse(os.access(self.file, os.X_OK))
        binary = self.folder / "app.AppImage"
        self.assertTrue(os.access(binary, os.X_OK))
        self.assertIn(f'Exec="{binary}"', self.entry.read_text())
        self.assertEqual(appimages.check(), {"items": [], "error": ""})
        replacement = self.home / "Editor update.AppImage"
        replacement.write_bytes(self.image(revision=2))
        args = ["AppImage", "Editor", row["version"]]
        self.dispatch("package", "replace", *args, replacement, appimages.identity(replacement.stat()))
        self.assertEqual(binary.read_bytes(), replacement.read_bytes())
        self.dispatch("package", "remove", *args, success=False)
        row, = appimages.installed()
        self.dispatch("package", "remove", "AppImage", row["name"], row["version"])
        self.assertFalse(self.folder.exists())
        self.assertFalse(os.path.lexists(self.entry))
        self.assertEqual(self.file.read_bytes(), self.image())
        self.assertEqual(replacement.read_bytes(), self.image(revision=2))
        self.entry.write_text("user shortcut")
        self.install(success=False)
        self.assertEqual(self.entry.read_text(), "user shortcut")
        self.entry.unlink()
        self.install()
        self.entry.unlink()
        self.install()  # Recovery after the directory was published.
        self.assertTrue(self.entry.is_symlink())
        self.entry.unlink()
        self.entry.write_text("user shortcut")
        self.dispatch("package", "remove", *args)
        self.assertEqual(self.entry.read_text(), "user shortcut")

    def test_invalid_or_changed_file(self):
        for contents in (b"#!/bin/bash\nexit 0\n", self.image()[:-1], b"\x7fELF" + bytes(100)):
            self.file.write_bytes(contents)
            self.install(success=False)
        old = appimages.identity(self.file.stat())
        self.file.write_bytes(self.image())
        self.dispatch("package", "install", "AppImage", self.file, old, success=False)
        link = self.home / "link.AppImage"
        link.symlink_to(self.file)
        self.install(link, success=False)
        self.assertFalse(self.entry.exists())
        self.install()
        app = appimages.record(self.folder)
        binary = self.folder / "app.AppImage"
        binary.write_bytes(b"user edit")
        self.dispatch("package", "remove", "AppImage", app["name"], app["version"], success=False)
        self.assertEqual(binary.read_bytes(), b"user edit")
        self.assertTrue(self.entry.is_symlink())

    def offer(self, contents):
        checksum = hashlib.sha1(contents).hexdigest()
        header = ("zsync: 0.6.2\nFilename: Editor-2.0.AppImage\nURL: new.AppImage\n"
                  f"Length: {len(contents)}\nSHA-1: {checksum}\n\n")
        (self.home / "header").write_text(header)
        (self.home / "new").write_bytes(contents)
        self.stub("curl", r'''
case "${!#}" in
    https://download.example.org/files/editor.AppImage.zsync) /bin/cat "$HOME/header" ;;
    https://download.example.org/files/new.AppImage)
        while [[ $# -gt 1 && $1 != --output ]]; do shift; done
        [[ $1 == --output ]] || exit 3
        /bin/cp "$HOME/new" "$2" ;;
    *) exit 22 ;;
esac''')
        return header.encode()

    def test_update_by_source_rechecks_release_and_preserves_previous(self):
        original = self.image(self.source)
        self.file.write_bytes(original)
        self.install()
        new = self.image(self.source, 2)
        self.offer(new)
        with patch.object(updates, "query", return_value="{}"):
            group = updates.check()["AppImage"]
        row, = group["items"]
        self.assertEqual(group["details"], [dict(repository="download.example.org", downloadSize=f"{len(new)} B")])
        self.assertTrue(row[2].startswith("2.0"))
        binary = self.folder / "app.AppImage"
        for invalid in (b"partial download", self.image(self.source, 3), self.image(self.source, 2, machine=183)):
            (self.home / "new").write_bytes(invalid)
            self.dispatch("package", "update", "AppImage", *row, success=False)
            self.assertEqual(binary.read_bytes(), original)
        self.offer(self.image(self.source, 3))
        self.dispatch("package", "update", "AppImage", *row, success=False)
        self.assertEqual(binary.read_bytes(), original)
        self.offer(new)
        self.dispatch("all", "package", "update", "AppImage", *row)
        self.assertEqual(binary.read_bytes(), new)
        self.assertEqual(appimages.check()["items"], [])

    def test_failed_updates_keep_the_installed_build(self):
        original = self.image(self.source)
        self.file.write_bytes(original)
        self.install()
        app = appimages.record(self.folder)
        for contents, digest in [(self.image(self.source, 2, machine=183), ""),
                                 (self.image("zsync|https://other.example.org/app.zsync", 2), ""),
                                 (self.image(self.source, 2), "a" * 64)]:
            self.offer(contents)
            release = appimage_updates.Release("https://download.example.org/files/new.AppImage",
                                               "Editor-2.0.AppImage", len(contents),
                                               hashlib.sha1(contents).hexdigest(), digest)
            with self.assertRaises(ValueError):
                appimages.install(previous=app, release=release)
            appimages.verify(self.folder, app)
            self.assertEqual((self.folder / "app.AppImage").read_bytes(), original)
        self.assertTrue(appimages.older_version(app, "0.9.1"))
        self.assertFalse(appimages.older_version(app, "1.0.0"))
        self.stub("curl", "echo offline >&2\nexit 1")
        report = appimages.check(True)
        self.assertIn("offline", report["error"])
        self.assertFalse(report["items"])
        self.assertEqual(list(appimages.library().iterdir()), [self.folder])

    def test_automatic_install_and_policy(self):
        self.file.write_bytes(self.image(self.source))
        self.install()
        new = self.image(self.source, 2)
        self.offer(new)
        self.stub("omarchy-shell", "echo false")
        self.stub("busctl", "echo 'b false'")
        config = self.home / ".config/omarchy"
        config.mkdir(parents=True)
        (config / "shell.json").write_text('{"alextjy.luna":{}}')
        settings = config / "luna-settings.json"
        self.assertTrue(appimages.check(True)["items"])
        settings.write_text('{"autoUpdateAppImages":true,"updateInterval":0}')
        self.assertTrue(appimages.check(True)["items"])
        settings.write_text('{"autoUpdateAppImages":true,"updateInterval":60}')
        self.stub("omarchy-shell", "echo true")
        self.assertTrue(appimages.check(True)["items"])
        self.stub("omarchy-shell", "echo false")
        self.assertTrue(appimages.check()["items"])
        self.stub("busctl", "echo 'b true'")
        self.assertTrue(appimages.check(True)["items"])
        self.stub("busctl", "echo 'b false'")
        self.stub("omarchy-update-lock", "echo busy >&2\nexit 1")
        busy = appimages.check(True)
        self.assertTrue(busy["items"])
        self.assertIn("busy", busy["error"])
        self.stub("omarchy-update-lock", 'shift\nexec "$@"')
        with patch.object(updates, "query", return_value="{}"):
            result = updates.check(True)["AppImage"]
        self.assertEqual(result, {"items": [], "error": "", "updated": ["Editor"]})
        self.assertEqual((self.folder / "app.AppImage").read_bytes(), new)

    def test_github_matching_and_https(self):
        source = "gh-releases-zsync|org|project|latest|Editor-*.AppImage.zsync"
        new = self.image(source, 2)
        header = self.offer(new)
        url = "https://github.com/org/project/releases/download/v2/Editor-2.0.AppImage"
        digest = hashlib.sha256(new).hexdigest()
        assets = [dict(name="Editor-2.0.AppImage.zsync", browser_download_url=url + ".zsync"),
                  dict(name="Editor-2.0.AppImage", browser_download_url=url, size=len(new), digest="sha256:" + digest)]
        with patch.object(appimage_updates, "fetch", side_effect=[json.dumps({"assets": assets}), header]):
            release = appimage_updates.latest(source)
            self.assertEqual(release.url, url)
            self.assertEqual(release.sha256, digest)
        assets.append(dict(name="Editor-arm64.AppImage.zsync"))
        with patch.object(appimage_updates, "fetch", return_value=json.dumps({"assets": assets})):
            with self.assertRaises(ValueError):
                appimage_updates.latest(source)
        with patch.object(appimage_updates, "fetch", return_value=header.replace(b"new.AppImage", b"file:///tmp")):
            with self.assertRaises(ValueError):
                appimage_updates.latest(self.source)
        for invalid in ("", "zsync|http://example.com", "zsync|file:///tmp", "gh-releases-zsync|a/b|x|latest|*"):
            self.assertFalse(appimage_updates.update_source(invalid))


class LayoutTests(unittest.TestCase):
    def test_retire_stock_indicator_and_restore_user_settings(self):
        indicator = {"id": "omarchy.system-update"}
        original = {"bar": {"layout": {"right": [indicator, {"id": "third.party"}]}}}
        config = copy.deepcopy(original)
        layout.activate(config, "HH:mm")
        self.assertNotIn(indicator, config["bar"]["layout"]["tray"])
        # Reconstruct the previous installed layout, then edit another widget.
        saved = config[layout.PLUGIN]
        saved["layoutVersion"] = 3
        saved["applied"]["layout"]["tray"].append(indicator)
        config["bar"] = copy.deepcopy(saved["applied"])
        config["bar"]["layout"]["tray"][0]["changed"] = True
        layout.activate(config, "HH:mm")
        layout.activate(config, "HH:mm")
        self.assertNotIn(indicator, config["bar"]["layout"]["tray"])
        layout.deactivate(config)
        original["bar"]["layout"]["right"][1]["changed"] = True
        self.assertEqual(config, original)


if __name__ == "__main__":
    unittest.main()
