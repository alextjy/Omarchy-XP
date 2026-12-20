"""Exercise theme changes using disposable XDG files and a stand-in executable."""
from pathlib import Path
import json
import subprocess
import sys
import tempfile
import unittest
import os

script = Path(__file__).resolve().parents[1] / "integration.py"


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

    def switch(self, mode, success=True):
        env = dict(HOME=str(self.home), PATH=os.environ["PATH"])
        result = subprocess.run([sys.executable, "-B", script, mode], env=env, capture_output=True)
        self.assertEqual(result.returncode == 0, success, result.stderr)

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
