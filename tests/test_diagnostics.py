"""Exercise doctor without connecting to a desktop or using the host installation."""
from contextlib import redirect_stdout
import io
import json
import os
from pathlib import Path
import subprocess
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from luna_installer import diagnostics, digest
from luna_installer.desktop import Desktop
from luna_installer.journal import Journal


class DiagnosticsTests(unittest.TestCase):
    def setUp(self):
        self.home = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.enterContext(patch.dict(os.environ, {"HOME": str(self.home)}, clear=True))
        self.enterContext(patch("luna_i18n.messages", {}))
        self.desktop = Desktop(self.home / "checkout", self.home)
        self.journal = Journal(self.home)
        self.write(self.desktop.source / "VERSION", "1.7.0-rc.1")
        self.enterContext(patch.object(diagnostics.boot, "boot_files", (self.home / "boot.png",)))
        self.enterContext(patch.object(diagnostics.boot, "boot_rebuild", self.home / "rebuild"))
        self.enterContext(patch.object(
            diagnostics, "_dependencies", return_value=({}, {"hyprland": "0.57.2", "Qt6Core": "6.12.1"})))
        self.replies = {
            ("omarchy-version",): "4.6.1-1",
            ("qs", "--version", "-v"): "Quickshell: 0.3.2 (secret)\nQt: 6.12.1 (built against 6.12.1)\nsecret",
            ("hyprctl", "-j", "version"): '{"version":"0.57.2","branch":"secret"}',
            ("hyprctl", "-j", "plugin", "list"): '[{"name":"luna-frame","version":"1.7"}]',
            ("omarchy-shell", "shell", "ping"): "ok",
            ("omarchy-shell", "shell", "listPlugins"): '[{"id":"alextjy.luna-lock","enabled":true}]',
            ("omarchy-shell", "lock", "status"): "secret",
            ("omarchy-shell", "alextjy.luna", "ping"): "ok",
        }
        self.enterContext(patch.object(diagnostics, "_query", side_effect=self.reply))

    def reply(self, *args):
        return self.replies[args]

    def write(self, path, content="data"):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content)

    def report(self, expected=0):
        output = io.StringIO()
        with redirect_stdout(output):
            status = diagnostics.doctor(self.desktop, json_output=True)
        self.assertEqual(status, expected, output.getvalue())
        self.assertNotIn(str(self.home), output.getvalue())
        self.assertNotIn("secret", output.getvalue())
        data = json.loads(output.getvalue())
        self.assertIs(data["ok"], expected == 0)
        return data["text"]

    def install(self):
        desktop = self.desktop
        self.write(desktop.state / "current/theme.name", "omarchy-xp")
        self.write(desktop.theme / "luna")
        self.write(desktop.hook)
        self.write(desktop.shell, json.dumps({
            desktop.plugin.name: {"layoutVersion": 4},
            "bar": {"layout": {"left": [{"id": desktop.plugin.name, "taskbar": True}]}},
        }))
        self.write(desktop.plugin / "manifest.json", '{"id":"alextjy.luna"}')
        self.write(desktop.lock / "manifest.json", json.dumps({
            "id": desktop.lock.name, "omarchy": {"clonedFrom": "omarchy.lock"}}))
        for path in ("BarWidget.qml", "capture/liblunacapture.so", "luna.lua"):
            self.write(desktop.plugin / path)
        for path in ("Luna.qml", "Service.qml"):
            self.write(desktop.lock / path)
        self.write(desktop.toggle)
        frame = desktop.state / "luna-frame"
        self.write(frame / "current", "luna-0.57.2-1234.so")
        self.write(frame / "luna-0.57.2-1234.so")
        files = desktop.state / "luna-files/luna-files"
        self.write(files)
        files.chmod(0o755)
        self.journal.prepare()
        self.write(self.journal.staged(desktop.hook), "new")
        info = self.journal.begin([desktop.hook], desktop.shell, {})
        self.write(desktop.hook, "new")
        info.update(phase="installed", theme="secret")
        self.journal.save(info)
        return info

    def test_offline_clean_home_plain_text_matches_json(self):
        text = self.report()
        self.assertIn("1.7.0-rc.1", text)
        self.assertIn("Offline", text)
        self.assertIn("No managed Luna installation.", text)
        self.assertNotIn("Boot image", text)
        output = io.StringIO()
        with redirect_stdout(output):
            self.assertEqual(diagnostics.doctor(self.desktop), 0)
        self.assertEqual(output.getvalue(), text + "\n")
        self.assertFalse(self.desktop.state.exists())

    def test_preflight_blocks_low_space_and_accepts_boundary(self):
        minimum = diagnostics.MIN_FREE_MIB * 1024 ** 2
        usage = SimpleNamespace(free=minimum - 1)
        with patch.object(diagnostics.shutil, "disk_usage", return_value=usage):
            with self.assertRaisesRegex(RuntimeError, f"{diagnostics.MIN_FREE_MIB} MiB"):
                diagnostics.preflight(self.desktop)
            self.assertIn("[Error] Disk space", self.report(1))
            usage.free = minimum
            diagnostics.preflight(self.desktop)
        self.assertFalse(self.desktop.state.exists())

    def test_preflight_only_blocks_confirmed_hyprland_mismatch(self):
        diagnostics.preflight(self.desktop)
        os.environ["HYPRLAND_INSTANCE_SIGNATURE"] = "secret"
        key = ("hyprctl", "-j", "version")
        for reply in (None, "invalid", '{"version":"v0.57.2"}', '{"tag":"v0.57.2"}'):
            self.replies[key] = reply
            diagnostics.preflight(self.desktop)
        self.replies[key] = '{"version":"0.56.0","branch":"secret"}'
        with self.assertRaisesRegex(RuntimeError, "0.57.2.*0.56.0.*Hyprland") as error:
            diagnostics.preflight(self.desktop)
        self.assertNotIn("secret", str(error.exception))
        self.assertFalse(self.desktop.state.exists())

    def test_active_session_is_read_only_and_uses_live_checks(self):
        self.install()
        os.environ.update(XDG_RUNTIME_DIR=str(self.home), HYPRLAND_INSTANCE_SIGNATURE="secret")
        before = {path: digest(path) for path in self.home.rglob("*")}
        self.assertIn("[OK] Taskbar", self.report())
        self.assertEqual(before, {path: digest(path) for path in self.home.rglob("*")})
        self.replies["omarchy-shell", "alextjy.luna", "ping"] = "secret"
        self.replies["omarchy-shell", "shell", "listPlugins"] = "[]"
        self.replies["hyprctl", "-j", "plugin", "list"] = "secret"
        self.replies["hyprctl", "-j", "version"] = '{"version":"0.56.0"}'
        text = self.report(1)
        for label in ("Taskbar", "Window plugin", "Lock screen", "Hyprland"):
            self.assertIn("[Error] " + label, text)

    def test_same_version_different_hyprland_build(self):
        os.environ["HYPRLAND_INSTANCE_SIGNATURE"] = "secret"
        header = self.home / "version.h"
        self.write(header, '#define GIT_COMMIT_HASH "' + "a" * 40 + '"')
        self.replies["hyprctl", "-j", "version"] = json.dumps({"version": "0.57.2", "commit": "b" * 40})
        with patch.object(diagnostics, "HYPRLAND_HEADER", header):
            with self.assertRaisesRegex(RuntimeError, "build mismatch"):
                diagnostics.preflight(self.desktop)

    def test_quickshell_flags_and_qt_runtime(self):
        self.replies["qs", "--version", "-v"] = (
            "Quickshell: 0.3.2\nQt: 6.12.1 (built against 6.10.0)\n  Session Lock: OFF\nsecret")
        text = self.report(1)
        self.assertIn("6.10.0", text)
        self.assertIn("[Error] Quickshell", text)

    def test_other_theme_does_not_require_running_frame_or_taskbar(self):
        self.install()
        self.write(self.desktop.state / "current/theme.name", "secret")
        self.desktop.toggle.unlink()
        self.write(self.desktop.shell, "{}")
        self.assertIn("Another theme", self.report())
        (self.desktop.state / "luna-files/luna-files").chmod(0o644)
        self.assertIn("[Error] File manager", self.report(1))

    def test_upgrades_preserve_first_backup_and_detect_damage(self):
        info = self.install()
        upgrade = Journal(self.home, upgrade=True)
        upgrade.prepare()
        self.assertIn("Interrupted upgrade", self.report(1))
        upgrade.save({"phase": "applying", "transaction": info["transaction"]})
        self.assertIn("[OK] First backup", self.report())
        backup = self.journal.backup / self.journal.relative(self.desktop.hook)
        backup.write_text("secret")
        self.assertIn("[Error] First backup", self.report(1))
        self.assertTrue(upgrade.manifest.exists())

    def test_incomplete_rollback_is_reported_without_disclosing_paths(self):
        info = self.install()
        upgrade = Journal(self.home, upgrade=True)
        upgrade.prepare()
        self.write(upgrade.staged(self.desktop.hook), "next")
        plan = upgrade.begin([self.desktop.hook], self.desktop.shell, info, version="1.7.0")
        self.write(self.desktop.hook, "next")
        self.journal.commit_upgrade(info, upgrade, plan)
        self.assertIn("[OK] First backup", self.report())
        record = self.journal.rollback_record(info["rollback"])
        (record.backup / record.relative(self.desktop.hook)).unlink()
        text = self.report(1)
        self.assertIn("No previous version available", text)
        self.assertIn("[OK] First backup", text)
        self.assertTrue(record.manifest.exists())

    def test_bad_paths_and_config_never_echo_user_data(self):
        self.write(self.desktop.shell, '{"bar":"secret"}')
        self.write(self.desktop.shell.with_name("luna-settings.json"), "secret")
        self.write(self.journal.manifest, '{"original":{"../secret":"secret"}}')
        text = self.report(1)
        for label in ("Installation journal", "shell.json", "luna-settings.json"):
            self.assertIn("[Error] " + label, text)

    def test_legacy_ready_record_and_boot_files(self):
        info = self.install()
        self.write(self.home / "rebuild")
        path = self.home / "boot.png"
        self.write(path)
        info.pop("phase")
        info["boot"] = {path.name: digest(path)}
        self.write(self.journal.manifest, json.dumps(info))
        self.assertIn("[Warning] Boot image — Run ./luna install to remove the old XP boot screen.", self.report())
        path.unlink()
        self.assertIn("[Error] Boot image", self.report(1))


class DependencyTests(unittest.TestCase):
    def test_missing_tools_in_empty_path(self):
        with patch.dict(os.environ, {"PATH": ""}, clear=True):
            with self.assertRaises(RuntimeError) as error:
                diagnostics.preflight(None)
        message = str(error.exception)
        for value in ("sudo pacman -Syu", "pkgconf", "gcc", "quickshell", "hyprland"):
            self.assertIn(value, message)
        self.assertNotIn("ffmpegthumbnailer", message)

    def test_missing_and_outdated_modules_and_optional_tools(self):
        versions = {"libtsm": "4.0", "Qt6Core": "6.7", "Qt6PdfWidgets": None}

        def reply(*args):
            if args[0] == "cmake":
                return "cmake version 3.21"
            if args[1].startswith("--variable"):
                return None
            return versions.get(args[-1], "9.0")

        def available(name):
            return name in diagnostics.COMMANDS or name == "ninja"

        with (patch.object(diagnostics.shutil, "which", side_effect=available),
              patch.object(diagnostics, "_query", side_effect=reply),
              patch.dict(os.environ, {"XDG_RUNTIME_DIR": "", "HYPRLAND_INSTANCE_SIGNATURE": ""}),
              patch.object(Path, "is_file", return_value=True)):
            with self.assertRaises(RuntimeError) as error:
                diagnostics.preflight(None)
            self.assertIn("sudo pacman -Syu libtsm qt6-base qt6-webengine", str(error.exception))
            versions.update(libtsm="4.1", Qt6Core="6.10", Qt6PdfWidgets="6.140.1")
            with tempfile.TemporaryDirectory() as home:
                diagnostics.preflight(Desktop(Path(home), Path(home)))

    def test_timeout_is_silent(self):
        with patch.object(subprocess, "run", side_effect=subprocess.TimeoutExpired("secret", 2)):
            self.assertIsNone(diagnostics._query("qs", "--version"))
