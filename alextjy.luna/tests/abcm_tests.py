"""Run the Smart ABC commands against private Fcitx and Rime data."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import yaml


PLUGIN = Path(__file__).resolve().parents[1]
PROFILE = """[Groups/0]
Name=Main
Default Layout=us
DefaultIM=pinyin

[Groups/0/Items/0]
Name=keyboard-us
Layout=

[Groups/0/Items/1]
Name=pinyin
Layout=

[GroupOrder]
0=Main
"""


class AbcmTest(unittest.TestCase):
    def setUp(self):
        self.home = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.rime = self.home / ".local/share/fcitx5/rime"
        self.profile = self.home / ".config/fcitx5/profile"
        self.state = self.home / ".local/state/omarchy"
        manifest = self.state / "current/theme/alextjy.luna/manifest.json"
        manifest.parent.mkdir(parents=True)
        manifest.touch()
        # Simulate full and single-schema builds, including a failed compilation.
        compiler = self.home / "rime_deployer"
        compiler.write_text(f"#!{sys.executable}\n" + """
from pathlib import Path
import sys
import shutil
stage = Path(sys.argv[-2])
output = stage / 'build'
output.mkdir()
if (stage.parent / 'finishing-deploy').exists():
    (stage.parent / 'user.yaml').write_text('var: {last_build_time: 42, previously_selected_schema: previous}')
    (stage.parent / 'build/default.yaml').write_text('schema_list: [{schema: previous}]')
(output / 'default.yaml').write_text('schema_list: [{schema: luna_abcm}]')
schema = stage / 'luna_abcm.schema.yaml'
if 'dictionary: missing' in schema.read_text():
    sys.exit(1)
shutil.copyfile(schema, output / schema.name)
(output / 'luna_abcm.prism.bin').touch()
""")
        compiler.chmod(0o755)
        self.env = dict(HOME=str(self.home), XDG_RUNTIME_DIR=str(self.home), PATH=str(self.home),
                        DBUS_SESSION_BUS_ADDRESS="unix:path=/nonexistent", LANG="C.UTF-8")

    def command(self, action, request=None, fails=False):
        result = subprocess.run([sys.executable, "-B", PLUGIN / "abcm.py", action], env=self.env,
                                input=json.dumps(request), text=True, capture_output=True, timeout=10)
        self.assertEqual(result.returncode, int(fails), result.stderr)
        return json.loads(result.stdout) if result.stdout else None

    def test_switch_and_reinstall_preserve_first_backup(self):
        self.profile.parent.mkdir(parents=True)
        self.profile.write_text(PROFILE)
        self.rime.mkdir(parents=True)
        config = self.rime / "default.custom.yaml"
        config.write_text("# my list\npatch:\n  schema_list: [{schema: other}]\n  menu/page_size: 4\n")
        user = self.rime / "user.yaml"
        user.write_text("var: {previously_selected_schema: other}\n")
        originals = {f: f.read_bytes() for f in (self.profile, config, user)}
        self.command("on")
        self.command("on")
        self.assertIn("DefaultIM=rime", self.profile.read_text())
        self.assertEqual(self.profile.read_text().count("Name=rime"), 1)
        self.assertIn("Name=pinyin", self.profile.read_text())
        self.assertEqual(yaml.safe_load(user.read_text())["var"]["previously_selected_schema"], "luna_abcm")
        patch = yaml.safe_load(config.read_text())["patch"]
        self.assertEqual(patch["schema_list"], [{"schema": "other"}])
        self.assertEqual(patch["schema_list/@before 0"], {"schema": "luna_abcm"})
        self.assertEqual(patch["menu/page_size"], 4)
        self.command("off")
        self.command("off")
        for path, value in originals.items():
            self.assertEqual(path.read_bytes(), value)
        self.assertFalse((self.rime / "lua").exists())
        self.assertFalse((self.rime / "build").exists())

    def test_previous_deployment_finishes_during_quick_theme_switch(self):
        menu = self.rime / "build/default.yaml"
        menu.parent.mkdir(parents=True)
        (self.rime / "finishing-deploy").touch()
        self.command("on")
        user = self.rime / "user.yaml"
        self.assertIn("luna_abcm", user.read_text())
        self.command("off")
        self.assertEqual(menu.read_text(), "schema_list: [{schema: previous}]")
        self.assertEqual(yaml.safe_load(user.read_text())["var"]["last_build_time"], 42)
        self.assertIn("previously_selected_schema: previous", user.read_text())

    def test_existing_rime_retains_layout_and_recovers_position(self):
        self.profile.parent.mkdir(parents=True)
        original = PROFILE + "\n[Groups/0/Items/2]\nName=rime\nLayout=us\n"
        self.profile.write_text(original)
        self.command("on")
        active = self.profile.read_text()
        self.assertEqual(active.count("Name=rime"), 1)
        self.assertLess(active.index("Name=rime"), active.index("Name=pinyin"))
        self.assertIn("DefaultIM=rime", active)
        self.assertIn("Name=rime\nLayout=us", active)
        self.profile.write_text(active + "\n[Groups/1]\nName=Other\nDefault Layout=de\n")
        self.command("off")
        restored = self.profile.read_text()
        self.assertIn("Name=Other", restored)
        self.assertIn("DefaultIM=pinyin", restored)
        self.assertLess(restored.index("Name=pinyin"), restored.index("Name=rime"))

    def test_keep_another_language_and_user_patches(self):
        self.profile.parent.mkdir(parents=True)
        self.profile.write_text(PROFILE.replace("pinyin", "mozc"))
        self.rime.mkdir(parents=True)
        config = self.rime / "default.custom.yaml"
        original = "# keep\npatch:\n  schema_list/@before 0: {schema: other}\n  option: on\n"
        config.write_text(original)
        self.command("on")
        self.assertIn("Name=rime", self.profile.read_text())
        self.assertIn("DefaultIM=mozc", self.profile.read_text())
        self.assertIn("schema_list/@before 0: {schema: other}", config.read_text())
        edit = "  # added\n  menu/page_size: 7\n"
        config.write_text(config.read_text() + edit)
        self.command("off")
        self.assertEqual(config.read_text(), original + edit)
        self.assertEqual(self.profile.read_text(), PROFILE.replace("pinyin", "mozc"))

    def test_settings_round_trip_rejection_and_disable(self):
        self.command("on")
        request = self.command("get")
        schema = request["options"]["schema"]
        schema["abcm"]["keywords"] = "example print"
        schema["menu"]["page_size"] = 8
        schema["translator"]["enable_user_dict"] = False
        schema["punctuator"]["half_shape"]["!"] = {"commit": "!"}
        response = self.command("save", request)
        self.assertEqual(response["options"]["schema"], schema)
        self.command("save", request, fails=True)
        path = self.rime / "luna_abcm.schema.yaml"
        for bad in (0, 11, True):
            response["options"]["schema"]["menu"]["page_size"] = bad
            self.command("save", response, fails=True)
        response = self.command("get")
        response["options"]["schema"]["translator"]["dictionary"] = "missing"
        self.command("save", response, fails=True)
        self.assertEqual(yaml.safe_load(path.read_text()), schema)
        self.assertEqual(yaml.safe_load((self.rime / "build" / path.name).read_text()), schema)
        self.command("off")
        self.command("on")
        self.assertEqual(yaml.safe_load(path.read_text()), schema)
        request = self.command("get")
        request["options"]["enabled"] = False
        self.command("save", request)
        self.command("on")
        self.assertFalse(self.profile.exists())
        self.assertFalse(self.rime.exists())

    def test_keep_edits_and_learning(self):
        self.command("on")
        config = self.rime / "default.custom.yaml"
        config.write_text(config.read_text() + "  menu/page_size: 6\n")
        user = self.rime / "user.yaml"
        user.write_text("var: {previously_selected_schema: new_choice}\n")
        dictionary = self.rime / "luna_pinyin.userdb"
        dictionary.mkdir()
        lua = self.rime / "lua/luna_abcm_processor.lua"
        lua.write_text("-- my edit")
        self.profile.write_text(self.profile.read_text().replace("DefaultIM=rime", "DefaultIM=other")
                                + "\n[Groups/0/Items/2]\nName=other\nLayout=\n")
        self.command("off")
        self.assertEqual(yaml.safe_load(config.read_text()), {"patch": {"menu/page_size": 6}})
        self.assertIn("new_choice", user.read_text())
        self.assertTrue(dictionary.exists())
        self.assertEqual(lua.read_text(), "-- my edit")
        self.assertIn("DefaultIM=other", self.profile.read_text())
        self.assertNotIn("Name=rime", self.profile.read_text())
        self.command("on", fails=True)
        self.assertEqual(lua.read_text(), "-- my edit")

    def test_failed_first_deployment_and_retry(self):
        self.rime.mkdir(parents=True)
        config = self.rime / "default.custom.yaml"
        config.write_text("patch: [broken")
        self.command("on", fails=True)
        self.assertEqual(config.read_text(), "patch: [broken")
        config.unlink()
        request = self.command("get")
        request["options"]["schema"]["translator"]["dictionary"] = "missing"
        (self.home / ".config/omarchy").mkdir(parents=True)
        prefs = self.home / ".config/omarchy/luna-abcm.json"
        prefs.write_text(json.dumps(request["options"]))
        self.command("on", fails=True)
        self.assertFalse((self.state / "luna-abcm.json").exists())
        self.assertFalse(self.profile.exists())
        prefs.unlink()
        self.command("on")
        self.assertIn("DefaultIM=rime", self.profile.read_text())
