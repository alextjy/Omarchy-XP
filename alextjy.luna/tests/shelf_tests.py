"""Exercise shelf storage with the same requests used by the QML editors."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

PLUGIN = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PLUGIN))
import shelf


class ShelfTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name) / "随手栏"

    def request(self, action, kind="notes", **values):
        return shelf.handle(dict(root=str(self.root), action=action, kind=kind, **values))

    def test_worker_creates_independent_folders_and_markdown_files(self):
        for kind, folder, body in (("notes", "Notes", "一\n\n**two**"), ("tasks", "Tasks", "- [x] A\n- [ ] B\n")):
            query = dict(root=str(self.root), kind=kind, action="save", title="小记 / 一", body=body)
            result = subprocess.run([sys.executable, "-B", PLUGIN / "shelf.py"], check=True,
                                    input=json.dumps(query) + "\n", text=True, capture_output=True)
            name = json.loads(result.stdout)["name"]
            self.assertTrue(name.startswith("小记 - 一 -- "))
            self.assertTrue(name.endswith(".md"))
            self.assertEqual((self.root / folder / name).read_text(), "# 小记 / 一\n\n" + body)
            self.assertEqual(self.request("load", kind)["document"]["body"], body)
            indexed, = self.request("load", kind, indexOnly=True)["items"]
            self.assertEqual(indexed["title"], query["title"])
        self.assertEqual({p.name for p in self.root.iterdir()}, {"Notes", "Tasks", "Clipboard", "Files"})

    def test_publish_refuses_new_name_taken_during_save(self):
        self.request("prepare")
        folder = self.root / "Notes"
        path = folder / "new.md"
        with patch.object(shelf.os, "fsync", side_effect=lambda fd: path.write_text("external")):
            with self.assertRaises(FileExistsError):
                shelf.publish(folder, path.name, "mine")
        self.assertEqual(path.read_text(), "external")
        self.assertEqual(list(folder.iterdir()), [path])

    def test_duplicate_titles_rename_and_failed_save(self):
        initial = self.request("save", title="One", body="first")
        other = self.request("save", title="One", body="second")
        self.assertNotEqual(initial["name"], other["name"])
        renamed = self.request("save", title="Two", body="edited", **initial)
        self.assertTrue(renamed["name"].startswith("Two -- "))
        self.assertFalse((self.root / "Notes" / initial["name"]).exists())
        with patch.object(shelf.os, "replace", side_effect=OSError), self.assertRaises(OSError):
            self.request("save", title="Two", body="failed", **renamed)
        self.assertEqual(len(list((self.root / "Notes").iterdir())), 2)
        self.assertEqual(self.request("load", name=renamed["name"])["document"]["body"], "edited")
        self.assertEqual(self.request("load", name=other["name"])["document"]["body"], "second")

    def test_stale_edit_and_delete_preserve_external_change(self):
        initial = self.request("save", title="One", body="original")
        path = self.root / "Notes" / initial["name"]
        path.write_text("external")
        stored = self.request("save", title="One", body="mine", **initial)
        self.assertTrue(stored["conflict"])
        with self.assertRaises(ValueError):
            self.request("trash", **initial)
        self.assertEqual(path.read_text(), "external")
        self.assertEqual(self.request("load", name=stored["name"])["document"]["body"], "mine")

    def test_simultaneous_edits_keep_both_versions(self):
        initial = self.request("save", title="One", body="original")
        with ThreadPoolExecutor(2) as pool:
            replies = list(pool.map(lambda text: self.request("save", title="One", body=text, **initial), ["a", "b"]))
        self.assertEqual(sum(reply["conflict"] for reply in replies), 1)
        bodies = {self.request("load", name=reply["name"])["document"]["body"] for reply in replies}
        self.assertEqual(bodies, {"a", "b"})

    def test_edit_during_flush_keeps_external_file(self):
        old = self.request("save", title="Doc", body="one")
        path = self.root / "Notes" / old["name"]
        with patch.object(shelf.os, "fsync", side_effect=lambda fd: path.write_text("two")):
            result = self.request("save", title="Doc", body="three", **old)
        self.assertTrue(result["conflict"])
        self.assertEqual(path.read_text(), "two")
        self.assertEqual(self.request("load", name=result["name"])["document"]["body"], "three")

    def test_text_in_files_only_shelf(self):
        text = "First\nsecond"
        item, = self.request("text", "files", text=text)["items"]
        self.assertEqual(Path(item["path"]).read_text(), text)
        self.assertEqual(Path(item["path"]).parent, self.root / "Files")

    def test_dotfiles_are_visible_but_staged_copies_are_private(self):
        self.request("prepare")
        folder = self.root / "Files"
        (folder / ".gitignore").write_text("cache")
        (folder / ".luna-copy-temp").mkdir()
        (folder / ".shelf-temp").touch()
        item, = self.request("load", "files")["items"]
        self.assertEqual(item["name"], ".gitignore")
        self.assertEqual(shelf.member(folder, item["name"]), folder / ".gitignore")
        for invalid in ("..", "../other", ".luna-copy-temp", ".shelf-temp"):
            with self.assertRaises(ValueError):
                shelf.member(folder, invalid)

    def test_invalid_paths_and_linked_folders(self):
        with self.assertRaises(ValueError):
            shelf.prepare("relative")
        self.request("prepare")
        for name in ["../one.md", "/file.md", ".private.md", "file.txt"]:
            with self.assertRaises(ValueError):
                self.request("save", name=name, title="ignored", body="")
        (self.root / "Notes").rmdir()
        (self.root / "Notes").symlink_to(self.root / "Tasks")
        with self.assertRaises(ValueError):
            self.request("save", title="ignored", body="")
        self.assertFalse(list((self.root / "Tasks").iterdir()))

    def test_clips_are_only_written_on_request(self):
        self.assertEqual(self.request("load", "clipboard")["items"], [])
        clip = "  <b>text</b>\nsecond line\n"
        result = self.request("pin", "clipboard", text=clip)
        item, = result["items"]
        self.assertEqual(result["pinnedVersion"], item["version"])
        self.assertEqual(item["text"], clip)
        self.assertEqual((self.root / "Clipboard" / item["name"]).read_text(), clip)
        with self.assertRaises(ValueError):
            self.request("pin", "clipboard", image=str(self.root / "private.png"))

    def test_pinned_clip_preserves_mixed_line_endings_after_reload(self):
        text = "first\r\nsecond\rthird\n"
        self.request("pin", "clipboard", text=text)
        item, = self.request("load", "clipboard")["items"]
        self.assertEqual(item["text"], text)

    def test_saved_image_survives_history_cleanup(self):
        state = self.root.parent / "state"
        source = state / "omarchy/clipboard-images/screen.png"
        source.parent.mkdir(parents=True)
        image = (PLUGIN / "art/omarchy.png").read_bytes()
        source.write_bytes(image)
        with patch.dict(os.environ, XDG_STATE_HOME=str(state)):
            self.request("pin", "clipboard", image=str(source))
        source.unlink()
        item, = self.request("load", "clipboard")["items"]
        self.assertEqual(item["mime"], "image/png")
        self.assertEqual(Path(item["path"]).read_bytes(), image)
