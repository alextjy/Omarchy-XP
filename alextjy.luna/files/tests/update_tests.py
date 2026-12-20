"""Exercise update reporting and routing without using the machine's package managers."""
import copy
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

plugin = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(plugin))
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
                self.assertTrue(Path(kwargs["env"]["CHECKUPDATES_DB"]).is_dir())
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
                "yay": (0, "code-bin 1:2.0-3 -> 1:3.0-1\ngcc14 1 -> 2\n", ""),
                "mise": (0, '{"node":{"current":"22.1","requested":"22","latest":"22.8"}}', ""),
            })
        self.assertEqual([report[name]["items"] for name in updates.SOURCES], [
            [["omarchy", "4.6-1", "4.6-2"]], [["linux", "1", "2"]],
            [["code-bin", "1:2.0-3", "1:3.0-1"]], [["node", "22.1", "22.8"]],
            [["test.plugin", "aaa", "bbb"]],
        ])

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
            return f"app/{ref}\t1\tddd" if "--user" in args else ""

        with patch.object(updates, "query", flatpak):
            rows = list(packages.flatpak_packages())
            self.assertEqual(rows[1]["requiredBy"], ["user:" + ref])
            self.assertEqual(updates.flatpak_updates(), [["user:" + ref, "aaa", "ddd"]])
            self.assertEqual(packages.command("update", "Flatpak", "user:" + ref, "1"),
                             ["flatpak", "update", "--user", ref])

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
