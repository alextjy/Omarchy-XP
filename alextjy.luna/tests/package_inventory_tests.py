"""Local inventory failures must stay with their source."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import appimages
import packages


class InventoryTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        environment = patch.dict(os.environ, HOME=folder.name, XDG_DATA_HOME=folder.name)
        environment.start()
        self.addCleanup(environment.stop)

    def test_invalid_appimage_sizes_do_not_hide_other_packages(self):
        for name, size in (("overflow", 10**400), ("negative", -1), ("boolean", True), ("editor", 4096)):
            folder = appimages.app_dir(name)
            folder.mkdir(parents=True)
            record = dict(name=name, size=size, version="1", source="", arch="x86_64", sha1="a" * 40, files={})
            (folder / "record.json").write_text(json.dumps(record))
        with patch.object(packages, "sources", return_value=("AppImage",)):
            result = packages.collect()["AppImage"]
        self.assertTrue(result["error"])
        self.assertEqual([item["name"] for item in result["items"]], ["editor"])
