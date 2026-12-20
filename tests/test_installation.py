"""Exercise real install records with disposable destinations and no desktop IPC."""
import json
import os
from pathlib import Path
import runpy
import shutil
import tempfile
import unittest
from unittest.mock import patch

from luna_installer import copy_file, digest
from luna_installer.desktop import Desktop, verify_taskbar
from luna_installer.journal import Journal
from luna_installer.legacy import adopt


ROOT = Path(__file__).resolve().parents[1]
cli = runpy.run_path(str(ROOT / "luna"))


class InstallationTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.home = Path(scratch.name)
        self.desktop = Desktop(ROOT, self.home)
        self.installed = Journal(self.home)
        self.upgrade = Journal(self.home, upgrade=True)
        self.installed.state.mkdir(parents=True)
        self.plugin = self.desktop.plugin
        self.plugin.mkdir(parents=True)
        self.file = self.plugin / "widget.qml"
        self.file.write_text("original")
        self.shell = self.desktop.shell
        self.shell.write_text('{"version":1}\n')

    def build(self, journal, value, previous=None):
        journal.prepare()
        target = journal.staged(self.file)
        target.parent.mkdir(parents=True)
        target.write_text(value)
        info = journal.begin([self.plugin], self.shell, previous or {})
        copy_file(target, self.file)
        journal.verify(info)
        return info

    def install(self, value="v1"):
        info = self.build(self.installed, value)
        info["phase"] = "installed"
        self.installed.save(info)
        shutil.rmtree(self.installed.stage)
        return info

    def test_upgrade_keeps_the_first_backup_even_for_initially_identical_files(self):
        for version in ("original", "v1"):
            with self.subTest(version=version):
                info = self.install(version)
                updated = self.build(self.upgrade, "v2", info)
                self.installed.commit_upgrade(info, self.upgrade, updated)
                self.installed.restore(self.installed.load())
                self.assertEqual(self.file.read_text(), "original")
                self.installed.discard()

    def test_interrupted_upgrade_claims_only_planned_writes(self):
        self.install()
        self.build(self.upgrade, "v2")
        user_file = self.plugin / "later.txt"
        user_file.write_text("mine")
        self.upgrade.restore(self.upgrade.load())
        self.assertEqual(self.file.read_text(), "v1")
        self.assertEqual(user_file.read_text(), "mine")
        self.assertEqual(self.installed.load()["phase"], "installed")

    def test_post_install_edit_survives_upgrade_and_uninstall(self):
        info = self.install()
        self.file.write_text("mine")
        with self.assertRaisesRegex(RuntimeError, "Local edits"):
            self.build(self.upgrade, "v2", info)
        cli["recover"](self.desktop, self.installed, self.upgrade)
        self.installed.restore(info)
        self.assertEqual(self.file.read_text(), "mine")
        backups = list(self.installed.state.glob("luna-originals-*/.config/omarchy/plugins/*/widget.qml"))
        self.assertEqual([path.read_text() for path in backups], ["original"])

    def test_interruption_after_commit_never_reverts_the_successful_upgrade(self):
        info = self.install()
        updated = self.build(self.upgrade, "v2", info)
        with patch.object(self.upgrade, "discard", side_effect=KeyboardInterrupt):
            with self.assertRaises(KeyboardInterrupt):
                self.installed.commit_upgrade(info, self.upgrade, updated)
        recovered = cli["recover"](self.desktop, self.installed, self.upgrade)
        self.assertEqual(recovered["transaction"], updated["transaction"])
        self.assertEqual(self.file.read_text(), "v2")
        self.assertFalse(self.upgrade.directory.exists())

    def test_desktop_only_never_recovers_boot_files(self):
        info = self.install()
        info.update(phase="applying", boot_pending={"boot.png": "expected"})
        self.installed.save(info)
        with self.assertRaisesRegex(RuntimeError, "boot"):
            cli["recover"](self.desktop, self.installed, self.upgrade, desktop_only=True)
        self.assertTrue(self.installed.manifest.exists())

    def test_replaced_parent_keeps_the_original_and_never_writes_through_link(self):
        info = self.install()
        other = self.plugin.with_name("elsewhere")
        self.plugin.rename(other)
        self.plugin.symlink_to(other, target_is_directory=True)
        self.installed.restore(info)
        self.assertEqual((other / self.file.name).read_text(), "v1")
        self.assertTrue(self.plugin.is_symlink())

    def test_redirected_script_or_shell_stops_removal_before_side_effects(self):
        info = self.install()
        helper = self.plugin / "layout.py"
        helper.symlink_to(self.file)
        with patch("luna_installer.desktop.run") as command:
            with self.assertRaisesRegex(RuntimeError, "Redirected"):
                cli["revert"](self.desktop, self.installed, info)
            helper.unlink()
            self.shell.unlink()
            self.shell.symlink_to(self.file)
            with self.assertRaisesRegex(RuntimeError, "moved"):
                cli["revert"](self.desktop, self.installed, info)
            command.assert_not_called()
        self.assertEqual(self.installed.load()["phase"], "installed")
        self.assertEqual(self.file.read_text(), "v1")

    def test_redirected_backup_and_invalid_record_are_rejected(self):
        info = self.install()
        backup = self.installed.backup
        other = self.home / "elsewhere"
        backup.rename(other)
        backup.symlink_to(other, target_is_directory=True)
        with self.assertRaisesRegex(RuntimeError, "Redirected"):
            self.installed.load()
        backup.unlink()
        other.rename(backup)
        info["parents"].append("../outside")
        self.installed.save(info)
        with self.assertRaisesRegex(RuntimeError, "Invalid installation record"):
            self.installed.load()

    def test_uninstall_keeps_a_different_theme_and_background(self):
        info = self.install()
        background = self.home / "previous.webp"
        background.write_bytes(b"wallpaper")
        info.update(theme="old", background=str(background), lock=False, desktop=True)
        with (patch.object(self.desktop, "current_theme", return_value="user-theme"),
              patch.object(self.desktop, "lock_enabled", return_value=False),
              patch("luna_installer.desktop.run") as command):
            cli["revert"](self.desktop, self.installed, info)
        self.assertFalse(any(call.args[:2] == ("omarchy", "theme") for call in command.call_args_list))
        self.assertFalse(self.installed.directory.exists())

    def test_updating_a_live_qml_dependency_requires_a_fresh_shell(self):
        info = self.install()
        info.update(theme=self.desktop.theme.name, lock=True)
        self.assertTrue(self.desktop.taskbar_updated(info))
        info["changes"] = {self.installed.relative(self.plugin / "art.png"): "image"}
        self.assertFalse(self.desktop.taskbar_updated(info))

    def test_taskbar_requires_a_reply_only_when_the_widget_is_active(self):
        widget = {"id": self.plugin.name, "taskbar": True}
        bar = {"position": "bottom", "layout": {"left": [widget]}}
        with (patch("luna_installer.desktop.subprocess.run") as ping,
              patch("luna_installer.desktop.time.sleep"),
              patch("luna_installer.desktop.time.monotonic", side_effect=[0, 1, 11])):
            verify_taskbar({}, self.plugin.name)
            verify_taskbar(dict(bar, position="left"), self.plugin.name)
            ping.assert_not_called()
            ping.return_value.returncode = 1
            with self.assertRaisesRegex(RuntimeError, "taskbar"):
                verify_taskbar(bar, self.plugin.name)
            ping.assert_called_once()

    def test_legacy_records_and_unknown_manual_trees(self):
        self.installed.directory.mkdir()
        self.installed.shell.write_text(json.dumps({self.plugin.name: {"layoutVersion": 2}}))
        self.installed.manifest.write_text(json.dumps({
            "ready": True, "theme": self.desktop.theme.name, "original": {}, "changes": {},
        }))
        info = self.installed.load()
        self.assertEqual(info["phase"], "installed")
        self.desktop.theme.with_name("old").mkdir(parents=True)
        with (patch.dict(os.environ, OMARCHY_PATH=str(self.home / "stock")),
              self.assertRaisesRegex(RuntimeError, "Unrecognized")):
            adopt(self.installed, info, "old", self.desktop)
        self.assertEqual(info["theme"], self.desktop.theme.name)

    def test_restoring_wallpaper_after_interrupted_removal(self):
        info = self.install()
        background = self.home / "previous.webp"
        background.write_bytes(b"wallpaper")
        info.update(theme="old", background=str(background), lock=False, desktop=False,
                    phase="removing", restore_theme=True)
        with (patch.object(self.desktop, "current_theme", return_value="old"),
              patch.object(self.desktop, "lock_enabled", return_value=False),
              patch("luna_installer.desktop.run") as command):
            self.desktop.deactivate(self.installed, info)
        command.assert_any_call("omarchy", "theme", "bg", "set", background)
        self.assertEqual(self.file.read_text(), "original")

    def test_no_user_settings_lost_when_rolling_back_on_xp(self):
        saved = {"bar": {"layout": {"left": [{"id": "my.widget"}]}},
                 self.plugin.name: {"layoutVersion": 4, "applied": {"layout": {"left": []}}}}
        self.shell.write_text(json.dumps(saved))
        info = self.install()
        info.update(theme=self.desktop.theme.name, background="", lock=True, desktop=True, upgrade=True)
        (self.plugin / "layout.py").touch()
        with (patch.object(self.desktop, "current_theme", return_value=self.desktop.theme.name),
              patch.object(self.desktop, "lock_enabled", return_value=True),
              patch("luna_installer.desktop.run") as command):
            self.desktop.deactivate(self.installed, info)
        self.assertEqual(json.loads(self.shell.read_text()), saved)
        self.assertFalse(any("disable" in call.args for call in command.call_args_list))

    def test_reminder_restore_keeps_original_bytes(self):
        self.desktop.reminder.parent.mkdir()
        self.desktop.reminder.write_bytes(b"custom\n")
        self.installed.prepare()
        info = self.installed.begin([], self.shell, {}, watched=[self.desktop.reminder])
        self.desktop.reminder.write_bytes(b"new\n")
        info["changes"][self.installed.relative(self.desktop.reminder)] = digest(self.desktop.reminder)
        self.installed.restore(info)
        self.assertEqual(self.desktop.reminder.read_bytes(), b"custom\n")

    def test_manual_rollback_after_reinstall_and_interruption(self):
        info = self.install()
        info["version"] = "1.5.0"
        for version in ("v2", "v2"):
            updated = self.build(self.upgrade, version, info)
            updated.update(version="1.6.0", theme="old", background="", lock=False, desktop=True)
            self.installed.commit_upgrade(info, self.upgrade, updated)
            info = self.installed.load()
        self.file.write_text("mine")
        with self.assertRaises(RuntimeError):
            cli["rollback"](self.desktop, self.installed, info)
        self.assertEqual(self.file.read_text(), "mine")
        self.file.write_text("v2")
        with patch.object(self.desktop, "deactivate", side_effect=KeyboardInterrupt):
            with self.assertRaises(KeyboardInterrupt):
                cli["rollback"](self.desktop, self.installed, info)
        with (patch.object(self.desktop, "current_theme", return_value="old"),
              patch.object(self.desktop, "lock_enabled", return_value=False),
              patch("luna_installer.desktop.run")):
            restored = cli["recover"](self.desktop, self.installed, self.upgrade)
        self.assertEqual(restored["version"], "1.5.0")
        self.assertEqual(self.file.read_text(), "v1")
        self.installed.restore(restored)
        self.assertEqual(self.file.read_text(), "original")

    def test_unrelated_launcher_is_never_overwritten(self):
        self.desktop.launcher.parent.mkdir(parents=True)
        self.desktop.launcher.write_text("mine")
        with self.assertRaisesRegex(RuntimeError, "Unrelated command"):
            self.desktop.preflight(self.desktop.paths(), {})
        self.assertEqual(self.desktop.launcher.read_text(), "mine")
