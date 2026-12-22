"""Exercise real install records with disposable destinations and no desktop IPC."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import tomllib
import unittest
from unittest.mock import patch

from luna_installer import copy_file, digest
from luna_installer import boot
from luna_installer.components import Components
from luna_installer.desktop import Desktop, verify_taskbar
from luna_installer.journal import Journal
from luna_installer.legacy import adopt
from luna_installer.lifecycle import recover, revert, rollback


ROOT = Path(__file__).resolve().parents[1]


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

    def test_uninstall_respects_deletion_before_first_managed_write(self):
        info = self.install("original")
        self.assertNotIn(self.installed.relative(self.file), info["changes"])
        self.file.unlink()
        updated = self.build(self.upgrade, "v2", info)
        self.installed.commit_upgrade(info, self.upgrade, updated)
        self.installed.restore(self.installed.load())
        self.assertFalse(self.file.exists())

    def test_input_package_ownership_on_upgrade_and_rollback(self):
        info = self.install()
        info["packages"] = {"syncthing": ["1.0", 1, "old"]}
        updated = self.build(self.upgrade, "v2", info)
        database = self.home / "db"
        descriptor = database / "local/fcitx5-rime-1.0/desc"
        descriptor.parent.mkdir(parents=True)
        descriptor.write_text("new")
        before = {"rime-luna-pinyin": "1.0", "python-yaml": "1.0", "syncthing": "1.0"}
        after = {**before, "fcitx5-rime": "1.0"}
        with (patch("luna_installer.components.installed_packages", side_effect=[before, after]),
              patch("luna_installer.components.run", side_effect=[str(database), "fcitx5-rime\n", ""]) as command):
            Components(self.upgrade).ensure_packages(updated, "fcitx5-rime", "rime-luna-pinyin", "python-yaml")
            command.assert_called_with("sudo", "pacman", "-S", "--needed", "--noconfirm", "fcitx5-rime")
        self.installed.commit_upgrade(info, self.upgrade, updated)
        self.assertEqual(set(self.installed.load()["packages"]), {"syncthing", "fcitx5-rime"})
        with (patch("luna_installer.components.installed_packages", return_value=after),
              patch("luna_installer.components.subprocess.run",
                    return_value=subprocess.CompletedProcess(["pacman", "-Qtq"], 0, stdout="fcitx5-rime\n")),
              patch("luna_installer.components.run", side_effect=[str(database), "", "", ""]) as command,
              patch.object(self.desktop, "deactivate")):
            rollback(self.desktop, self.installed, self.installed.load())
            command.assert_called_with("sudo", "pacman", "-R", "--noconfirm", "--", "fcitx5-rime")
        self.assertEqual(set(self.installed.load()["packages"]), {"syncthing"})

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
        recover(self.desktop, self.installed, self.upgrade)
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
        recovered = recover(self.desktop, self.installed, self.upgrade)
        self.assertEqual(recovered["transaction"], updated["transaction"])
        self.assertEqual(self.file.read_text(), "v2")
        self.assertFalse(self.upgrade.directory.exists())

    def test_recovery_keeps_only_the_committed_rollback(self):
        info = self.install()
        info["version"] = "1.5.0"
        update = self.build(self.upgrade, "v2", info)
        update.update(version="1.6.0", theme="old", background="", lock=False, desktop=True)
        self.installed.commit_upgrade(info, self.upgrade, update)
        old = self.installed.load()
        unrelated = self.installed.directory / ("rollback-" + "e" * 32)
        unrelated.mkdir()
        for committed in (False, True):
            with self.subTest(committed=committed):
                attempt = self.build(self.upgrade, "v3", old)
                attempt.update(version="1.7.0", theme="old", background="", lock=False, desktop=True)
                self.upgrade.save(attempt)
                if committed:
                    interruption = patch.object(Journal, "discard", side_effect=KeyboardInterrupt)
                else:
                    interruption = patch.object(self.installed, "save", side_effect=KeyboardInterrupt)
                with interruption, self.assertRaises(KeyboardInterrupt):
                    self.installed.commit_upgrade(self.installed.load(), self.upgrade, attempt)
                with (patch.object(self.desktop, "current_theme", return_value="old"),
                      patch.object(self.desktop, "lock_enabled", return_value=False),
                      patch("luna_installer.desktop.run")):
                    recovered = recover(self.desktop, self.installed, self.upgrade)
                self.assertEqual(self.file.read_text(), "v3" if committed else "v2")
                expected = attempt["transaction"] if committed else old["rollback"]
                record = self.installed.rollback_record(expected)
                self.assertEqual(recovered["rollback"], expected)
                self.assertEqual(set(self.installed.directory.glob("rollback-*")), {record.directory, unrelated})
                record.verify(record.load())

    def test_upgrade_backs_up_relative_links_without_dereferencing(self):
        info = self.install()
        (self.plugin / "manifest.json").write_text(json.dumps({"id": self.plugin.name}))
        self.plugin = self.desktop.state / "luna-files"
        self.plugin.mkdir()
        self.file = self.plugin / "luna-files"
        other = self.plugin / "original-binary"
        other.write_text("v1")
        self.file.symlink_to(other.name)
        self.desktop.preflight(self.desktop.paths(), info)
        attempt = self.build(self.upgrade, "v2", info)
        self.installed.commit_upgrade(info, self.upgrade, attempt)
        record = self.installed.rollback_record(info["rollback"])
        record.restore(record.load())
        self.assertEqual(self.file.readlink(), Path(other.name))
        self.assertEqual(self.file.read_text(), "v1")

    def test_desktop_only_never_recovers_boot_files(self):
        info = self.install()
        info.update(phase="applying", boot_pending={"boot.png": "expected"})
        self.installed.save(info)
        with self.assertRaisesRegex(RuntimeError, "boot"):
            recover(self.desktop, self.installed, self.upgrade, desktop_only=True)
        self.assertTrue(self.installed.manifest.exists())

    def test_legacy_phase_and_ready_round_trip(self):
        info = self.install()
        info.pop("phase")
        for ready, phase in ((True, "installed"), (False, "applying")):
            with self.subTest(ready=ready):
                self.installed.manifest.write_text(json.dumps(dict(info, ready=ready)))
                record = self.installed.load()
                self.assertEqual(record["phase"], phase)
                record["ready"] = not ready
                self.installed.save(record)
                self.assertEqual(json.loads(self.installed.manifest.read_text()), dict(info, ready=ready, phase=phase))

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
                revert(self.desktop, self.installed, info)
            helper.unlink()
            self.shell.unlink()
            self.shell.symlink_to(self.file)
            with self.assertRaisesRegex(RuntimeError, "moved"):
                revert(self.desktop, self.installed, info)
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

    def test_malformed_journals_stop_recovery_before_writes(self):
        info = self.install()
        for damaged in ([1], {"phase": "applying"}, {"phase": "preparing", "transaction": 7},
                        {"phase": "applying", "transaction": "a" * 32, "changes": []},
                        {"phase": "unknown", "transaction": "b" * 32},
                        {"phase": "installed", "transaction": "c" * 32},
                        {"phase": "rolling_back", "transaction": info["transaction"]}):
            with self.subTest(damaged=damaged):
                self.upgrade.directory.mkdir(exist_ok=True)
                self.upgrade.manifest.write_text(json.dumps(damaged))
                with self.assertRaisesRegex(RuntimeError, "Invalid changes.json"):
                    recover(self.desktop, self.installed, self.upgrade)
                self.assertEqual(json.loads(self.upgrade.manifest.read_text()), damaged)
                self.assertEqual(self.installed.load(), info)
                self.assertEqual(self.file.read_text(), "v1")

    def test_uninstall_checks_originals_before_disabling_anything(self):
        info = self.install()
        info.update(theme="old", background="", lock=False, desktop=True)
        self.installed.save(info)
        backup = self.installed.backup / self.installed.relative(self.file)
        backup.unlink()
        with (patch("luna_installer.lifecycle.Components.uninstall") as remove,
              patch.object(self.desktop, "deactivate") as deactivate,
              self.assertRaisesRegex(RuntimeError, "Damaged backup")):
            revert(self.desktop, self.installed, info)
        remove.assert_not_called()
        deactivate.assert_not_called()
        self.assertEqual(self.installed.load()["phase"], "installed")
        self.assertEqual(self.file.read_text(), "v1")
        backup.write_text("original")
        with (patch.object(self.desktop, "current_theme", return_value="old"),
              patch.object(self.desktop, "lock_enabled", return_value=False),
              patch("luna_installer.desktop.run")):
            revert(self.desktop, self.installed, self.installed.load())
        self.assertEqual(self.file.read_text(), "original")

    def rollback_fixture(self):
        info = self.install()
        update = self.build(self.upgrade, "v2", info)
        update.update(version="1.6.0", theme="old", background="", lock=False, desktop=True)
        self.installed.commit_upgrade(info, self.upgrade, update)
        record = self.installed.rollback_record(info["rollback"])
        return info, record

    def test_shell_backup_loss_is_distinct_from_a_clean_home(self):
        info = self.install()
        self.installed.shell.unlink()
        for replacement in (None, '{"bar": {}}'):
            with self.subTest(replacement=replacement):
                if replacement:
                    self.installed.shell.write_text(replacement)
                with (patch.object(self.desktop, "deactivate", side_effect=AssertionError) as deactivate,
                      self.assertRaisesRegex(RuntimeError, "Damaged backup")):
                    revert(self.desktop, self.installed, self.installed.load())
                deactivate.assert_not_called()
                self.assertEqual(self.installed.load(), info)
        self.installed.discard()
        self.shell.unlink()
        self.installed.verify_backups(self.install())

    def test_rollback_checks_the_backup_before_switching_versions(self):
        info, record = self.rollback_fixture()
        (record.backup / record.relative(self.file)).unlink()
        with (patch.object(self.desktop, "deactivate") as deactivate,
              self.assertRaisesRegex(RuntimeError, "Damaged backup")):
            rollback(self.desktop, self.installed, self.installed.load())
        deactivate.assert_not_called()
        self.assertEqual(self.installed.load(), info)
        self.assertEqual(self.file.read_text(), "v2")

    def test_repeated_rollback_command_resumes_once(self):
        _, record = self.rollback_fixture()
        with (patch.object(self.desktop, "deactivate", side_effect=KeyboardInterrupt),
              self.assertRaises(KeyboardInterrupt)):
            recover(self.desktop, self.installed, self.upgrade, rollback_requested=True)
        self.assertEqual(self.installed.load()["phase"], "rolling_back")
        with (patch.object(self.desktop, "current_theme", return_value="old"),
              patch.object(self.desktop, "lock_enabled", return_value=False),
              patch("luna_installer.desktop.run")):
            previous = recover(self.desktop, self.installed, self.upgrade, rollback_requested=True)
        self.assertEqual(self.file.read_text(), "v1")
        self.assertEqual(previous, self.installed.load())
        self.assertFalse(record.directory.exists())

    def test_old_rollback_plan_missing_a_rebuild_stops_before_side_effects(self):
        info, record = self.rollback_fixture()
        extra = self.plugin / "rebuild.qml"
        extra.write_text("v2")
        info["changes"][self.installed.relative(extra)] = digest(extra)
        self.installed.save(info)
        with (patch.object(self.desktop, "deactivate") as deactivate,
              self.assertRaises(RuntimeError)):
            rollback(self.desktop, self.installed, self.installed.load())
        deactivate.assert_not_called()
        self.assertEqual(self.installed.load(), info)
        self.assertTrue(record.manifest.is_file())
        self.assertEqual(self.file.read_text(), "v2")
        self.assertEqual(extra.read_text(), "v2")

    def test_rollback_keeps_boot_image_when_previous_copy_is_missing(self):
        path = self.home / "boot.png"
        path.write_text("v1")
        info = self.install()
        info.update(version="1.5.0", boot={path.name: digest(path)})
        update = self.build(self.upgrade, "v2", info)
        copy_file(path, self.upgrade.directory / "boot" / path.name)
        path.write_text("v2")
        update.update(version="1.6.0", boot={path.name: digest(path)}, boot_upgrade=[path.name])
        self.installed.commit_upgrade(info, self.upgrade, update)
        record = self.installed.rollback_record(info["rollback"])
        (record.directory / "boot" / path.name).unlink()
        with (patch("luna_installer.boot.boot_files", [path]),
              patch("luna_installer.boot.run") as command,
              patch.object(self.desktop, "deactivate"),
              self.assertRaises(RuntimeError)):
            rollback(self.desktop, self.installed, self.installed.load())
        command.assert_not_called()
        self.assertEqual(self.installed.load(), info)

    def test_recovery_checks_boot_backup_before_reverting_an_interrupted_upgrade(self):
        image = self.home / "boot.png"
        image.write_text("old")
        info = self.install()
        info["boot"] = {image.name: digest(image)}
        self.installed.save(info)
        attempt = self.build(self.upgrade, "v2", info)
        image.write_text("new")
        attempt.update(boot=info["boot"], boot_upgrade=[image.name], boot_pending={image.name: digest(image)})
        self.upgrade.save(attempt)
        saved = self.upgrade.directory / "boot" / image.name
        saved.parent.mkdir()
        for value in (None, "unrelated"):
            with self.subTest(value=value):
                if value:
                    saved.write_text(value)
                with (patch("luna_installer.boot.boot_files", [image]),
                      patch("luna_installer.boot.run", side_effect=AssertionError) as command,
                      patch.object(self.desktop, "deactivate") as deactivate,
                      self.assertRaisesRegex(RuntimeError, "Damaged backup")):
                    recover(self.desktop, self.installed, self.upgrade)
                command.assert_not_called()
                deactivate.assert_not_called()
                self.assertEqual(self.upgrade.load(), attempt)
        saved.write_text("old")
        with (patch("luna_installer.boot.boot_files", [image]),
              patch("luna_installer.boot.run") as command,
              patch.object(self.desktop, "deactivate")):
            self.assertEqual(recover(self.desktop, self.installed, self.upgrade), info)
        self.assertEqual(command.call_args_list[0].args[-2:], (saved, image))
        self.assertFalse(self.upgrade.directory.exists())

    def test_uninstall_keeps_a_different_theme_and_background(self):
        info = self.install()
        background = self.home / "previous.webp"
        background.write_bytes(b"wallpaper")
        info.update(theme="old", background=str(background), lock=False, desktop=True)
        with (patch.object(self.desktop, "current_theme", return_value="user-theme"),
              patch.object(self.desktop, "lock_enabled", return_value=False),
              patch("luna_installer.desktop.run") as command):
            revert(self.desktop, self.installed, info)
        self.assertFalse(any(call.args[:2] == ("omarchy", "theme") for call in command.call_args_list))
        self.assertFalse(self.installed.directory.exists())

    def test_updating_a_live_qml_dependency_requires_a_fresh_shell(self):
        info = self.install()
        info.update(theme=self.desktop.theme.name, lock=True)
        self.assertTrue(self.desktop.taskbar_updated(info))
        info["changes"] = {self.installed.relative(self.plugin / "art.png"): "image"}
        self.assertFalse(self.desktop.taskbar_updated(info))
        info["changes"] = {self.installed.relative(self.plugin / "tests/tst_input.qml"): "test"}
        self.assertFalse(self.desktop.taskbar_updated(info))
        info["changes"][self.installed.relative(self.plugin / "boot/startup.qml")] = None
        self.assertFalse(self.desktop.taskbar_updated(info))
        info["changes"][self.installed.relative(self.plugin / "capture/liblunacapture.so")] = "library"
        self.assertTrue(self.desktop.taskbar_updated(info))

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
            rollback(self.desktop, self.installed, info)
        self.assertEqual(self.file.read_text(), "mine")
        self.file.write_text("v2")
        with patch.object(self.desktop, "deactivate", side_effect=KeyboardInterrupt):
            with self.assertRaises(KeyboardInterrupt):
                rollback(self.desktop, self.installed, info)
        with (patch.object(self.desktop, "current_theme", return_value="old"),
              patch.object(self.desktop, "lock_enabled", return_value=False),
              patch("luna_installer.desktop.run")):
            restored = recover(self.desktop, self.installed, self.upgrade)
        self.assertEqual(restored["version"], "1.5.0")
        self.assertEqual(self.file.read_text(), "v1")
        self.installed.restore(restored)
        self.assertEqual(self.file.read_text(), "original")

    @patch.object(Desktop, "deactivate", side_effect=AssertionError)
    def test_invalid_previous_manifest_stops_rollback_before_deactivation(self, deactivate):
        info = self.install()
        updated = self.build(self.upgrade, "v2", info)
        updated.update(theme="old", background="", lock=False, desktop=True)
        self.installed.commit_upgrade(info, self.upgrade, updated)
        path = self.installed.rollback_record(info["rollback"]).directory / "previous.json"
        original = path.read_bytes()
        for damaged in (["old"], {"phase": "installed"}, {"changes": {"../outside": "file"}, "original": {}}):
            with self.subTest(damaged=damaged):
                path.write_text(json.dumps(damaged))
                with self.assertRaises(RuntimeError):
                    rollback(self.desktop, self.installed, self.installed.load())
                self.assertEqual(self.installed.load(), info)
                self.assertEqual(self.file.read_text(), "v2")
        backup = path.with_name("user-copy.json")
        backup.write_bytes(original)
        path.unlink()
        path.symlink_to(backup)
        with self.assertRaisesRegex(RuntimeError, "Redirected"):
            rollback(self.desktop, self.installed, self.installed.load())
        deactivate.assert_not_called()

    def test_rollback_after_rebuild_restores_the_last_distinct_version(self):
        info = self.install()
        info.update(version="1.5.0")
        companion = self.plugin / "unchanged.qml"
        companion.write_text("v1")
        extra = self.plugin / "added.qml"
        for value, other in (("v2", "v1"), ("rebuilt", "new"), ("rebuilt again", "new")):
            self.upgrade.prepare()
            stage = self.upgrade.staged(self.plugin)
            stage.mkdir(parents=True)
            (stage / self.file.name).write_text(value)
            (stage / companion.name).write_text(other)
            if other != "v1":
                (stage / extra.name).write_text("added on rebuild")
            attempt = self.upgrade.begin([self.plugin], self.shell, info, version="1.6.0",
                                         theme="old", background="", lock=False, desktop=True)
            for item in stage.iterdir():
                copy_file(item, self.plugin / item.name)
            self.upgrade.verify(attempt)
            self.installed.commit_upgrade(info, self.upgrade, attempt)
            info = self.installed.load()
        self.file.write_text("mine")
        with self.assertRaises(RuntimeError):
            rollback(self.desktop, self.installed, info)
        self.assertEqual(self.file.read_text(), "mine")
        self.file.write_text("rebuilt again")
        with (patch.object(self.desktop, "current_theme", return_value="old"),
              patch.object(self.desktop, "lock_enabled", return_value=False),
              patch("luna_installer.desktop.run")):
            previous = rollback(self.desktop, self.installed, info)
        self.assertEqual(previous["version"], "1.5.0")
        self.assertEqual(self.file.read_text(), "v1")
        self.assertEqual(companion.read_text(), "v1")
        self.assertFalse(extra.exists())
        self.installed.restore(previous)
        self.assertEqual(self.file.read_text(), "original")

    def test_reinstall_extends_boot_rollback_without_replacing_originals(self):
        info = self.install()
        images = [self.home / "boot.png", self.home / "blocks.png"]
        for path in images:
            path.write_text("v1")
        info.update(version="1.5.0", boot={path.name: digest(path) for path in images})
        for value, targets in (("v2", images[:1]), ("rebuilt", images)):
            attempt = self.build(self.upgrade, "v2", info)
            for path in targets:
                copy_file(path, self.upgrade.directory / "boot" / path.name)
                path.write_text(value)
            attempt.update(version="1.6.0", theme="old", background="", lock=False, desktop=True,
                           boot={path.name: digest(path) for path in images},
                           boot_upgrade=[path.name for path in targets])
            self.installed.commit_upgrade(info, self.upgrade, attempt)
            info = self.installed.load()

        def restore_image(*args):
            if args[1] == "/usr/bin/install":
                self.assertIn(args[-1], images)
                copy_file(args[-2], args[-1])

        with (patch("luna_installer.boot.boot_files", images),
              patch("luna_installer.boot.run", side_effect=restore_image),
              patch.object(self.desktop, "current_theme", return_value="old"),
              patch.object(self.desktop, "lock_enabled", return_value=False),
              patch("luna_installer.desktop.run")):
            rollback(self.desktop, self.installed, info)
        self.assertEqual([path.read_text() for path in images], ["v1", "v1"])

    def test_login_skips_cover_only_for_xp_and_delegates_to_omarchy(self):
        launcher = self.plugin / "session/omarchy-launch-shell"
        copy_file(ROOT / "alextjy.luna/session/omarchy-launch-shell", launcher)
        stock = self.home / "omarchy/bin/omarchy-launch-shell"
        stock.parent.mkdir(parents=True)
        stock.write_text('#!/bin/bash\necho "$PATH"\nexit 17\n')
        stock.chmod(0o755)
        theme = self.desktop.state / "current/theme.name"
        theme.parent.mkdir()
        marker = self.desktop.state / "background-intro.session-id"
        env = {"HOME": str(self.home), "PATH": f"{launcher.parent}:/usr/bin",
               "OMARCHY_PATH": str(stock.parent.parent), "HYPRLAND_INSTANCE_SIGNATURE": "first"}

        def launch():
            result = subprocess.run(["omarchy-launch-shell"], env=env, text=True,
                                    capture_output=True, timeout=5)
            self.assertEqual(result.returncode, 17, result.stderr)
            self.assertEqual(result.stdout.strip(), "/usr/bin")

        theme.write_text("other")
        launch()
        self.assertFalse(marker.exists())
        theme.write_text("omarchy-xp\n")
        launch()
        self.assertEqual(marker.read_text(), "first\n")
        inode = marker.stat().st_ino
        launch()
        self.assertEqual(marker.stat().st_ino, inode)
        env["OMARCHY_SESSION_ID"] = "second"
        launch()
        self.assertEqual(marker.read_text(), "second\n")
        theme.write_text("other")
        env["OMARCHY_SESSION_ID"] = "third"
        launch()
        self.assertEqual(marker.read_text(), "second\n")

    def legacy_boot(self):
        files = [self.home / "assets/boot.png", self.home / "hook", self.home / "drop-in"]
        files[0].parent.mkdir()
        rebuild = self.home / "rebuild"
        rebuild.touch()
        self.enterContext(patch.object(boot, "boot_files", files))
        self.enterContext(patch.object(boot, "boot_assets", files[0].parent))
        self.enterContext(patch.object(boot, "boot_rebuild", rebuild))

        def apply(sudo, command, *args):
            self.assertEqual(sudo, "sudo")
            if command == "/usr/bin/rm":
                self.assertIn(args[-1], files)
                args[-1].unlink()
            elif command == "/usr/bin/rmdir":
                self.assertEqual(args[-1], files[0].parent)
                subprocess.run([command, *args], check=True)
            elif command == "/usr/bin/install":
                self.assertIn(args[-1], files)
                copy_file(args[-2], args[-1])
            else:
                self.assertIn(command, ("-v", rebuild))

        calls = self.enterContext(patch.object(boot, "run", side_effect=apply))
        for path in files:
            path.write_text(path.name)
        info = self.install()
        info.update(version="1.5.0", boot={p.name: digest(p) for p in files}, boot_dir_created=True)
        self.installed.save(info)
        attempt = self.build(self.upgrade, "v2", info)
        attempt.update(version="1.6.0", theme="old", background="", lock=False, desktop=True)
        self.enterContext(patch.object(self.desktop, "current_theme", return_value="old"))
        self.enterContext(patch.object(self.desktop, "lock_enabled", return_value=False))
        self.enterContext(patch("luna_installer.desktop.run"))
        return files, info, attempt, calls

    def test_no_boot_work_for_clean_and_desktop_only_installations(self):
        # A deferred cleanup can leave the old initramfs in use. Its XP
        # overlay activates only on an exact match of these four colors.
        colors = tomllib.loads((ROOT / "colors.toml").read_text())
        palette = tuple(colors["splash_" + key].lower() for key in ("background", "foreground", "accent", "error"))
        self.assertNotEqual(palette, ("#003399", "#ffffff", "#a9d2ff", "#ffbc98"))
        with patch.object(boot, "run") as command:
            for info in ({}, self.install()):
                boot.check_cleanup(info)
                boot.retire_boot(self.upgrade, {}, info)
                boot.uninstall_boot(self.installed, info)
            command.assert_not_called()

    def test_retire_boot_then_reinstall_and_rollback(self):
        files, info, attempt, calls = self.legacy_boot()
        original = dict(info["boot"])
        boot.check_cleanup(info)
        boot.retire_boot(self.upgrade, attempt, info)
        self.assertFalse(any(path.exists() for path in files))
        self.assertFalse(files[0].parent.exists())
        self.assertEqual([call.args[-1] for call in calls.call_args_list],
                         ["-v", *reversed(files), files[0].parent, boot.boot_rebuild])
        self.installed.commit_upgrade(info, self.upgrade, attempt)
        info = self.installed.load()
        self.assertNotIn("boot", info)
        self.assertNotIn("boot_dir_created", info)
        rebuilt = self.build(self.upgrade, "v2.1", info)
        rebuilt["version"] = info["version"]
        self.installed.commit_upgrade(info, self.upgrade, rebuilt)
        calls.reset_mock()
        previous = rollback(self.desktop, self.installed, self.installed.load())
        self.assertEqual(previous["boot"], original)
        self.assertEqual({path.name: digest(path) for path in files}, original)
        self.assertEqual([call.args[-1] for call in calls.call_args_list], [*files, boot.boot_rebuild])

    def test_retirement_preserves_user_edits_links_and_missing_files(self):
        (asset, hook, drop_in), info, attempt, calls = self.legacy_boot()
        asset.write_text("mine")
        hook.unlink()
        hook.symlink_to(asset)
        drop_in.unlink()
        boot.retire_boot(self.upgrade, attempt, info)
        self.installed.commit_upgrade(info, self.upgrade, attempt)
        rollback(self.desktop, self.installed, self.installed.load())
        self.assertTrue(hook.is_symlink())
        self.assertEqual(asset.read_text(), "mine")
        self.assertFalse(drop_in.exists())
        self.assertNotIn("/usr/bin/install", [c.args[1] for c in calls.call_args_list])

    def test_interruption_after_disabling_hook_restores_only_removed_files(self):
        files, info, attempt, calls = self.legacy_boot()
        apply = calls.side_effect

        def interrupt(sudo, command, *args):
            apply(sudo, command, *args)
            raise KeyboardInterrupt

        calls.side_effect = interrupt
        with self.assertRaises(KeyboardInterrupt):
            boot.retire_boot(self.upgrade, attempt, info)
        self.assertFalse(files[-1].exists())
        calls.reset_mock()
        calls.side_effect = apply
        recover(self.desktop, self.installed, self.upgrade)
        self.assertEqual([c.args[-1] for c in calls.call_args_list], [files[-1], boot.boot_rebuild])
        self.assertEqual({p.name: digest(p) for p in files}, info["boot"])

    def test_desktop_only_upgrade_keeps_legacy_ownership_until_uninstall(self):
        (asset, hook, drop_in), info, attempt, calls = self.legacy_boot()
        info.update(theme="old", background="", lock=False, desktop=True)
        self.installed.commit_upgrade(info, self.upgrade, attempt)
        current = self.installed.load()
        self.assertEqual(current["boot"], {p.name: digest(p) for p in (asset, hook, drop_in)})
        calls.assert_not_called()
        asset.write_text("mine")
        revert(self.desktop, self.installed, current)
        self.assertEqual(asset.read_text(), "mine")
        self.assertFalse(hook.exists())
        self.assertFalse(drop_in.exists())
        calls.assert_called_with("sudo", boot.boot_rebuild)
        self.assertFalse(self.installed.directory.exists())

    def test_failed_rebuild_restores_boot_and_desktop_and_checks_backups(self):
        files, info, attempt, calls = self.legacy_boot()
        apply = calls.side_effect

        def fail_rebuild(sudo, command, *args):
            if command == boot.boot_rebuild:
                raise RuntimeError("rebuild")
            apply(sudo, command, *args)

        calls.side_effect = fail_rebuild
        with self.assertRaisesRegex(RuntimeError, "rebuild"):
            boot.retire_boot(self.upgrade, attempt, info)
        calls.side_effect = apply
        with self.assertRaisesRegex(RuntimeError, "boot"):
            recover(self.desktop, self.installed, self.upgrade, desktop_only=True)
        saved = self.upgrade.directory / "boot/hook"
        saved.write_text("damaged")
        with self.assertRaisesRegex(RuntimeError, "Damaged backup"):
            recover(self.desktop, self.installed, self.upgrade)
        self.assertFalse(any(path.exists() for path in files))
        saved.write_text("hook")
        files[-1].write_text("mine")
        self.assertEqual(recover(self.desktop, self.installed, self.upgrade), info)
        self.assertEqual(self.file.read_text(), "v1")
        self.assertEqual([p.read_text() for p in files], ["boot.png", "hook", "mine"])

    def test_retire_old_cover_from_plugin_and_theme_and_restore_on_rollback(self):
        info = self.install()
        roots = [self.plugin / "boot", self.desktop.theme / "alextjy.luna/boot"]
        for root in roots:
            (root / "bin").mkdir(parents=True)
            (root / "bin/omarchy-launch-shell").write_text("wrapper")
            (root / "startup.qml").write_text("cover")
            info["changes"].update(self.installed.snapshot([root]))
        (roots[1] / "startup.qml").write_text("mine")
        (roots[1] / "custom").touch()
        info["version"] = "1.5.0"
        self.installed.save(info)
        self.upgrade.prepare()
        with (patch.object(self.desktop, "current_theme", return_value="old"),
              patch.object(self.desktop, "lock_enabled", return_value=False),
              patch("luna_installer.desktop.run", side_effect=RuntimeError("activation failed"))):
            attempt = self.desktop.remember_desktop(self.upgrade, [self.plugin, self.desktop.theme], info)
            with self.assertRaisesRegex(RuntimeError, "activation failed"):
                self.desktop.activate(self.upgrade, attempt)
            self.assertFalse(roots[0].exists())
            self.assertFalse((roots[1] / "bin").exists())
            self.assertEqual((roots[1] / "startup.qml").read_text(), "mine")
            with patch("luna_installer.desktop.run"):
                recover(self.desktop, self.installed, self.upgrade)
        self.assertEqual((roots[0] / "startup.qml").read_text(), "cover")
        for root in roots:
            self.assertEqual((root / "bin/omarchy-launch-shell").read_text(), "wrapper")
        self.assertTrue((roots[1] / "custom").exists())
        self.assertEqual((roots[1] / "startup.qml").read_text(), "mine")

    def test_unrelated_launcher_is_never_overwritten(self):
        self.desktop.launcher.parent.mkdir(parents=True)
        self.desktop.launcher.write_text("mine")
        with self.assertRaisesRegex(RuntimeError, "Unrelated command"):
            self.desktop.preflight(self.desktop.paths(), {})
        self.assertEqual(self.desktop.launcher.read_text(), "mine")
