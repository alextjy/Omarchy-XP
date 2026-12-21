"""Theme hook retries and user edits in a private desktop configuration."""
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

PLUGIN = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PLUGIN))


class DesktopIntegrationTests(unittest.TestCase):
    def setUp(self):
        self.home = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.enterContext(patch.dict(os.environ, HOME=str(self.home), clear=True))

    def interrupted_sound_activation(self):
        sound = runpy.run_path(str(PLUGIN / "sound.py"))
        switch = sound["switch"]
        settings = Mock()
        self.enterContext(patch.dict(switch.__globals__, preferences=lambda: settings))
        settings.get_user_value.return_value.unpack.return_value = "previous"
        settings.get_string.return_value = "previous"
        settings.set_string.return_value = False
        with self.assertRaises(OSError):
            switch(True)
        settings.set_string.return_value = True
        settings.set_string.reset_mock()
        return switch, settings, sound["theme"]

    def test_sound_retry_applies_and_restores_first_choice(self):
        switch, settings, theme = self.interrupted_sound_activation()
        switch(True)
        settings.set_string.assert_called_once_with("theme-name", theme.name)
        settings.get_string.return_value = theme.name
        settings.get_user_value.return_value.unpack.return_value = theme.name
        switch(False)
        settings.set_string.assert_called_with("theme-name", "previous")
        self.assertFalse(theme.is_symlink())

    def test_sound_retry_preserves_a_new_choice(self):
        switch, settings, theme = self.interrupted_sound_activation()
        settings.get_string.return_value = "personal"
        settings.get_user_value.return_value.unpack.return_value = "personal"
        switch(True)
        switch(False)
        settings.set_string.assert_not_called()
        self.assertFalse(theme.is_symlink())

    def test_sound_user_reset_wins_when_the_effective_default_is_luna(self):
        switch, settings, theme = self.interrupted_sound_activation()
        switch(True)
        settings.set_string.reset_mock()
        settings.get_user_value.return_value = None
        settings.get_string.return_value = theme.name
        switch(False)
        settings.set_string.assert_not_called()
        settings.reset.assert_not_called()
        self.assertFalse(theme.is_symlink())

    def test_sound_cancellation_after_setting_before_commit(self):
        switch, settings, theme = self.interrupted_sound_activation()
        with patch("os.replace", side_effect=OSError("interrupted")), self.assertRaises(OSError):
            switch(True)
        settings.set_string.assert_called_once_with("theme-name", theme.name)
        settings.get_user_value.return_value.unpack.return_value = theme.name
        settings.get_string.return_value = theme.name
        switch(False)
        settings.set_string.assert_called_with("theme-name", "previous")
        self.assertFalse(theme.is_symlink())

    def test_sound_retry_after_link_removal_finishes_cleanup(self):
        switch, settings, theme = self.interrupted_sound_activation()
        settings.get_user_value.return_value.unpack.return_value = "personal"
        with patch.object(Path, "rmdir", side_effect=OSError("interrupted")), self.assertRaises(OSError):
            switch(False)
        self.assertFalse(theme.is_symlink())
        switch(False)
        self.assertFalse(theme.parent.exists())
        settings.set_string.assert_not_called()

    def test_sound_legacy_record_resumes_cleanup_after_keyfile_failure(self):
        sound = runpy.run_path(str(PLUGIN / "sound.py"))
        switch, state, keyfile = sound["switch"], sound["state"], sound["keyfile"]
        settings = Mock()
        self.enterContext(patch.dict(switch.__globals__, preferences=lambda: settings))
        settings.get_user_value.return_value.unpack.return_value = sound["theme"].name
        settings.get_string.return_value = sound["theme"].name
        state.parent.mkdir(parents=True)
        state.write_text(json.dumps(dict(original=None, managed=True, new_keyfile=True,
                                         created=False, parent=False)))
        keyfile.parent.mkdir(parents=True)
        keyfile.write_text("[org/gnome/desktop/sound]\n")
        with patch.object(Path, "unlink", side_effect=OSError("interrupted")), self.assertRaises(OSError):
            switch(False)
        settings.get_user_value.return_value = None
        settings.get_string.return_value = "default"
        switch(False)
        settings.reset.assert_called_once_with("theme-name")
        self.assertFalse(keyfile.exists() or state.exists())

    def icons(self):
        icons = runpy.run_path(str(PLUGIN / "icons.py"))
        selection = icons["selection"]
        selection.parent.mkdir(parents=True)
        selection.write_bytes(b"prior\n")
        render = self.enterContext(patch("subprocess.run"))
        return icons["switch"], selection, render

    def interrupted_icon_selection(self):
        switch, selection, _ = self.icons()
        replace = os.replace

        def interrupt(source, target):
            if target == selection:
                raise OSError("interrupted")
            replace(source, target)

        with patch("os.replace", interrupt), self.assertRaises(OSError):
            switch(True)
        self.assertEqual(selection.read_bytes(), b"prior\n")
        return switch, selection

    def test_icons_interrupted_before_selection_keeps_later_choice(self):
        switch, selection = self.interrupted_icon_selection()
        selection.write_bytes(b"personal\n")
        switch(True)
        self.assertEqual(selection.read_bytes(), b"personal\n")
        switch(False)
        self.assertEqual(selection.read_bytes(), b"personal\n")

    def test_icons_interrupted_before_selection_keeps_manual_original(self):
        switch, selection = self.interrupted_icon_selection()
        selection.write_bytes(b"original\n")
        stamp = selection.stat().st_mtime_ns + 1_000_000_000
        os.utime(selection, ns=(stamp, stamp))
        switch(False)
        self.assertEqual(selection.read_bytes(), b"original\n")

    def test_icons_interrupted_before_selection_retries_without_edits(self):
        switch, selection = self.interrupted_icon_selection()
        switch(True)
        self.assertEqual(selection.read_bytes(), b"original\n")
        switch(False)
        self.assertEqual(selection.read_bytes(), b"prior\n")

    def test_icons_reentry_after_failed_restore_render(self):
        switch, selection, render = self.icons()
        switch(True)
        render.side_effect = subprocess.CalledProcessError(1, "omarchy-theme-set-icons")
        with self.assertRaises(subprocess.CalledProcessError):
            switch(False)
        self.assertEqual(selection.read_bytes(), b"prior\n")
        render.side_effect = None
        selection.write_bytes(b"personal\n")
        switch(True)
        self.assertEqual(selection.read_bytes(), b"original\n")
        switch(False)
        self.assertEqual(selection.read_bytes(), b"personal\n")

    def test_icons_render_retry_respects_manual_reselection(self):
        switch, selection, render = self.icons()
        render.side_effect = subprocess.CalledProcessError(1, "omarchy-theme-set-icons")
        with self.assertRaises(subprocess.CalledProcessError):
            switch(True)
        render.side_effect = None
        switch(True)
        self.assertEqual(render.call_count, 2)
        stamp = selection.stat().st_mtime_ns + 1_000_000_000
        os.utime(selection, ns=(stamp, stamp))
        switch(False)
        self.assertEqual(selection.read_bytes(), b"original\n")

    def test_icons_legacy_render_retry_keeps_manual_reset(self):
        switch, selection, _ = self.icons()
        record = selection.parent.parent / "luna-icons.json"
        record.write_text(json.dumps({"original": b"prior\n".hex(), "applied": 1}))
        switch(True)
        self.assertEqual(selection.read_bytes(), b"prior\n")
        switch(False)
        self.assertFalse(record.exists())

    def test_icons_legacy_selection_without_stamp_restores_distribution_default(self):
        switch, selection, render = self.icons()
        selection.unlink()
        record = selection.parent.parent / "luna-icons.json"
        record.write_text(json.dumps({"original": None}))
        switch(True)
        switch(True)
        self.assertEqual(selection.read_bytes(), b"original\n")
        render.assert_called_once()
        switch(False)
        self.assertFalse(selection.exists() or record.exists())

    def test_icons_late_render_cannot_resurrect_a_cancelled_activation(self):
        switch, selection, render = self.icons()

        def leave_theme(*args, **kwargs):
            render.side_effect = None
            switch(False)

        render.side_effect = leave_theme
        switch(True)
        self.assertEqual(selection.read_bytes(), b"prior\n")
        self.assertFalse((selection.parent.parent / "luna-icons.json").exists())

    def test_icons_late_restore_cannot_discard_a_new_activation(self):
        switch, selection, render = self.icons()
        switch(True)

        def reenter_theme(*args, **kwargs):
            render.side_effect = None
            selection.write_bytes(b"personal\n")
            switch(True)

        render.side_effect = reenter_theme
        switch(False)
        self.assertEqual(selection.read_bytes(), b"original\n")
        switch(False)
        self.assertEqual(selection.read_bytes(), b"personal\n")

    def layout(self, config, mode):
        shell = self.home / "shell.json"
        shell.write_text(json.dumps(config))
        result = subprocess.check_output([sys.executable, "-B", PLUGIN / "layout.py", shell, mode, "HH:mm"])
        return json.loads(result)

    def test_layout_removal_keeps_other_instance_in_original_section(self):
        first = {"id": "third.party", "location": "A"}
        second = {"id": "third.party", "location": "B"}
        config = self.layout({"bar": {"layout": {"left": [first], "right": [second]}}}, "on")
        config["bar"]["layout"]["tray"].remove(first)
        config["dock"]["visibility"] = "always"
        restored = self.layout(config, "off")
        self.assertEqual(restored["bar"]["layout"], {"left": [], "right": [second]})
        self.assertEqual(restored["dock"]["visibility"], "always")

    def test_layout_readding_hidden_widgets_keeps_one_copy(self):
        config = self.layout({"bar": {"layout": {"left": ["omarchy.menu", "omarchy.workspaces"]}}}, "on")
        menu = {"id": "omarchy.menu", "custom": True}
        config["bar"]["layout"]["tray"].extend([menu, "omarchy.workspaces"])
        restored = self.layout(config, "off")
        self.assertEqual(restored, {"bar": {"layout": {"left": [menu, "omarchy.workspaces"]}}})

    def test_layout_new_instance_does_not_displace_existing_widget(self):
        old = {"id": "third.party", "location": "A"}
        new = {"id": "third.party", "location": "B"}
        config = self.layout({"bar": {"layout": {"left": [old]}}}, "on")
        config["bar"]["layout"]["tray"].insert(0, new)
        restored = self.layout(config, "off")
        self.assertEqual(restored["bar"]["layout"], {"left": [old], "tray": [new]})

    def test_layout_same_count_reorder_restores_slots_without_marking_widgets(self):
        first = {"id": "omarchy.spacer", "size": 8}
        second = dict(first, size=24)
        original = {"bar": {"layout": {"left": ["omarchy.menu", first], "centerEnd": [second]}},
                    "dock": {"visibility": "hidden"}}
        config = self.layout(original, "on")
        self.assertEqual(config["bar"]["layout"]["tray"], [first, second])
        self.assertEqual(config[PLUGIN.name]["bar"], original["bar"])
        config["bar"]["layout"]["tray"].reverse()
        self.assertEqual(self.layout(config, "off"), original)

    def test_layout_replacement_and_reordered_edits_with_shared_settings(self):
        a, b, c, d = [
            {"id": "omarchy.indicators", "items": [item], "alwaysShow": False}
            for item in ("NightLight", "Dnd", "StayAwake", "Reminder")
        ]
        config = self.layout({"bar": {"layout": {"left": [a], "center": [b], "right": [c]}}}, "on")
        del b["alwaysShow"]
        c["alwaysShow"] = True
        config["bar"]["layout"]["tray"] = [d, c, b]
        restored = self.layout(config, "off")
        self.assertEqual(restored, {"bar": {"layout": {"left": [], "center": [b], "right": [c], "tray": [d]}}})
        self.assertEqual(self.layout(self.layout(restored, "on"), "off"), restored)

    def test_layout_ambiguous_edits_keep_whole_entries_in_current_sections(self):
        first = {"id": "meter", "source": "a", "label": "one"}
        second = {"id": "meter", "source": "b", "label": "two"}
        config = self.layout({"bar": {"layout": {"left": [first], "right": [second]}}}, "on")
        # The labels and sources point to different originals. The other
        # entries share no identifying setting with either original.
        middle = [dict(first, label="two"), "added", dict(second, label="one")]
        extra = [{"id": "meter", "source": "c"}, {"id": "meter", "source": "d"}]
        config["bar"]["layout"].update(centerBegin=middle, tray=extra)
        restored = self.layout(config, "off")
        self.assertEqual(restored["bar"]["layout"],
                         {"left": [], "right": [], "centerBegin": middle, "tray": extra})
        self.assertEqual(self.layout(restored, "off"), restored)

    def test_layout_identical_instances_have_no_known_survivor_after_edit(self):
        spacer = "omarchy.spacer"
        config = self.layout({"bar": {"layout": {"left": [spacer], "right": [spacer]}}}, "on")
        edited = {"id": spacer, "size": 16}
        config["bar"]["layout"]["tray"] = [edited]
        restored = self.layout(config, "off")
        self.assertEqual(restored["bar"]["layout"], {"left": [], "right": [], "tray": [edited]})

    def test_layout_fixed_widget_edits_follow_the_copy_luna_actually_used(self):
        first = {"id": "omarchy.power", "device": "A", "showPercentage": False}
        second = dict(first, device="B", showPercentage=True)
        config = self.layout({"bar": {"layout": {"left": [first], "right": [second]}}}, "on")
        active = next(item for item in config["bar"]["layout"]["right"] if item["id"] == "omarchy.power")
        self.assertEqual(active, dict(second, showPercentage=False))
        active["color"] = "green"
        restored = self.layout(config, "off")
        self.assertEqual(restored["bar"]["layout"], {"left": [first], "right": [dict(second, color="green")]})

    def test_layout_hidden_widget_readded_with_a_partial_setting(self):
        menu = {"id": "omarchy.menu", "icon": "custom"}
        config = self.layout({"bar": {"layout": {"left": [menu]}}}, "on")
        config["bar"]["layout"]["tray"].append({"id": "omarchy.menu", "color": "blue"})
        self.assertEqual(self.layout(config, "off"), {"bar": {"layout": {"left": [dict(menu, color="blue")]}}})

    def test_layout_pocket_upgrade_keeps_prior_edits_and_new_duplicates(self):
        pocket = {"id": "jrmmhm.pocket", "members": "grouped, grouped"}
        grouped = {"id": "grouped", "label": "hidden"}
        first = {"id": "meter", "device": "A", "units": "KB"}
        second = dict(first, device="B")
        added = dict(first, device="C")
        original = {"layout": {"left": [pocket, grouped, first], "right": [second]}}
        config = {
            PLUGIN.name: {"layoutVersion": 2, "bar": original},
            "bar": {"layout": {"right": [pocket, added, dict(second, units="MB"), first]}},
        }
        active = self.layout(config, "on")
        self.assertEqual(active[PLUGIN.name]["layoutVersion"], 4)
        tray = active["bar"]["layout"]["tray"]
        self.assertEqual(tray, [added, dict(second, units="MB"), first, grouped])
        self.assertEqual(self.layout(active, "on"), active)
        tray.reverse()
        tray[1]["units"] = "GB"
        restored = self.layout(active, "off")
        self.assertEqual(restored["bar"]["layout"], {
            "left": [pocket, grouped, dict(first, units="GB")],
            "right": [dict(second, units="MB"), added],
        })

    def test_layout_exiting_pocket_before_or_after_migration_keeps_user_edits(self):
        pocket = {"id": "jrmmhm.pocket", "members": ["grouped"]}
        meter = {"id": "meter", "units": "KB"}
        edited = dict(meter, units="MB")
        original = {"layout": {"left": ["grouped", meter], "right": [pocket]}}
        dock = {"visibility": "always", "size": 30}
        config = {
            PLUGIN.name: {"layoutVersion": 2, "bar": original, "hadDock": True, "visibility": "hidden"},
            "bar": {"layout": {"right": [pocket, edited, "added"]}},
            "dock": dock,
        }
        expected = {"bar": {"layout": {"left": ["grouped", edited], "right": [pocket, "added"]}},
                    "dock": dock}
        self.assertEqual(self.layout(config, "off"), expected)
        migrated = self.layout(config, "on")
        self.assertEqual(migrated["dock"], dock)
        self.assertEqual(self.layout(migrated, "off"), expected)

    def test_layout_v3_retirement_preserves_the_other_edited_indicator(self):
        stock = {"id": "omarchy.system-update"}
        other = dict(stock, interval=120)
        edited = dict(other, color="green")
        config = {
            PLUGIN.name: {"layoutVersion": 3, "bar": {"layout": {"left": [stock], "right": [other]}},
                          "applied": {"layout": {"tray": [stock, other]}}},
            "bar": {"layout": {"tray": [edited, stock]}},
        }
        active = self.layout(config, "on")
        self.assertEqual(active["bar"]["layout"]["tray"], [edited])
        self.assertEqual(self.layout(active, "off"), {"bar": {"layout": {"left": [stock], "right": [edited]}}})

    def test_layout_v3_retires_the_same_indicator_saved_as_a_string(self):
        stock = "omarchy.system-update"
        original = {"layout": {"centerEnd": [stock]}}
        config = {
            PLUGIN.name: {"layoutVersion": 3, "bar": original, "applied": {"layout": {"tray": [{"id": stock}]}}},
            "bar": {"layout": {"tray": [stock]}},
        }
        active = self.layout(config, "on")
        self.assertEqual(active["bar"]["layout"]["tray"], [])
        self.assertEqual(self.layout(active, "off"), {"bar": original})

    def test_layout_v3_retirement_is_repeatable_with_shared_or_saved_trays(self):
        layout = runpy.run_path(str(PLUGIN / "layout.py"))
        stock = "omarchy.system-update"
        spacer = {"id": "omarchy.spacer", "size": 16}
        original = {"layout": {"left": [stock, spacer], "right": ["other"]}}
        for shared in ("bar", "tray", "neither"):
            with self.subTest(shared=shared):
                tray = [stock, spacer, "other"]
                applied = {"layout": {"tray": tray}}
                current = applied if shared == "bar" else {"layout": {"tray": tray}}
                if shared == "neither":
                    current = json.loads(json.dumps(applied))
                saved = {"layoutVersion": 3, "bar": original, "applied": applied}
                config = {PLUGIN.name: saved, "bar": current}
                for _ in range(2):
                    layout["activate"](config, "HH:mm")
                    self.assertEqual(saved["layoutVersion"], 4)
                    self.assertEqual(config["bar"]["layout"]["tray"], [spacer, "other"])
                    self.assertEqual(saved["applied"]["layout"]["tray"], [spacer, "other"])
                layout["deactivate"](config)
                self.assertEqual(config, {"bar": original})
                layout["activate"](config, "HH:mm")
                layout["deactivate"](config)
                self.assertEqual(config, {"bar": original})

    def test_layout_v3_upgrade_separates_the_snapshot_before_later_edits(self):
        layout = runpy.run_path(str(PLUGIN / "layout.py"))
        original = {"layout": {"center": [{"id": "omarchy.clock", "format": "dddd"}]}}
        active = {"layout": {"right": [{"id": "omarchy.clock", "format": "HH:mm"}]}}
        config = {PLUGIN.name: {"layoutVersion": 3, "bar": original, "applied": active}, "bar": active}
        layout["activate"](config, "HH:mm")
        config["bar"]["layout"]["right"][0]["format"] = "h:mm AP"
        layout["deactivate"](config)
        self.assertEqual(config, {"bar": {"layout": {"center": [{"id": "omarchy.clock", "format": "h:mm AP"}]}}})

    def test_layout_already_migrated_tray_keeps_edits_even_without_new_changes(self):
        first = {"id": "weather", "location": "A", "units": "C"}
        edited = dict(first, units="F")
        added = dict(edited, location="B")
        original = {"layout": {"left": [first]}}
        active = {"layout": {"tray": [added, edited]}}
        config = {PLUGIN.name: {"layoutVersion": 4, "bar": original, "applied": active}, "bar": active}
        self.assertEqual(self.layout(config, "off"), {"bar": {"layout": {"left": [edited], "tray": [added]}}})

    def test_layout_only_keeps_user_settings_of_an_added_clock(self):
        config = self.layout({}, "on")
        self.assertEqual(self.layout(config, "off"), {})
        clock = next(item for item in config["bar"]["layout"]["right"] if item["id"] == "omarchy.clock")
        clock["verticalFormat"] = "hh"
        restored = self.layout(config, "off")
        self.assertEqual(restored["bar"]["layout"], {"right": [{"id": "omarchy.clock", "verticalFormat": "hh"}]})

    def test_layout_snapshot_survives_in_place_edits_and_unrecognized_entries(self):
        layout = runpy.run_path(str(PLUGIN / "layout.py"))
        clock = {"id": "omarchy.clock", "format": "dddd HH:mm", "verticalFormat": "HH"}
        original = {"layout": {"center": [None, clock, {"unrelated": True}]}}
        config = {"bar": original}
        layout["activate"](config, "HH:mm")
        active = config["bar"]["layout"]["right"][-1]
        active["format"] = "h:mm AP"
        self.assertEqual(config[PLUGIN.name]["applied"]["layout"]["right"][-1]["format"], "HH:mm")
        layout["deactivate"](config)
        self.assertEqual(config["bar"]["layout"]["center"],
                         [None, dict(clock, format="h:mm AP"), {"unrelated": True}])

    def test_layout_typed_settings_and_bar_options_survive_rollback(self):
        merge = runpy.run_path(str(PLUGIN / "layout.py"))["merge_edits"]
        taskbar = {"id": PLUGIN.name, "taskbar": True}
        tray = {"id": PLUGIN.name, "tray": True}
        old = {"id": "meter", "scale": 1}
        staged = {"position": "bottom", "background": "opaque",
                  "layout": {"left": [taskbar], "right": [tray], "tray": [old]}}
        current = {"position": "left", "layout": {
            "left": [tray], "right": [dict(taskbar, custom=True)], "tray": [dict(old, scale=True)],
        }}
        restored = merge(staged, staged, current)
        self.assertIs(restored["layout"]["tray"][0]["scale"], True)
        self.assertEqual(restored, {"position": "left", "layout": {
            "left": [dict(taskbar, custom=True)], "right": [tray], "tray": [dict(old, scale=True)],
        }})
        self.assertEqual(staged["layout"]["left"], [taskbar])

    def test_layout_pocket_member_retains_its_slot_when_previously_staged(self):
        grouped = {"id": "grouped", "label": "hidden"}
        pocket = {"id": "jrmmhm.pocket", "members": ["grouped"]}
        original = {"layout": {"centerEnd": [grouped], "right": [pocket]}}
        config = {
            PLUGIN.name: {"layoutVersion": 2, "bar": original, "applied": original},
            "bar": {"layout": {"right": [pocket]}},
        }
        active = self.layout(config, "on")
        self.assertEqual(active["bar"]["layout"]["tray"], [grouped])
        self.assertEqual(self.layout(active, "off"), {"bar": original})
