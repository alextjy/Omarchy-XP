"""Exercise theme changes using disposable XDG files and a stand-in executable."""
from pathlib import Path
import json
import runpy
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch
import os

script = Path(__file__).resolve().parents[1] / "integration.py"
root = script.parents[2]
sys.path.insert(0, str(root))
from luna_installer.desktop import Desktop
from luna_installer.journal import Journal


class SwitchingTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="luna test ")
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)
        program = self.home / ".local/state/omarchy/luna-files/luna-files"
        program.parent.mkdir(parents=True)
        program.touch(mode=0o755)
        config = self.home / ".config"
        config.mkdir()
        self.generic = config / "mimeapps.list"
        self.hypr = config / "hyprland-mimeapps.list"
        self.entry = self.home / ".local/share/applications/luna-files.desktop"
        self.service = self.home / ".local/share/dbus-1/services/org.freedesktop.FileManager1.service"
        self.record = self.home / ".local/state/omarchy/luna-file-associations.json"
        self.chooser = self.service.with_name("org.freedesktop.impl.portal.desktop.luna.service")
        self.descriptor = self.home / ".local/share/xdg-desktop-portal/portals/luna.portal"
        self.portals = config / "xdg-desktop-portal/hyprland-portals.conf"
        self.chooser_record = self.record.with_name("luna-file-chooser.json")
        self.env = dict(HOME=str(self.home), PATH=os.environ["PATH"])

    def switch(self, mode, success=True):
        result = subprocess.run([sys.executable, "-B", script, mode], env=self.env, capture_output=True)
        self.assertEqual(result.returncode == 0, success, result.stderr)

    def interrupt_after(self, path):
        replace = os.replace

        def interrupt(source, target):
            replace(source, target)
            if target == path:
                raise KeyboardInterrupt

        with (patch.dict(os.environ, self.env, clear=True), patch("os.replace", interrupt),
              self.assertRaises(KeyboardInterrupt)):
            runpy.run_path(str(script))["switch"](True)

    def test_chooser_preserves_omarchy_backends(self):
        self.portals.parent.mkdir()
        original = (b"# desktop\r\n[preferred]\r\ndefault=hyprland;gtk\r\n"
                    b"org.freedesktop.impl.portal.FileChooser = folio;gtk\r\n"
                    b"org.freedesktop.impl.portal.Secret=gnome-keyring")
        self.portals.write_bytes(original)
        self.switch("on")
        self.switch("on")
        self.assertIn("DBusName=org.freedesktop.impl.portal.desktop.luna\n", self.descriptor.read_text())
        self.assertIn("Interfaces=org.freedesktop.impl.portal.FileChooser;\n", self.descriptor.read_text())
        self.assertIn(" --file-chooser\n", self.chooser.read_text())
        self.assertEqual(self.portals.read_bytes(), original.replace(b"folio", b"luna;folio"))
        self.switch("off")
        self.assertEqual(self.portals.read_bytes(), original)
        self.assertFalse(self.chooser.exists() or self.descriptor.exists() or self.chooser_record.exists())

    def test_inherit_generic_and_keep_subsequent_edits(self):
        self.portals.parent.mkdir()
        generic = self.portals.with_name("portals.conf")
        original = b"[preferred]\ndefault=custom;gtk\norg.freedesktop.impl.portal.Screenshot=hyprland\n"
        generic.write_bytes(original)
        self.switch("on")
        self.assertIn(b"FileChooser=luna\n", self.portals.read_bytes())
        self.assertIn(b"Screenshot=hyprland", self.portals.read_bytes())
        self.switch("off")
        self.assertFalse(self.portals.exists())
        self.assertEqual(generic.read_bytes(), original)
        self.switch("on")
        self.portals.write_bytes(self.portals.read_bytes().replace(b"custom", b"edited"))
        self.switch("off")
        self.assertEqual(self.portals.read_bytes(), original.replace(b"custom", b"edited"))

    def test_retint_does_not_reclaim_user_chooser(self):
        self.portals.parent.mkdir()
        self.portals.write_bytes(b"[preferred]\norg.freedesktop.impl.portal.FileChooser=gtk\n")
        self.switch("on")
        changed = self.portals.read_bytes().replace(b"luna;gtk", b"other;gtk")
        self.portals.write_bytes(changed)
        self.chooser.write_text("user service")
        self.switch("on")
        self.assertEqual(self.portals.read_bytes(), changed)
        self.switch("off")
        self.assertEqual(self.portals.read_bytes(), changed)
        self.assertEqual(self.chooser.read_text(), "user service")
        self.assertFalse(self.descriptor.exists())
        self.switch("on")
        self.assertFalse(self.chooser_record.exists())
        self.switch("off")
        self.assertEqual(self.chooser.read_text(), "user service")

    def test_interrupted_chooser_reload_keeps_manual_backend(self):
        self.portals.parent.mkdir()
        original = b"[preferred]\norg.freedesktop.impl.portal.FileChooser=gtk\n"
        self.portals.write_bytes(original)
        self.interrupt_after(self.portals)
        self.assertIn(b"FileChooser=luna;gtk", self.portals.read_bytes())
        personal = original.replace(b"gtk", b"personal;gtk")
        self.portals.write_bytes(personal)
        self.switch("on")
        self.switch("on")
        self.assertEqual(self.portals.read_bytes(), personal)
        self.switch("off")
        self.assertEqual(self.portals.read_bytes(), personal)
        self.assertFalse(self.chooser.exists() or self.descriptor.exists() or self.chooser_record.exists())

    def test_chooser_failed_reload_records_rollback_before_cleanup(self):
        with patch.dict(os.environ, self.env, clear=True):
            switch = runpy.run_path(str(script))["switch"]
            with (patch.dict(switch.__globals__, reload_portals=Mock(side_effect=OSError("restart failed"))),
                  self.assertRaisesRegex(OSError, "restart failed")):
                switch(True)
        saved = json.loads(self.chooser_record.read_bytes())
        self.assertTrue(saved.get("restoring"))
        self.assertFalse(saved["applied"])
        self.assertFalse(self.chooser.exists() or self.descriptor.exists() or self.portals.exists())
        self.switch("on")
        self.assertIn(b"FileChooser=luna", self.portals.read_bytes())
        self.switch("chooser-off")
        self.assertFalse(self.chooser_record.exists() or self.portals.exists())
        self.assertTrue(self.record.exists())
        self.switch("off")

    def test_chooser_off_during_reload_cancels_only_registration(self):
        self.enterContext(patch.dict(os.environ, self.env, clear=True))
        switch = runpy.run_path(str(script))["switch"]
        for timeout in (False, True):
            with self.subTest(timeout=timeout):
                def cancel_registration():
                    self.switch("chooser-off")
                    if timeout:
                        raise OSError("restart timed out")

                with patch.dict(switch.__globals__, reload_portals=cancel_registration):
                    switch(True)
                self.assertFalse(self.chooser_record.exists() or self.portals.exists() or self.chooser.exists())
                self.assertTrue(self.record.exists() and self.entry.exists() and self.service.exists())
                self.switch("off")

    def test_late_chooser_shutdown_keeps_the_new_registration(self):
        self.switch("on")
        with patch.dict(os.environ, self.env, clear=True):
            chooser = runpy.run_path(str(script))["file_chooser"]
            with patch.dict(chooser.__globals__, reload_portals=lambda: self.switch("on")):
                chooser(False)
        self.assertTrue(self.chooser_record.exists() and self.portals.exists() and self.chooser.exists())
        self.switch("off")
        self.assertFalse(self.chooser_record.exists() or self.portals.exists() or self.chooser.exists())

    def test_symlink_and_foreign_descriptor_are_preserved(self):
        self.portals.parent.mkdir()
        target = self.home / "custom"
        target.write_text("[preferred]\ndefault=gtk")
        self.portals.symlink_to(target)
        self.switch("on")
        self.assertFalse(self.chooser_record.exists() or self.descriptor.exists())
        self.switch("off")
        self.assertTrue(self.portals.is_symlink())
        self.assertEqual(target.read_text(), "[preferred]\ndefault=gtk")
        self.portals.unlink()
        self.descriptor.parent.mkdir(parents=True)
        self.descriptor.write_text("existing")
        self.switch("on")
        self.switch("off")
        self.assertEqual(self.descriptor.read_text(), "existing")
        self.assertFalse(self.chooser.exists() or self.portals.exists())

    def test_restart_failure_and_interruption(self):
        runtime = self.home / "runtime"
        (runtime / "systemd").mkdir(parents=True)
        (runtime / "systemd/private").touch()
        self.env.update(PATH=str(runtime) + os.pathsep + self.env["PATH"], XDG_RUNTIME_DIR=str(runtime))
        for command in ("busctl", "systemctl"):
            executable = runtime / command
            executable.write_text('#!/bin/sh\necho "$@" >> "$HOME/log"\n'
                                  'if [ "$2" = try-restart ] && [ -f "$HOME/fail" ]; then\n'
                                  '    rm "$HOME/fail"\n    exit 1\nfi\n')
            executable.chmod(0o700)
        (self.home / "fail").touch()
        self.switch("on", success=False)
        self.assertFalse(self.chooser.exists() or self.descriptor.exists() or self.chooser_record.exists())
        self.assertFalse(self.portals.exists() or self.entry.exists())
        self.switch("on")
        saved = json.loads(self.chooser_record.read_bytes())
        saved["applied"] = False
        self.chooser_record.write_text(json.dumps(saved))
        self.descriptor.unlink()
        self.switch("on")
        self.assertTrue(self.chooser.exists() and self.descriptor.exists())
        self.assertEqual(self.portals.read_text().count("FileChooser=luna"), 1)
        before = (self.home / "log").read_bytes()
        self.assertIn(b"--user try-restart xdg-desktop-portal.service", before)
        self.switch("on")
        self.assertEqual((self.home / "log").read_bytes(), before)
        (self.home / "fail").touch()
        self.switch("off", success=False)
        self.assertTrue(self.chooser_record.exists())
        self.assertFalse(self.portals.exists() or self.chooser.exists() or self.descriptor.exists())
        self.switch("off")
        self.assertFalse(self.portals.exists() or self.chooser_record.exists())

    def test_rollback_to_pre_chooser_release_on_active_xp(self):
        with patch.dict(os.environ, self.env, clear=True):
            desktop = Desktop(root, self.home)
            desktop.shell.parent.mkdir(parents=True)
            desktop.shell.write_text(json.dumps({desktop.plugin.name: {"layoutVersion": 4}, "bar": {}}))
            Journal(self.home).prepare()
            journal = Journal(self.home, upgrade=True)
            journal.prepare()
            with (patch.object(desktop, "current_theme", return_value=desktop.theme.name),
                  patch.object(desktop, "lock_enabled", return_value=True),
                  patch("luna_installer.desktop.run") as command):
                info = desktop.remember_desktop(journal, [], {"ready": True})
                self.assertFalse(info["chooser_active"])
                self.switch("on")

                def run(*args, **env):
                    if args[0] == "python3":
                        self.assertEqual(args[2], desktop.plugin / "files/integration.py")
                        self.switch(args[3])

                command.side_effect = run
                desktop.deactivate(journal, info)
        self.assertFalse(self.chooser_record.exists() or self.chooser.exists())
        self.assertFalse(self.portals.parent.exists() or self.descriptor.parent.parent.exists())
        self.assertTrue(self.entry.exists() and self.service.exists() and self.record.exists())

    def test_repeat_switch_and_restore(self):
        original = (b"# existing\r\n[Default Applications]\r\ninode/directory = flea.desktop;other.desktop;\r\n"
                    b"[Added Associations]\r\ninode/directory=viewer.desktop;\r\n")
        self.generic.write_bytes(original)
        self.switch("on")
        self.switch("on")
        self.assertTrue(self.entry.exists() and self.service.exists())
        launcher = self.entry.read_text().splitlines()
        self.assertIn("Name[zh_CN]=我的电脑", launcher)
        self.assertIn(f"Icon={script.parent}/art/computer.png", launcher)
        self.assertNotIn("NoDisplay=true", launcher)
        types = next(line for line in launcher if line.startswith("MimeType=")).split("=")[1].strip(";").split(";")
        for mime in ("application/x-veracrypt-volume", "application/x-truecrypt-volume",
                     "application/vnd.cryptomator.vault",
                     "application/zip", "application/x-7z-compressed", "application/vnd.rar",
                     "application/x-tar", "application/x-compressed-tar", "application/x-bzip2-compressed-tar",
                     "application/x-xz-compressed-tar", "application/x-zstd-compressed-tar", "application/gzip"):
            self.assertIn(mime, types)
        rows = b"".join(mime.encode() + b"=luna-files.desktop;\r\n" for mime in types if mime != "inode/directory")
        expected = original.replace(b"flea.", b"luna-files.desktop;flea.")
        self.assertEqual(self.generic.read_bytes(), expected.replace(b"inode/directory =", rows + b"inode/directory ="))
        self.switch("off")
        self.switch("off")
        self.assertFalse(self.entry.exists() or self.service.exists() or self.record.exists())
        self.assertEqual(self.generic.read_bytes(), original)

    def activate_before_cpio(self, original):
        self.generic.write_bytes(original)
        self.switch("on")
        saved = json.loads(self.record.read_bytes())
        saved["types"].remove("application/x-cpio")
        self.record.write_text(json.dumps(saved))
        self.entry.write_bytes(self.entry.read_bytes().replace(b"application/x-cpio;", b""))
        self.generic.write_bytes(self.generic.read_bytes().replace(b"luna-files.desktop;other.", b"other."))

    def test_upgrade_adds_only_new_archive_formats(self):
        original = b"[Default Applications]\napplication/zip=old.desktop;\napplication/x-cpio=other.desktop;\n"
        self.activate_before_cpio(original)
        self.generic.write_bytes(self.generic.read_bytes().replace(b"luna-files.desktop;old.", b"new."))
        self.switch("on")
        self.assertIn(b"application/x-cpio;", self.entry.read_bytes())
        self.assertIn(b"application/x-cpio=luna-files.desktop;other.desktop;", self.generic.read_bytes())
        self.assertIn(b"application/zip=new.desktop;", self.generic.read_bytes())
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), original.replace(b"old.desktop", b"new.desktop"))

    def test_upgrade_recovers_new_format_after_interruption(self):
        original = b"[Default Applications]\napplication/x-cpio=other.desktop;\n"
        for path in (self.entry, self.record):
            with self.subTest(interrupted_after=path.name):
                self.activate_before_cpio(original)
                self.generic.write_bytes(self.generic.read_bytes().replace(
                    b"application/zip=luna-files.", b"application/zip=personal."))
                self.interrupt_after(path)
                self.switch("on")
                active = self.generic.read_bytes()
                self.switch("off")
                self.assertIn(b"application/x-cpio=luna-files.desktop;other.desktop;", active)
                self.assertIn(b"application/zip=personal.desktop;", active)
                self.assertEqual(self.generic.read_bytes(), original.replace(
                    b"application/x-cpio", b"application/zip=personal.desktop;\napplication/x-cpio"))

    def test_failed_upgrade_retries_both_registration_and_association(self):
        original = b"[Default Applications]\napplication/x-cpio=other.desktop;\n"
        self.activate_before_cpio(original)
        replace = os.replace

        def fail_preferences(source, target):
            if target == self.generic:
                raise OSError("write failed")
            replace(source, target)

        with (patch.dict(os.environ, self.env, clear=True), patch("os.replace", fail_preferences),
              self.assertRaisesRegex(OSError, "write failed")):
            runpy.run_path(str(script))["switch"](True)
        self.assertNotIn(b"application/x-cpio;", self.entry.read_bytes())
        self.switch("on")
        self.assertIn(b"application/x-cpio;", self.entry.read_bytes())
        self.assertIn(b"application/x-cpio=luna-files.desktop;other.desktop;", self.generic.read_bytes())
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), original)

    def test_interrupted_activation_preserves_replaced_default(self):
        self.generic.write_bytes(b"[Default Applications]\napplication/zip=old.desktop;\n")
        self.interrupt_after(self.generic)
        edited = self.generic.read_bytes().replace(b"luna-files.desktop;old.desktop", b"personal.desktop")
        self.generic.write_bytes(edited)
        self.switch("on")
        self.assertEqual(self.generic.read_bytes(), edited)
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), b"[Default Applications]\napplication/zip=personal.desktop;\n")

    def test_interrupted_activation_retries_only_unchanged_defaults(self):
        original = b"[Default Applications]\napplication/zip=old.desktop;\ninode/directory=files.desktop;\n"
        self.generic.write_bytes(original)
        self.interrupt_after(self.record)
        edited = original.replace(b"old.desktop", b"personal.desktop")
        self.generic.write_bytes(edited)
        self.switch("on")
        current = self.generic.read_bytes()
        self.assertIn(b"inode/directory=luna-files.desktop;files.desktop;", current)
        self.assertIn(b"application/zip=personal.desktop;", current)
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), edited)

    def test_interrupted_upgrade_preserves_edit_after_mime_write(self):
        self.activate_before_cpio(b"[Default Applications]\napplication/x-cpio=other.desktop;\n")
        self.interrupt_after(self.generic)
        edited = self.generic.read_bytes().replace(b"luna-files.desktop;other.", b"personal.")
        self.generic.write_bytes(edited)
        self.switch("on")
        self.assertEqual(self.generic.read_bytes(), edited)
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), b"[Default Applications]\napplication/x-cpio=personal.desktop;\n")

    def test_original_luna_association_survives_repeated_switches(self):
        original = b"[Default Applications]\ninode/directory=luna-files.desktop;other.desktop;\n"
        self.generic.write_bytes(original)
        self.switch("on")
        self.switch("on")
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), original)
        self.switch("on")
        self.generic.write_bytes(self.generic.read_bytes().replace(b"luna-files.desktop;other.", b"personal."))
        self.switch("on")
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), original.replace(b"luna-files.desktop;other.", b"personal."))

    def test_unfinished_activation_does_not_claim_existing_directory_choice(self):
        original = b"[Default Applications]\ninode/directory=luna-files.desktop;other.desktop;\n"
        self.generic.write_bytes(original)
        self.interrupt_after(self.entry)
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), original)

    def test_new_default_section_kept_for_user_additions(self):
        self.switch("on")
        edits = b"# [personal]\n  text/plain=editor.desktop;\n"
        self.generic.write_bytes(self.generic.read_bytes() + edits)
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), b"[Default Applications]\n" + edits)

    def test_edited_service_survives_retint_and_exit(self):
        self.switch("on")
        service = self.service.read_bytes().replace(b"Exec=", b"Exec=personal ")
        self.service.write_bytes(service)
        self.switch("on")
        self.assertEqual(self.service.read_bytes(), service)
        self.switch("off")
        self.assertEqual(self.service.read_bytes(), service)

    def test_service_removal_failure_reaches_caller_for_retry(self):
        self.switch("on")
        unlink = Path.unlink

        def fail_service(path, **kwargs):
            if path == self.service:
                raise OSError("service busy")
            unlink(path, **kwargs)

        with (patch.dict(os.environ, self.env, clear=True), patch.object(Path, "unlink", fail_service),
              self.assertRaisesRegex(OSError, "service busy")):
            runpy.run_path(str(script))["switch"](False)
        self.assertTrue(self.service.exists())
        self.switch("off")
        self.assertFalse(self.service.exists())

    def test_edited_launcher_survives_retint_and_exit(self):
        self.switch("on")
        entry = self.entry.read_bytes().replace(b"Name=My Computer", b"Name=Personal")
        self.entry.write_bytes(entry)
        self.switch("on")
        self.assertEqual(self.entry.read_bytes(), entry)
        self.switch("off")
        # LocalSend watches this marker to decide whether to keep running.
        personal = entry.replace(b"X-Luna-Managed=true\n", b"X-Luna-Managed=false\n")
        self.assertEqual(self.entry.read_bytes(), personal)
        self.assertFalse(self.record.exists() or self.generic.exists())
        self.switch("on")
        self.assertEqual(self.entry.read_bytes(), entry)
        self.switch("off")
        self.assertEqual(self.entry.read_bytes(), personal)

    def test_launcher_edited_during_portal_shutdown_survives(self):
        self.switch("on")
        personal = self.entry.read_bytes().replace(b"Name=My Computer", b"Name=Personal")
        with patch.dict(os.environ, self.env, clear=True):
            switch = runpy.run_path(str(script))["switch"]
            with patch.dict(switch.__globals__, reload_portals=lambda: self.entry.write_bytes(personal)):
                switch(False)
        self.assertEqual(self.entry.read_bytes(), personal.replace(b"X-Luna-Managed=true", b"X-Luna-Managed=false"))

    def test_launcher_created_during_registration_survives_rollback(self):
        self.entry.parent.mkdir(parents=True)
        self.enterContext(patch.dict(os.environ, self.env, clear=True))
        switch = runpy.run_path(str(script))["switch"]

        for personal in (b"[Desktop Entry]\nName=Personal\nExec=personal\n", b""):
            with self.subTest(content=personal):
                def create_launcher():
                    if not self.entry.exists():
                        self.entry.write_bytes(personal)

                with patch.dict(switch.__globals__, reload_portals=create_launcher), self.assertRaises(OSError):
                    switch(True)
                self.assertEqual(self.entry.read_bytes(), personal)
                self.assertFalse(self.record.exists() or self.chooser_record.exists() or self.portals.exists())
                self.entry.unlink()

    def test_custom_launch_command_preserved_on_exit(self):
        self.switch("on")
        entry = self.entry.read_bytes().replace(b"Exec=", b"Exec=personal ")
        self.entry.write_bytes(entry)
        self.switch("off")
        self.assertEqual(self.entry.read_bytes(), entry.replace(b"X-Luna-Managed=true\n", b"X-Luna-Managed=false\n"))

    def test_activation_never_claims_an_explicitly_unmanaged_launcher(self):
        self.switch("on")
        custom = self.entry.read_bytes().replace(b"X-Luna-Managed=true", b"X-Luna-Managed=false")
        self.entry.write_bytes(custom)
        self.switch("on")
        self.switch("off")
        self.assertTrue(self.entry.is_file())
        self.assertEqual(self.entry.read_bytes(), custom)

    def test_launcher_marker_in_personal_text_is_preserved(self):
        self.switch("on")
        comment = b"Comment=X-Luna-Managed=true\n"
        self.entry.write_bytes(self.entry.read_bytes() + comment)
        self.switch("off")
        self.assertIn(comment, self.entry.read_bytes())

    def test_launcher_mime_edit_survives_retint(self):
        self.switch("on")
        entry = self.entry.read_bytes().replace(b"application/zip;", b"")
        self.entry.write_bytes(entry)
        self.switch("on")
        self.assertEqual(self.entry.read_bytes(), entry)
        self.switch("off")
        self.assertEqual(self.entry.read_bytes(), entry.replace(b"X-Luna-Managed=true\n", b"X-Luna-Managed=false\n"))

    def test_unmanaged_launcher_is_never_claimed(self):
        self.entry.parent.mkdir(parents=True)
        custom = b"[Desktop Entry]\nName=Personal\nExec=personal\n"
        self.entry.write_bytes(custom)
        self.switch("on", success=False)
        self.switch("off")
        self.assertEqual(self.entry.read_bytes(), custom)
        self.assertFalse(self.service.exists() or self.record.exists() or self.generic.exists())

    def test_foreign_launcher_link_does_not_block_cleanup(self):
        self.switch("on")
        replacement = self.home / "own.desktop"
        self.entry.rename(replacement)
        self.entry.symlink_to(replacement)
        content = replacement.read_bytes()
        self.switch("off")
        self.assertTrue(self.entry.is_symlink())
        self.assertEqual(replacement.read_bytes(), content)
        self.assertFalse(self.record.exists() or self.generic.exists() or self.service.exists())
        replacement.unlink()
        self.switch("off")
        self.assertTrue(self.entry.is_symlink())

    def test_exit_preserves_replacement_link_and_releases_service(self):
        self.switch("on")
        replacement = self.home / "personal.list"
        self.generic.rename(replacement)
        self.generic.symlink_to(replacement)
        content = replacement.read_bytes()
        self.switch("off")
        self.assertTrue(self.generic.is_symlink())
        self.assertEqual(replacement.read_bytes(), content)
        self.assertFalse(self.record.exists() or self.entry.exists() or self.service.exists())

    def test_archive_overrides_and_edits(self):
        original = b"[Default Applications]\napplication/zip=one.desktop;two.desktop;\n"
        self.generic.write_bytes(original)
        specific = (b"[Default Applications]\napplication/zip=other.desktop;backup.desktop;\n"
                    b"application/x-tar=old.desktop\n[Added Associations]\napplication/zip=tool.desktop;\n")
        self.hypr.write_bytes(specific)
        self.switch("on")
        active = self.hypr.read_bytes()
        self.assertIn(b"application/zip=luna-files.desktop;other.desktop;backup.desktop;", active)
        self.assertIn(b"application/x-tar=luna-files.desktop;old.desktop\n", active)
        edited = active.replace(b"application/zip=luna-files", b"application/zip=new.desktop;luna-files")
        self.hypr.write_bytes(edited)
        self.switch("on")
        self.assertEqual(self.hypr.read_bytes(), edited)
        self.switch("off")
        self.assertEqual(self.hypr.read_bytes(), specific.replace(b"zip=other.", b"zip=new.desktop;other."))
        self.assertEqual(self.generic.read_bytes(), original)

    def test_replaced_archive_preference_survives_retint(self):
        self.generic.write_bytes(b"[Default Applications]\napplication/zip=old.desktop\n")
        self.switch("on")
        edited = self.generic.read_bytes().replace(b"luna-files.desktop;old.desktop", b"new.desktop")
        self.generic.write_bytes(edited)
        self.switch("on")
        self.assertEqual(self.generic.read_bytes(), edited)
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), b"[Default Applications]\napplication/zip=new.desktop\n")

    def test_existing_empty_file_and_legacy_directory_default(self):
        self.generic.touch()
        self.switch("on")
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), b"")
        self.entry.write_bytes(b"[Desktop Entry]\nX-Luna-Managed=true\nMimeType=inode/directory;\n")
        self.generic.write_bytes(b"[Default Applications]\ninode/directory=luna-files.desktop;old.desktop;")
        self.switch("on")
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), b"[Default Applications]\ninode/directory=old.desktop;")

    def test_interrupted_legacy_launcher_upgrade_retires_directory_default(self):
        self.entry.parent.mkdir(parents=True)
        self.entry.write_bytes(b"[Desktop Entry]\nX-Luna-Managed=true\nMimeType=inode/directory;\n")
        self.generic.write_bytes(b"[Default Applications]\ninode/directory=luna-files.desktop;old.desktop;\n")
        self.interrupt_after(self.entry)
        self.switch("on")
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), b"[Default Applications]\ninode/directory=old.desktop;\n")

    def test_preserve_user_edits_and_custom_service(self):
        self.service.parent.mkdir(parents=True)
        self.service.write_bytes(b"custom service")
        self.hypr.write_bytes(b"[Default Applications]\ninode/directory=original.desktop")
        self.switch("on")
        self.assertIn(b"luna-files.desktop", self.hypr.read_bytes())
        edited = self.hypr.read_bytes().replace(b"=", b"=new.desktop;") + b"\ntext/plain=editor.desktop\n"
        self.hypr.write_bytes(edited)
        self.switch("off")
        self.assertEqual(self.hypr.read_bytes(), edited.replace(b"luna-files.desktop;", b""))
        self.assertFalse(self.generic.exists())
        self.assertEqual(self.service.read_bytes(), b"custom service")

    def test_no_previous_default(self):
        for original in (b"", b"[Added Associations]\ninode/directory=viewer.desktop;\n",
                         b"[Default Applications]\ntext/plain=editor.desktop\n"):
            if original:
                self.generic.write_bytes(original)
            self.switch("on")
            self.assertIn(b"inode/directory=luna-files.desktop;", self.generic.read_bytes())
            self.switch("off")
            if original:
                self.assertEqual(self.generic.read_bytes(), original)
            else:
                self.assertFalse(self.generic.exists())

    def test_linked_preferences(self):
        source = self.home / "linked.list"
        source.write_bytes(b"[Default Applications]\ninode/directory=original.desktop\n")
        self.generic.symlink_to(source)
        self.switch("on")
        self.assertTrue(self.generic.is_symlink())
        self.assertIn(b"luna-files.desktop", self.hypr.read_bytes())
        self.switch("off")
        self.assertFalse(self.hypr.exists())
        self.hypr.symlink_to(source)
        self.switch("on", success=False)
        self.assertFalse(self.entry.exists() or self.service.exists() or self.record.exists())
        self.assertEqual(source.read_bytes(), b"[Default Applications]\ninode/directory=original.desktop\n")


if __name__ == "__main__":
    unittest.main()
