"""Exercise the per-program Qt exception and its installation lifecycle."""
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from luna_installer import cua, cua_apps, cua_qt, digest, lifecycle, write_json
from luna_installer.desktop import Desktop
from luna_installer.journal import Journal


class QtKeysTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)
        self.enterContext(patch.dict(os.environ, HOME=str(self.home), XDG_CONFIG_HOME=str(self.home / ".config")))
        self.desktop = Desktop(Path(__file__).resolve().parents[1], self.home)
        self.journal = Journal(self.home)
        self.journal.state.mkdir(parents=True)
        self.journal.prepare()
        self.journal.save({"phase": "installed"})
        self.apps = cua_apps.AppList(self.journal)
        self.path = self.apps.path

    def test_exact_restore_after_reenable_and_user_edits(self):
        self.path.parent.mkdir(parents=True)
        original = "# 例\r\n/opt/existing\r\n/opt/last".encode()
        self.path.write_bytes(original)
        self.path.chmod(0o640)
        self.apps.enable("auto", None)
        self.apps.sync(["/opt/existing", "/usr/bin/editor"], "ready")
        self.assertEqual(self.apps.state["added"], ["/usr/bin/editor"])
        self.assertEqual(self.path.stat().st_mode & 0o777, 0o640)
        self.apps.suspend()
        self.assertEqual(self.path.read_bytes(), original)
        self.apps.enable("xp", None)
        self.apps.sync(["/opt/a", "/opt/b"], "ready")
        text = self.path.read_bytes().replace(b"/opt/a\n", b"/opt/mine\n")
        self.path.write_bytes(b"# user\n" + text + b"\r\n/new")
        self.apps.sync(["/opt/a", "/opt/b"], "ready")
        self.assertEqual(self.apps.state["added"], ["/opt/b"])
        self.apps.suspend(remove=True)
        self.assertEqual(self.path.read_bytes(), b"# user\n/opt/mine\n" + original + b"\r\n/new")
        self.assertFalse(self.apps.record.exists())

    def test_preserves_existing_empty_file_and_whole_block_deletion(self):
        self.path.parent.mkdir(parents=True)
        self.path.touch()
        self.apps.enable("auto", None)
        self.apps.sync(["/opt/editor"], "ready")
        self.apps.suspend()
        self.assertEqual(self.path.read_bytes(), b"")
        self.apps.sync(["/opt/editor"], "ready")
        self.path.unlink()
        self.apps.sync(["/opt/editor"], "ready")
        self.assertFalse(self.path.exists())
        self.apps.suspend(remove=True)
        self.assertTrue(self.path.parent.is_dir())

    def test_line_ending_conversion_and_new_user_directory(self):
        self.apps.enable("auto", None)
        self.apps.sync(["/opt/editor"], "ready")
        self.path.write_bytes(self.path.read_bytes().replace(b"\n", b"\r\n") + b"# new\r\n")
        self.apps.suspend()
        self.assertEqual(self.path.read_bytes(), b"# new\r\n")
        self.path.unlink()
        self.apps.suspend(remove=True)
        self.assertTrue(self.path.parent.is_dir())

    def test_both_sides_of_interrupted_replace_and_directory_cleanup(self):
        self.apps.enable("auto", None)
        self.apps.sync(["/opt/first"], "ready")
        with patch.object(cua_apps, "replace", side_effect=KeyboardInterrupt):
            with self.assertRaises(KeyboardInterrupt):
                self.apps.sync(["/opt/second"], "ready")
        reopened = cua_apps.AppList(self.journal)
        self.assertEqual(reopened.state["pending"], ["/opt/second"])
        self.assertIn("/opt/first", self.path.read_text())
        with patch.object(cua_apps, "write_json", side_effect=[None, KeyboardInterrupt]):
            with self.assertRaises(KeyboardInterrupt):
                reopened.sync(["/opt/second"], "ready")
        self.assertIn("/opt/second", self.path.read_text())
        with patch.object(cua_apps, "replace", side_effect=KeyboardInterrupt):
            with self.assertRaises(KeyboardInterrupt):
                cua_apps.AppList(self.journal).suspend()
        cua_apps.AppList(self.journal).suspend(remove=True)
        self.assertFalse(self.path.parent.exists())

    def test_manual_changes_and_size_limit(self):
        self.path.parent.mkdir(parents=True)
        self.path.write_text("#" * (cua_apps.LIMIT - 10))
        self.apps.enable("auto", None)
        with self.assertRaisesRegex(RuntimeError, "64 KiB"):
            self.apps.sync(["/opt/editor"], "ready")
        self.assertEqual(self.path.stat().st_size, cua_apps.LIMIT - 10)
        before = self.path.read_text()
        self.path.write_text("# user")
        with self.assertRaisesRegex(RuntimeError, "Kept user"):
            cua_apps.replace(self.path, before, None)
        self.apps.sync(["/opt/editor"], "ready")
        changed = self.path.read_bytes().replace(b"# End", b"# Changed")
        self.path.write_bytes(changed)
        with patch("sys.stderr"):
            self.apps.suspend(remove=True)
        self.assertEqual(self.path.read_bytes(), changed)

    def test_symlinks_hardlinks_and_corrupt_record(self):
        outside = self.home / "unrelated"
        outside.write_bytes(b"untouched")
        self.path.parent.mkdir(parents=True)
        self.path.symlink_to(outside)
        with self.assertRaisesRegex(RuntimeError, "Redirected"):
            self.apps.enable("auto", None)
        self.path.unlink()
        self.path.hardlink_to(outside)
        with self.assertRaisesRegex(RuntimeError, "Kept user"):
            self.apps.enable("auto", None)
        self.assertEqual(outside.read_bytes(), b"untouched")
        self.path.unlink()
        self.apps.enable("auto", None)
        write_json(self.apps.record, dict(self.apps.state, file=str(outside)))
        with self.assertRaisesRegex(RuntimeError, "Invalid installation record"):
            cua_apps.AppList(self.journal)

    def test_runtime_requires_mapped_widgets_and_excludes_quick_and_webengine(self):
        path = self.home / "libQt6Widgets.so.6"
        path.touch()
        libraries = {str(path): cua_qt.identity(path)}
        line = f"0-1 r-xp 0000 00:1f {path.stat().st_ino} {path}\n"
        self.assertTrue(cua_qt.matches_runtime([line], libraries, Path("/")))
        self.assertFalse(cua_qt.matches_runtime([line.replace("r-xp", "r--p")], libraries, Path("/")))
        self.assertFalse(cua_qt.matches_runtime([line.replace(str(path.stat().st_ino), "0")], libraries, Path("/")))
        for lib in ("libQt6Quick", "libQt6WebEngineCore", "libQt5Gui"):
            other = f"0-1 r-xp 0000 00:1f 55 /usr/lib/{lib}.so.6\n"
            self.assertFalse(cua_qt.matches_runtime([line, other], libraries, Path("/")))
            self.assertEqual(cua_qt.matches_runtime([line, other], libraries, Path("/"), explorer=True),
                             lib != "libQt5Gui")

    def test_candidates_reject_shared_interpreters_and_ambiguous_windows(self):
        window = {"mapped": True, "pid": os.getpid(), "xwayland": False}
        self.assertEqual(cua_qt.candidates([window], {}, None), set())
        exe = self.home / "editor"
        with (patch.object(Path, "readlink", return_value=exe), patch.object(Path, "samefile", return_value=True),
              patch.object(cua_qt, "matches_runtime", return_value=True)):
            self.assertEqual(cua_qt.candidates([window], {}, None), {str(exe)})
            self.assertFalse(cua_qt.candidates([window], {}, self.home / "other"))
            self.assertFalse(cua_qt.candidates([dict(window, xwayland=True)], {}, None))
            self.assertFalse(cua_qt.candidates([window, window], {}, None))
            with patch.object(cua_qt, "matches_runtime", return_value=False):
                self.assertFalse(cua_qt.candidates([window], {}, None))

    def enable_desktop(self):
        env = {"HYPRLAND_INSTANCE_SIGNATURE": "one"}
        self.desktop.toggle.parent.mkdir(parents=True)
        self.desktop.toggle.touch()
        theme = self.desktop.state / "current/theme.name"
        theme.parent.mkdir(parents=True)
        theme.write_text(self.desktop.theme.name)
        write_json(self.journal.directory / "cua-input.json", "auto:one")
        helper = self.desktop.state / "luna-files/luna-qt-keys"
        helper.parent.mkdir(parents=True)
        helper.write_text("checked")
        self.journal.save({"phase": "installed", "original": {},
                           "changes": {self.journal.relative(helper): digest(helper)}})
        self.binary = self.home / "cua-driver"
        self.binary.write_text("one")
        self.binary.chmod(0o700)
        self.driver = cua.Driver(str(self.binary), frozenset(), "0.82.1")
        for name, value in (("check_desktop", None), ("session_environment", env),
                            ("input_ready", True), ("plugin_status", {}), ("check_running_session", None),
                            ("probe_driver", self.driver), ("query", [])):
            self.enterContext(patch.object(cua, name, return_value=value))
        self.enterContext(patch.object(cua_qt, "runtime", return_value={}))
        self.qualify = self.enterContext(patch.object(cua_qt, "qualify", return_value=True))
        self.match = self.enterContext(patch.object(cua_qt, "candidates", return_value={"/usr/bin/editor"}))
        cua_qt.configure(self.desktop, mode="auto", driver=str(self.binary))
        self.assertEqual(cua_qt.status(self.desktop)["status"], "ready")
        return theme

    def test_theme_switch_reinstall_failure_and_uninstall(self):
        theme = self.enable_desktop()
        theme.write_text("nord")
        cua_qt.configure(self.desktop, event="theme-set")
        self.assertFalse(self.path.exists())
        theme.write_text(self.desktop.theme.name)
        cua_qt.configure(self.desktop, event="theme-set")
        self.assertIn("/usr/bin/editor", self.path.read_text())
        self.assertEqual(self.qualify.call_count, 2)
        self.assertIsNone(self.match.call_args.args[2])
        self.path.write_bytes(self.path.read_bytes() + b"# keep\r\n")
        upgrade = Journal(self.home, upgrade=True)
        upgrade.prepare()
        upgrade.save(dict(upgrade.load(), phase="applying", original={}, changes={}))
        cua_apps.AppList(self.journal).suspend()
        with patch.object(self.desktop, "deactivate"), patch.object(cua, "set_input") as restore:
            lifecycle.recover(self.desktop, self.journal, upgrade)
            restore.assert_called_once_with(self.desktop, None, "theme-set")
            self.assertEqual(self.qualify.call_count, 3)
            self.assertIn("/usr/bin/editor", self.path.read_text())
            lifecycle.revert(self.desktop, self.journal, self.journal.load())
        self.assertEqual(self.path.read_bytes(), b"# keep\r\n")
        self.assertFalse(self.journal.directory.exists())

    def test_upgrade_rechecks_native_driver_and_failed_proof_withdraws_entries(self):
        self.enable_desktop()
        cua_qt.configure(self.desktop, event="qt-windows")
        self.qualify.assert_called_once()
        self.binary.write_text("updated")
        self.assertEqual(cua_qt.status(self.desktop)["status"], "stale")
        self.qualify.return_value = False
        with self.assertRaisesRegex(RuntimeError, "test failed"):
            cua_qt.configure(self.desktop, event="qt-windows")
        self.assertEqual(cua_qt.status(self.desktop)["status"], "failed")
        self.assertFalse(self.path.exists())
        cua_qt.configure(self.desktop, event="qt-windows")
        self.assertEqual(self.qualify.call_count, 2)
        self.qualify.return_value = True
        cua_qt.configure(self.desktop, mode="xp", driver=str(self.binary))
        self.assertEqual(self.match.call_args.args[2], self.desktop.state / "luna-files/luna-files")
        cua_qt.configure(self.desktop, mode="off")
        self.assertEqual(cua_qt.status(self.desktop)["status"], "off")
        self.assertFalse(self.path.parent.exists())

    def test_changed_helper_is_never_executed(self):
        self.enable_desktop()
        (self.desktop.state / "luna-files/luna-qt-keys").write_text("modified")
        with self.assertRaisesRegex(RuntimeError, "keyboard test program"):
            cua_qt.configure(self.desktop, event="post-update")
        self.qualify.assert_called_once()
        self.assertFalse(self.path.exists())

    def test_webengine_exception_requires_the_installed_explorer(self):
        self.enable_desktop()
        explorer = self.desktop.state / "luna-files/luna-files"
        explorer.write_text("original")
        info = self.journal.load()
        info["changes"][self.journal.relative(explorer)] = digest(explorer)
        self.journal.save(info)
        self.match.return_value = {str(explorer)}
        cua_qt.configure(self.desktop, event="qt-windows")
        self.assertEqual(self.match.call_args.kwargs["explorer"], explorer)
        self.assertIn(str(explorer), self.path.read_text())
        explorer.write_text("modified")
        cua_qt.configure(self.desktop, event="qt-windows")
        self.assertFalse(self.path.exists())

    def test_rollback_to_version_without_probe_clears_owned_lines_and_preference(self):
        self.enable_desktop()
        (self.desktop.state / "luna-files/luna-qt-keys").unlink()
        lifecycle.resume_input(self.desktop, self.journal)
        self.assertFalse(self.apps.record.exists())
        self.assertFalse(self.path.exists())
