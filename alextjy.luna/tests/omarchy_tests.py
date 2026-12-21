"""Exercise the settings helper without an Omarchy session."""
import fcntl
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

PLUGIN = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PLUGIN))
import omarchy_control as control


class ClockTests(unittest.TestCase):
    def test_clock_with_no_inline_formats_uses_widget_defaults(self):
        def lookup(route, **options):
            if route == "bar get omarchy.clock id":
                return "omarchy.clock"
            raise control.Problem("failed")

        with patch.object(control, "cli", side_effect=lookup):
            for key, expected in (("clock", "dddd HH:mm"), ("verticalClock", "HH\n—\nmm")):
                with self.subTest(key=key):
                    self.assertEqual(control.read_setting(key)["current"], expected)

    def test_custom_clock_format_preserves_spaces_and_empty_lines(self):
        with patch.object(control.subprocess, "run") as run:
            run.return_value.returncode = 0
            for key, custom in (("clock", "  HH:mm "), ("verticalClock", "\nHH\nmm\n")):
                with self.subTest(key=key):
                    run.return_value.stdout = (custom + "\n").encode()
                    state = control.read_setting(key)
                    self.assertEqual(state["current"], custom)
                    self.assertIn(custom, state["choices"])


class SettingsTests(unittest.TestCase):
    def setUp(self):
        self.run = self.enterContext(patch.object(control, "run"))
        self.enterContext(patch("shutil.which", return_value="/bin/omarchy"))

    def commands(self):
        return [call.args[0] for call in self.run.call_args_list]

    def test_read_probes_use_only_status_commands(self):
        states = {
            ("toggle", "idle", "status"): '{"enabled":true}',
            ("toggle", "nightlight", "--status"): '{"enabled":false}',
            ("display", "text", "size"): "text size: 12 (default) px\ngtk text-scaling-factor: 1",
            ("powerprofiles", "list", "--active-state"): "balanced\t1\npower-saver\t0",
            ("shell", "notifications", "isDnd"): "on",
        }

        def read(command, **options):
            if options.get("predicate"):
                return command[-1] == "screensaver-off"
            return states.get(tuple(command[1:]), "")

        self.run.side_effect = read
        values = control.handle({"page": "settings"})["data"]
        self.assertEqual(values["idle"]["current"], "stay-awake")
        self.assertEqual(values["nightlight"]["current"], "off")
        self.assertEqual(values["screensaver"]["current"], "off")
        self.assertEqual(values["gaps"]["current"], "on")
        self.assertEqual(values["singleWindow"]["current"], "off")
        self.assertEqual(values["dnd"]["current"], "on")
        self.assertEqual(values["textSize"]["current"], "reset")
        self.assertEqual(set(values["profile"]["choices"]), {"power-saver", "balanced"})
        self.assertIsNone(values["charge"])
        for args in self.commands():
            self.assertNotIn("set", args)
            if args[1] == "toggle":
                self.assertIn(args[2], ("idle", "nightlight", "enabled"))

    def test_system_sleep_policy_and_mixed_charge_limits(self):
        self.run.return_value = True
        with self.assertRaisesRegex(control.Problem, "unavailable"):
            control.read_setting("suspend")
        self.assertEqual(self.commands(), [["omarchy", "sleep", "disabled"]])
        self.run.side_effect = ["mixed", "", "off"]
        result = control.set_value(dict(key="charge", before="mixed", value="off"))
        self.assertEqual(result["value"]["current"], "off")
        self.assertNotIn("mixed", result["value"]["choices"])

    def test_vertical_clock_uses_the_shell_default_only_with_a_clock(self):
        self.run.side_effect = [control.Problem("failed"), "omarchy.clock", "", "HH\nmm"]
        result = control.set_value(dict(key="verticalClock", before="HH\n—\nmm", value="HH\nmm"))
        self.assertEqual(result["value"]["current"], "HH\nmm")
        self.assertEqual(self.commands()[-2], ["omarchy", "bar", "set", "omarchy.clock", "verticalFormat", "HH\nmm"])
        self.run.side_effect = [control.Problem("failed"), control.Problem("failed")]
        with self.assertRaises(control.Problem):
            control.read_setting("verticalClock")
        self.run.side_effect = ["HH\nmm\nss"]
        self.assertIn("HH\nmm\nss", control.read_setting("verticalClock")["choices"])

    def test_confirmed_write_and_readback(self):
        request = dict(page="settings", action="set", key="barPosition", before="bottom", value="top")
        self.run.return_value = "bottom"
        with self.assertRaisesRegex(control.Problem, "invalid"):
            control.handle(request)
        request["confirmed"] = True
        self.run.return_value = "left"
        self.assertEqual(control.handle(request)["error"], "conflict")
        self.assertTrue(all(args == ["omarchy", "bar", "position"] for args in self.commands()))
        self.run.side_effect = ["bottom", "", "top"]
        result = control.handle(request)
        self.assertEqual(result["value"]["current"], "top")
        self.assertEqual(self.commands()[-2], ["omarchy", "bar", "position", "top"])

    def test_inverted_flag_and_failed_toggle_never_retry_a_write(self):
        self.run.side_effect = [True, "", False]
        result = control.set_value(dict(key="gaps", before="off", value="on"))
        self.assertEqual(result["value"]["current"], "on")
        self.assertEqual(self.commands()[1], ["omarchy", "hyprland", "toggle", "window-no-gaps", "off"])
        self.run.side_effect = [False, control.Problem("timeout"), True]
        result = control.set_value(dict(key="screensaver", before="on", value="off"))
        self.assertEqual(result["error"], "timeout")
        self.assertEqual(result["value"]["current"], "off")
        self.assertEqual(self.commands().count(["omarchy", "toggle", "screensaver"]), 1)

    def test_only_known_values_and_menu_routes_are_accepted(self):
        self.run.return_value = "opaque"
        with self.assertRaisesRegex(control.Problem, "invalid"):
            control.set_value(dict(key="barBackground", before="opaque", value="--help"))
        with self.assertRaisesRegex(control.Problem, "invalid"):
            control.handle(dict(page="settings", action="menu", route="system.shutdown"))
        self.assertEqual(self.commands(), [["omarchy", "bar", "background"]])
        self.run.return_value = "unknown"
        with self.assertRaisesRegex(control.Problem, "menuFailed"):
            control.handle(dict(page="settings", action="menu", route="setup.region"))

    def test_overlapping_writes_stop_before_dispatch(self):
        with open(control.__file__, "rb") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            with self.assertRaisesRegex(control.Problem, "busy"):
                control.handle(dict(page="plugins", action="remove", confirmed=True))
        self.run.assert_not_called()

    def test_dynamic_keys_have_translations(self):
        for language in ("en", "zh-CN", "zh-TW"):
            labels = json.loads((PLUGIN / "i18n" / (language + ".json")).read_text())
            for name, setting in control.SETTINGS.items():
                self.assertIn("omarchy." + name, labels)
                if setting.confirm:
                    self.assertIn("omarchy." + setting.confirm, labels)
                if name in ("clock", "verticalClock"):
                    continue
                for value in setting.choices:
                    if not value.isdigit():
                        self.assertIn(f"omarchy.value.{value}", labels)
            self.assertIn("omarchy.value.mixed", labels)
            for route in control.MENUS:
                self.assertIn("omarchy.menu." + route, labels)
            for source in ("builtin", "local", "external", "git", "link"):
                self.assertIn("omarchy.source." + source, labels)
            for action in ("enable", "disable", "add", "update"):
                self.assertIn("omarchy.confirm." + action, labels)


class PluginTests(unittest.TestCase):
    def setUp(self):
        home = self.enterContext(tempfile.TemporaryDirectory())
        self.enterContext(patch.dict(os.environ, HOME=home))
        self.item = dict(id="test.clock", name="Clock", firstParty=False, enabled=True)
        self.path = control.plugin_directory(self.item["id"])
        self.path.mkdir(parents=True)
        self.manifest = self.path / "manifest.json"
        self.manifest.write_text(json.dumps(self.item))
        self.cli = self.enterContext(patch.object(control, "cli"))
        self.enterContext(patch("time.sleep"))

    def request(self, action):
        row = control.plugin_row(self.item)
        return dict(action=action, id=row["id"], token=row["token"], confirmed=True)

    def test_protected_ids_and_capabilities(self):
        for plugin_id in control.PROTECTED:
            self.assertEqual(control.plugin_row(dict(self.item, id=plugin_id))["actions"], [])
        for plugin_id in ("../clock", "foo..bar", "--all", "bad;name", "a/b"):
            with self.assertRaises(control.Problem):
                control.plugin_row(dict(self.item, id=plugin_id))
        self.assertEqual(control.plugin_row(dict(self.item, firstParty=True))["actions"], ["disable"])
        self.assertEqual(control.plugin_row(dict(self.item, kinds=["bar"], canDisable=False))["actions"], [])
        self.assertEqual(control.plugin_row(self.item)["actions"], ["disable", "remove"])

    def test_confirmation_and_identity_are_required(self):
        request = self.request("remove")
        with self.assertRaisesRegex(control.Problem, "invalid"):
            control.manage_plugin(dict(request, confirmed=False))
        self.cli.assert_not_called()
        (self.path / ".git").mkdir()
        self.cli.return_value = json.dumps([self.item])
        self.assertEqual(control.manage_plugin(request)["error"], "conflict")
        self.assertTrue(all(call.args == ("plugin list", "--json") for call in self.cli.call_args_list))

    def test_replaced_git_origin_invalidates_pending_confirmation(self):
        config = self.path / ".git" / "config"
        config.parent.mkdir()
        config.write_text('[remote "origin"]\nurl = https://example.org/first/clock.git\n')
        requests = [self.request(action) for action in ("update", "remove")]
        replacement = config.with_suffix(".lock")
        replacement.write_text('[remote "origin"]\nurl = https://example.org/second/clock.git\n')
        replacement.replace(config)
        self.cli.return_value = json.dumps([self.item])
        with patch.object(control, "run", return_value=""):
            for request in requests:
                with self.subTest(action=request["action"]):
                    self.assertEqual(control.manage_plugin(request).get("error"), "conflict")
        self.assertTrue(all(call.args[0] == "plugin list" for call in self.cli.call_args_list))

    def test_dirty_worktree_is_preserved(self):
        (self.path / ".git").mkdir()
        self.cli.return_value = json.dumps([self.item])
        with patch.object(control, "run", return_value=" M manifest.json"):
            for action in ("update", "remove"):
                self.assertEqual(control.manage_plugin(self.request(action))["error"], "dirty")
        self.assertTrue(all(call.args[0] == "plugin list" for call in self.cli.call_args_list))

    def test_update_and_delayed_removal(self):
        (self.path / ".git").mkdir()
        listing = json.dumps([self.item])
        self.cli.side_effect = [listing, "", listing, listing, "", listing, "[]"]
        with patch.object(control, "run", return_value=""):
            self.assertNotIn("error", control.manage_plugin(self.request("update")))
            self.assertEqual(control.manage_plugin(self.request("remove")), {"data": []})
        writes = [call.args for call in self.cli.call_args_list if call.args[0] != "plugin list"]
        self.assertEqual(writes, [("plugin update", "test.clock", "--yes"),
                                  ("plugin remove", "test.clock", "--yes")])

    def test_unconfirmed_result_and_stale_enabled_state(self):
        self.cli.return_value = json.dumps([self.item])
        self.assertEqual(control.manage_plugin(self.request("disable"))["error"], "verify")
        self.cli.return_value = json.dumps([dict(self.item, enabled=False)])
        self.assertEqual(control.manage_plugin(self.request("disable"))["error"], "conflict")
        writes = [call.args for call in self.cli.call_args_list if call.args[0] != "plugin list"]
        self.assertEqual(writes, [("plugin disable", "test.clock")])

    def test_install_passes_one_https_argument_and_keeps_plugin_disabled(self):
        for url in ("--enable", "file:///tmp/test", "https://host/user/repo?token=secret", "https://x/a b"):
            with self.assertRaisesRegex(control.Problem, "badUrl"):
                control.change_plugin(dict(action="add", url=url), [])
        self.cli.assert_not_called()
        url = "https://example.org/user/plugin.git"
        (self.path / ".git").mkdir()
        other = dict(self.item, id="other.plugin", firstParty=True)
        self.cli.side_effect = ["[]", json.dumps([other]), json.dumps([other, dict(self.item, enabled=False)])]
        with patch.object(control, "run", side_effect=["", url]) as run:
            result = control.manage_plugin(dict(action="add", url=url, confirmed=True))
        self.assertEqual(run.call_args_list[0].args[0], ["omarchy", "plugin", "add", url, "--yes"])
        self.assertEqual(result["added"], self.item["id"])

    def test_unrelated_repository_cannot_confirm_an_install(self):
        (self.path / ".git").mkdir()
        unrelated = json.dumps([dict(self.item, enabled=False)])
        self.cli.side_effect = ["[]"] + [unrelated] * 4
        with patch.object(control, "run", return_value="https://example.org/other/plugin.git"):
            result = control.manage_plugin(dict(action="add", url="https://example.org/user/plugin.git", confirmed=True))
        self.assertEqual(result["error"], "verify")

    def test_rescan_continues_past_unrelated_checkout_without_origin(self):
        url = "https://example.org/user/plugin.git"
        (self.path / ".git").mkdir()
        other = dict(self.item, id="other.plugin", enabled=False)
        other_path = control.plugin_directory(other["id"])
        (other_path / ".git").mkdir(parents=True)
        (other_path / "manifest.json").write_text(json.dumps(other))
        self.cli.side_effect = ["[]", json.dumps([other]), json.dumps([dict(self.item, enabled=False)])]
        with patch.object(control, "run", side_effect=["", control.Problem("verify"), url]) as run:
            result = control.manage_plugin(dict(action="add", url=url, confirmed=True))
        self.assertEqual(result["added"], self.item["id"])
        self.assertEqual(sum(call.args[0][0] == "omarchy" for call in run.call_args_list), 1)
