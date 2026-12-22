import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import selection


class SelectionTests(unittest.TestCase):
    def test_url_or_mail_not_shell_input(self):
        self.assertEqual(selection.destination("  omarchy.org/docs?lang=en  "), {"link": "https://omarchy.org/docs?lang=en"})
        self.assertEqual(selection.destination("http://[::1]:8000/"), {"link": "http://[::1]:8000/"})
        self.assertEqual(selection.destination("user+tag@example.org"), {"mail": "mailto:user+tag@example.org"})
        for value in ["file:///etc/passwd", "javascript:alert(1)", "https://example.org\nother", "https://[",
                      "https://name@example.org", "https://example.org:99999/", "user@example.org?bcc=b",
                      "https://a\\b", "<img src='x'>", "example.org;echo", "hello world"]:
            self.assertEqual(selection.destination(value), {}, value)

    def test_only_reveal_local_paths(self):
        with tempfile.TemporaryDirectory() as directory, patch.dict(os.environ, HOME=directory):
            file = Path(directory) / "two words.sh"
            file.touch()
            self.assertEqual(selection.destination(str(file)), {"folder": directory})
            self.assertEqual(selection.destination("~/two words.sh"), {"folder": directory})
            self.assertEqual(selection.destination(directory), {"folder": directory})
            self.assertEqual(selection.destination("~/missing"), {})
            with patch.object(Path, "is_dir", side_effect=PermissionError):
                self.assertEqual(selection.destination(str(file)), {})

    def test_read_primary_has_limits_and_preserves_whitespace(self):
        with tempfile.TemporaryDirectory() as directory:
            paste = Path(directory) / "wl-paste"
            paste.write_text('#!/bin/sh\n[ "$*" = "--primary --no-newline --type text" ] || exit 1\ncat "$CONTENT"\n')
            paste.chmod(0o700)
            content = Path(directory) / "text"
            with patch.dict(os.environ, PATH=directory + os.pathsep + os.environ["PATH"], CONTENT=str(content)):
                for data in (b"a" * selection.MAX_BYTES, " 中文\n".encode(), b"text\0data", b"\xff",
                             b"b" * (selection.MAX_BYTES + 1)):
                    content.write_bytes(data)
                    valid = len(data) <= selection.MAX_BYTES and b"\0" not in data and data != b"\xff"
                    self.assertEqual(selection.read_primary(), data.decode() if valid else "")

    @patch("selection.read_primary")
    @patch("selection.focused_field", return_value="password")
    def test_password_and_hold_do_not_read_primary(self, field, read):
        request = dict(app="editor", pid=24, selection=True, terminal=False, field=True)
        self.assertEqual(selection.inspect(request), {})
        field.return_value = "edit"
        result = selection.inspect(dict(request, selection=False))
        self.assertTrue(result["editable"])
        self.assertEqual(result["text"], "")
        read.assert_not_called()
        read.return_value = "example.com"
        result = selection.inspect(dict(request, app="kitty"))
        self.assertTrue(result["terminal"])
        self.assertFalse(result["editable"])
        self.assertEqual(result["link"], "https://example.com")
