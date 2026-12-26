"""Fontconfig matching and ClassicUI upgrades in a private user directory."""
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

PLUGIN = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PLUGIN))


class FontTests(unittest.TestCase):
    def setUp(self):
        root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.language = root / "language"
        self.enterContext(patch.dict(os.environ, HOME=str(root), XDG_CONFIG_HOME=str(root / "config"),
                                     XDG_DATA_HOME=str(root / "data"), OMARCHY_LANGUAGE_FILE=str(self.language)))

    @unittest.skipUnless(shutil.which("fc-pattern"), "requires Fontconfig")
    def test_app_fonts_follow_shell_order_and_preserve_monospace(self):
        def match(family, code, config):
            return subprocess.check_output(
                ["fc-pattern", "-c", "-f", "%{family}", f":family={family}:lang={code}"],
                env=dict(os.environ, FONTCONFIG_FILE=str(config)), text=True).split(",")

        styles = json.loads((PLUGIN.parent / "k1/fonts/families.json").read_text())
        config = PLUGIN.parent / "k1/fonts/fonts.conf"
        for code in ("en", "zh-CN", "zh-TW", "ar", "ur", "bn", "hi"):
            with self.subTest(code=code):
                expected = styles["default"][:1] + styles.get(code, []) + styles["default"][1:]
                self.assertEqual(match("sans-serif", code, config)[:len(expected)], expected)
                self.assertEqual(match("monospace", code, config),
                                 match("monospace", code, "/etc/fonts/fonts.conf"))

        for role in ("code", "reading"):
            expected = styles[role]
            self.assertEqual(match(expected[0], "en", config)[:len(expected)], expected)

        for code, region in (("zh-CN", "SC"), ("zh-TW", "TC"), ("zh-HK", "TC")):
            with self.subTest(code=code):
                self.assertEqual(match("Noto Serif", code, config)[:2], ["Noto Serif", "Noto Serif CJK " + region])

    def test_classicui_upgrade_preserves_edits_and_first_backup(self):
        abc = runpy.run_path(str(PLUGIN / "abc.py"))
        switch, config, state = abc["switch"], abc["config"], abc["state"]
        config.parent.mkdir(parents=True)
        original = 'Font="Original 12"\r\nMenuFont="Menu 9"\r\n[Other]\r\nFont=Other\r\n'
        config.write_bytes(original.encode())
        self.enterContext(patch("subprocess.run"))
        self.language.write_text("zh-CN")
        switch(True)
        current = config.read_bytes().decode()
        self.assertIn("Inter", current)
        self.assertIn("Noto Sans CJK SC", current)
        menu = next(line for line in current.splitlines() if line.startswith("MenuFont="))
        config.write_bytes(current.replace(menu, "MenuFont=Custom").encode())
        self.language.write_text("zh-TW")
        switch(True)
        updated = config.read_bytes()
        self.assertIn(b"Noto Sans CJK TC", updated)
        self.assertIn(b"MenuFont=Custom", updated)
        self.assertEqual(json.loads(state.read_text())["original"], original)
        switch(True)
        self.assertEqual(config.read_bytes(), updated)
        switch(False)
        self.assertEqual(config.read_bytes(), original.replace('"Menu 9"', 'Custom').encode())
        self.assertFalse(state.exists())

    def test_classicui_recovery_after_font_replacement(self):
        abc = runpy.run_path(str(PLUGIN / "abc.py"))
        switch, config, state = abc["switch"], abc["config"], abc["state"]
        # Model an Fcitx5 user with no existing ClassicUI configuration.
        (abc["data"] / "fcitx5").mkdir(parents=True)
        self.enterContext(patch("subprocess.run"))
        switch(True)
        self.assertTrue(config.is_file())
        self.language.write_text("zh-TW")
        replace = os.replace

        def interrupt(source, target):
            replace(source, target)
            if target == config:
                raise OSError("interrupted")

        with patch("os.replace", interrupt), self.assertRaises(OSError):
            switch(True)
        self.assertIn("Noto Sans CJK TC", config.read_text())
        switch(False)
        self.assertFalse(config.exists())
        self.assertFalse(state.exists())

    def test_classicui_tracks_kit_roles_and_restores_without_assets(self):
        abc = runpy.run_path(str(PLUGIN / "abc.py"))
        switch, config = abc["switch"], abc["config"]
        source = self.language.parent / "plugin/fcitx5"
        kit = source.parent / "k1"
        source.mkdir(parents=True)
        (kit / "fonts").mkdir(parents=True)
        shutil.copy(PLUGIN.parent / "k1/fonts/families.json", kit / "fonts")
        self.enterContext(patch.dict(switch.__globals__, source=source))
        self.enterContext(patch("subprocess.run"))
        config.parent.mkdir(parents=True)
        config.write_text("TrayTextColor=original\n")
        tokens = json.loads((PLUGIN.parent / "k1/tokens.json").read_text())
        (kit / "tokens.json").write_text(json.dumps(tokens))
        switch(True)
        edited = config.read_text().replace("TrayOutlineColor=" + tokens["colors"]["frameBlue"],
                                            "TrayOutlineColor=custom")
        config.write_text(edited)
        tokens["colors"].update(paper="#f0f0f0", frameBlue="#000088")
        tokens["typography"].update(body=16, caption=12)
        (kit / "tokens.json").write_text(json.dumps(tokens))
        switch(True)
        style = abc["fields"](config.read_text())[1]
        self.assertEqual(style["TrayTextColor"][1], "#f0f0f0")
        self.assertEqual(style["TrayOutlineColor"][1], "custom")
        self.assertTrue(style["Font"][1].endswith(' 12"'))
        self.assertTrue(style["TrayFont"][1].endswith(' Bold 9"'))
        shutil.rmtree(kit)
        switch(False)
        self.assertEqual(config.read_text(), "TrayOutlineColor=custom\nTrayTextColor=original\n")

    def test_classicui_appended_settings_remain_separate(self):
        abc = runpy.run_path(str(PLUGIN / "abc.py"))
        switch, config = abc["switch"], abc["config"]
        config.parent.mkdir(parents=True)
        config.write_bytes(b"Theme=previous")
        self.enterContext(patch("subprocess.run"))
        switch(True)
        config.write_bytes(config.read_bytes() + b"WheelForPaging=False\n")
        switch(False)
        self.assertEqual(config.read_bytes(), b"Theme=previous\nWheelForPaging=False\n")

    def test_classicui_pending_activation_respects_new_empty_file(self):
        abc = runpy.run_path(str(PLUGIN / "abc.py"))
        switch, config = abc["switch"], abc["config"]
        (abc["data"] / "fcitx5").mkdir(parents=True)
        self.enterContext(patch("subprocess.run"))
        replace = os.replace

        def interrupt(source, target):
            if target == config:
                raise OSError("interrupted")
            replace(source, target)

        with patch("os.replace", interrupt), self.assertRaises(OSError):
            switch(True)
        config.touch()
        switch(True)
        self.assertEqual(config.read_bytes(), b"")
        switch(False)
        self.assertEqual(config.read_bytes(), b"")

    def test_classicui_restore_skips_replaced_parent(self):
        abc = runpy.run_path(str(PLUGIN / "abc.py"))
        switch, config = abc["switch"], abc["config"]
        config.parent.mkdir(parents=True)
        config.write_text("Theme=previous\n")
        self.enterContext(patch("subprocess.run"))
        switch(True)
        personal = config.parent.with_name("personal")
        personal.mkdir()
        edited = "# Personal\n" + config.read_text()
        (personal / config.name).write_text(edited)
        config.parent.rename(config.parent.with_name("original"))
        config.parent.symlink_to(personal)
        switch(True)
        switch(False)
        self.assertEqual(config.read_text(), edited)
        self.assertFalse(abc["state"].exists() or abc["theme"].is_symlink())

    def test_classicui_retry_and_manual_reset_to_original(self):
        abc = runpy.run_path(str(PLUGIN / "abc.py"))
        switch, config = abc["switch"], abc["config"]
        config.parent.mkdir(parents=True)
        original = b"Theme=previous\n"
        config.write_bytes(original)
        self.enterContext(patch("subprocess.run"))
        replace = os.replace

        def interrupt(source, target):
            if target == config:
                raise OSError("interrupted")
            replace(source, target)

        with patch("os.replace", interrupt), self.assertRaises(OSError):
            switch(True)
        self.assertEqual(config.read_bytes(), original)
        switch(True)
        self.assertIn(b"Theme=alextjy-luna-abc", config.read_bytes())
        config.write_bytes(original)
        switch(True)
        self.assertEqual(config.read_bytes(), original)
        switch(False)
        self.assertEqual(config.read_bytes(), original)
        self.assertFalse(abc["state"].exists())
