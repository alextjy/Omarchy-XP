"""Exercise theme changes using disposable XDG files and a stand-in executable."""
from pathlib import Path
import json
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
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

    def test_upgrade_adds_only_new_archive_formats(self):
        original = b"[Default Applications]\napplication/zip=old.desktop;\napplication/x-cpio=other.desktop;\n"
        self.generic.write_bytes(original)
        self.switch("on")
        saved = json.loads(self.record.read_bytes())
        saved["types"].remove("application/x-cpio")
        self.record.write_text(json.dumps(saved))
        self.entry.write_bytes(self.entry.read_bytes().replace(b"application/x-cpio;", b""))
        self.generic.write_bytes(self.generic.read_bytes().replace(b"luna-files.desktop;other.", b"other.")
                                 .replace(b"luna-files.desktop;old.", b"new."))
        self.switch("on")
        self.assertIn(b"application/x-cpio=luna-files.desktop;other.desktop;", self.generic.read_bytes())
        self.assertIn(b"application/zip=new.desktop;", self.generic.read_bytes())
        self.switch("off")
        self.assertEqual(self.generic.read_bytes(), original.replace(b"old.desktop", b"new.desktop"))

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
