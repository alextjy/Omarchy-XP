import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import selection
import selection_action
from quickshell_test import QuickshellTest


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


class LocalActionTests(unittest.TestCase):
    def setUp(self):
        self.home = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.enterContext(patch.dict(os.environ, HOME=str(self.home), XDG_CONFIG_HOME=str(self.home / "config")))
        self.folder = self.home / "config/omarchy/luna-actions"
        self.folder.mkdir(parents=True)
        self.script = self.folder / "filter"

    def launch(self, data, name="filter"):
        result = subprocess.run([sys.executable, "-B", selection_action.__file__, name], cwd=self.home,
                                input=data, capture_output=True, check=True, timeout=5)
        self.assertEqual(result.stderr, b"")
        return json.loads(result.stdout)

    def make_filter(self, body):
        self.script.write_text("#!/usr/bin/python3\nimport sys\n" + body)
        self.script.chmod(0o700)

    def test_input_is_private_literal_and_exact(self):
        self.make_filter("""import os
assert len(sys.argv) == 1
assert all("PRIVATE_INPUT" not in value for value in os.environ.values())
print("PRIVATE_INPUT", file=sys.stderr)
sys.stdout.buffer.write(sys.stdin.buffer.read())
""")
        text = "  PRIVATE_INPUT '\"\\ -n ; $(touch injected)\r\n中文 🧊\n "
        self.assertEqual(self.launch(text.encode()), {"text": text})
        self.assertFalse((self.home / "injected").exists())
        self.assertEqual(self.launch(b"x" * selection.MAX_BYTES), {"text": "x" * selection.MAX_BYTES})
        for data in (b"", b" \n", b"\0x", b"\xff", b"x" * (selection.MAX_BYTES + 1)):
            self.assertEqual(self.launch(data), {"error": "invalid"})

    def test_rejects_paths_symlinks_and_writable_or_missing_programs(self):
        for name in ("../filter", "/bin/cat", "filter --flag", "-x", "xx\n", "x" * 33):
            self.assertEqual(self.launch(b"x", name), {"error": "invalid"})
        self.assertEqual(self.launch(b"x"), {"error": "unavailable"})
        self.make_filter("print('ok')")
        (self.folder / "link").symlink_to(self.script)
        self.assertEqual(self.launch(b"x", "link"), {"error": "unavailable"})
        for mode in (0o600, 0o720, 0o707):
            self.script.chmod(mode)
            self.assertEqual(self.launch(b"x"), {"error": "unavailable"})
        self.script.chmod(0o700)
        self.folder.chmod(0o770)
        self.assertEqual(self.launch(b"x"), {"error": "unavailable"})

    def test_bounded_output_and_timeout(self):
        for body in ("pass", "print('ignored'); sys.exit(1)", "sys.stdout.buffer.write(b'\\xff')",
                     "print('bad\\0output')", "print('x' * 65536)"):
            self.make_filter(body)
            self.assertEqual(self.launch(b"x"), {"error": "failed"})
        self.make_filter("import time\ntime.sleep(5)")
        self.assertEqual(selection_action.run("filter", b"x", timeout=0.1), {"error": "timeout"})

    def test_word_count_example(self):
        example = Path(selection.__file__).parent / "examples/selection/word-count"
        self.script.write_bytes(example.read_bytes())
        self.script.chmod(0o700)
        self.assertEqual(self.launch("  你好\nXP  toolbar\n".encode()), {"text": "3"})


class LocalActionProcessTests(QuickshellTest):
    def test_example_and_superseded_result(self):
        self.stage("SelectionAction.qml", "PythonHelper.js", "selection*.py", "input_context.py")
        folder = self.home / ".config/omarchy/luna-actions"
        folder.mkdir(parents=True)
        example = Path(selection.__file__).parent / "examples/selection/unique-lines"
        (folder / "unique-lines").write_bytes(example.read_bytes())
        (folder / "unique-lines").chmod(0o700)
        log = self.launch(r"""import QtQuick
import Quickshell
ShellRoot {
    SelectionAction {
        id: job
        onCopied: text => {
            console.log("copied", JSON.stringify(text), JSON.stringify(status))
            Qt.quit()
        }
        onFailed: reason => {
            console.log("failed", reason)
            if (reason === "unavailable") start("3", "unique-lines", "  中文\nx\nx\n  中文\n")
            else Qt.quit()
        }
    }
    Component.onCompleted: Qt.callLater(() => {
        job.start("1", "unique-lines", "discard")
        job.cancel()
        console.log("cancel", JSON.stringify(job.status), job.input.length)
        job.start("2", "missing", "PRIVATE_MISSING_INPUT")
    })
    Timer { running: true; interval: 6000; onTriggered: Qt.quit() }
}""")
        self.assertIn('cancel {"error":"cancelled"} 0', log)
        self.assertIn("failed unavailable", log)
        self.assertIn(r'copied "  中文\nx\n" {"copied":true}', log)
        self.assertNotIn("discard", log)
        self.assertNotIn("PRIVATE_MISSING_INPUT", log)
