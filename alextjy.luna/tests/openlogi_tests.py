"""Exercise the settings panel with OpenLogi JSON replies and no hardware."""
import json
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import openlogi


MOUSE = dict(id="slot 3 on receiver test", name="MX", kind="mouse", online=True)
KEYBOARD = dict(id="direct 046d:b020", name="Keys", kind="keyboard", online=True,
                capabilities=dict(fn_lock=True, report_rate=False))


def success(**data):
    reply = dict(schema_version=1, ok=True, data=data)
    return subprocess.CompletedProcess([], 0, json.dumps(reply))


def failure(code, **detail):
    reply = dict(schema_version=1, ok=False, error=dict(code=code, **detail))
    return subprocess.CompletedProcess([], 1, json.dumps(reply))


def inventory(*rows):
    return success(inventory="ready", devices=rows)


def mouse(dpi=800, rate=500, mode="ratchet", threshold=16):
    device = MOUSE["id"]
    return [
        success(device=device, current=dpi, supported=[1800, 400, 800, 800]),
        success(device=device, mode=mode, auto_disengage=threshold),
        success(device=device, current=rate, supported=[500, 1000]),
    ]


def edit(**changes):
    before = {"dpi": 800, "report-rate": 500, "wheel": "auto", "threshold": 16}
    return dict(MOUSE, before=before, draft=before | changes)


class OpenLogiTests(unittest.TestCase):
    def setUp(self):
        self.cli = self.enterContext(patch("openlogi.subprocess.run"))

    def writes(self):
        return [call.args[0] for call in self.cli.call_args_list if "--save" in call.args[0]]

    def test_service_start_requires_an_explicit_action(self):
        self.cli.side_effect = [FileNotFoundError(), failure("agent_unavailable"), None]
        with self.assertRaisesRegex(openlogi.DeviceError, "missing"):
            openlogi.panel({})
        with self.assertRaisesRegex(openlogi.DeviceError, "stopped"):
            openlogi.panel({})
        self.assertEqual(openlogi.panel({"start": True}), {"warning": "scanning"})
        self.assertEqual(self.cli.call_args.args[0], ["systemctl", "--user", "start", "openlogi-agent.service"])

    def test_desktop_waits_for_host_agent_even_before_inventory_is_ready(self):
        self.cli.side_effect = [failure("agent_unavailable"), success(inventory="scanning")]
        with patch("openlogi.shutil.which", return_value="/usr/bin/tool"):
            with self.assertRaisesRegex(openlogi.DeviceError, "stopped"):
                openlogi.panel({"desktop": True})
            self.assertEqual(openlogi.panel({"desktop": True}), {"ready": True})
        for call in self.cli.call_args_list:
            self.assertEqual(call.args[0], ["openlogi", "api", "status"])

    def test_missing_desktop_dependencies_do_not_disable_quick_settings(self):
        self.cli.side_effect = [success(), success(), inventory()]
        with patch("openlogi.shutil.which", side_effect=[None, "/usr/bin/openlogi-desktop", None]):
            with self.assertRaisesRegex(openlogi.DeviceError, "missingDesktop"):
                openlogi.panel({"desktop": True})
            with self.assertRaisesRegex(openlogi.DeviceError, "missingDisplay"):
                openlogi.panel({"desktop": True})
            self.assertEqual(openlogi.panel({})["devices"], [])

    def test_offline_duplicate_and_missing_routes(self):
        offline = dict(MOUSE, online=False)
        self.cli.side_effect = [inventory(), inventory(offline), inventory(MOUSE, offline),
                                inventory(dict(MOUSE, id="replacement"))]
        self.assertEqual(openlogi.panel({})["devices"], [])
        self.assertEqual(openlogi.panel(edit(dpi=400))["devices"][0]["problem"], "offline")
        self.assertEqual(openlogi.panel(edit(dpi=400))["devices"][0]["problem"], "ambiguous")
        with self.assertRaisesRegex(openlogi.DeviceError, "offline"):
            openlogi.panel(edit(dpi=400))
        self.assertEqual(self.cli.call_count, 4)
        self.assertEqual(self.writes(), [])

    def test_hide_unsupported_features_and_single_choices(self):
        self.cli.side_effect = [
            inventory(MOUSE), mouse()[0], failure("unsupported_feature"),
            success(device=MOUSE["id"], current=125, supported=[125]),
        ]
        state = openlogi.panel({})
        self.assertEqual(state["values"], {"dpi": 800})
        self.assertEqual(state["choices"], {"dpi": [400, 800, 1800]})
        self.assertEqual(state["warning"], "")

    def test_only_changed_setting_is_saved_to_the_exact_route(self):
        self.cli.side_effect = [
            inventory(dict(MOUSE, id="other"), MOUSE), *mouse(rate=1000),
            success(device=MOUSE["id"], persistence="saved"), *mouse(dpi=1800, rate=1000),
        ]
        state = openlogi.panel(edit(dpi=1800))
        self.assertTrue(state["saved"])
        self.assertEqual(state["selected"], 1)
        self.assertEqual(state["values"]["report-rate"], 1000)
        self.assertEqual(self.writes(), [
            ["openlogi", "api", "dpi", "--device", MOUSE["id"], "--set", "1800", "--save"],
        ])

    def test_conflict_aborts_all_changes_before_writing(self):
        for request, current in [
            (edit(dpi=900), mouse()),
            (edit(dpi=400, threshold=20), mouse(threshold=12)),
            (dict(edit(dpi=400), name="replaced"), mouse()),
        ]:
            self.cli.side_effect = [inventory(MOUSE), *current]
            self.assertEqual(openlogi.panel(request)["warning"], "conflict")
        self.assertEqual(self.writes(), [])

    def test_partial_save_reads_actual_settings_without_retry(self):
        self.cli.side_effect = [
            inventory(MOUSE), *mouse(), success(device=MOUSE["id"], persistence="saved"),
            failure("timeout"), *mouse(dpi=400),
        ]
        state = openlogi.panel(edit(dpi=400, threshold=20, **{"report-rate": 1000}))
        self.assertEqual([cmd[2] for cmd in self.writes()], ["dpi", "report-rate"])
        self.assertTrue(state["partial"])
        self.assertEqual(state["warning"], "failed")
        self.assertNotIn("saved", state)
        self.assertEqual(state["values"], edit(dpi=400)["draft"])

    def test_readback_conflict_reports_only_confirmed_partial_changes(self):
        saved = success(device=MOUSE["id"], persistence="saved")
        self.cli.side_effect = [
            inventory(MOUSE), *mouse(), saved, saved, *mouse(dpi=400),
            inventory(MOUSE), *mouse(), saved, *mouse(),
        ]
        state = openlogi.panel(edit(dpi=400, **{"report-rate": 1000}))
        self.assertEqual(state["warning"], "conflict")
        self.assertTrue(state.get("partial"))
        self.assertNotIn("saved", state)
        self.assertEqual(state["values"], edit(dpi=400)["draft"])

        # The wheel stayed in auto mode. Only its threshold was edited.
        state = openlogi.panel(edit(threshold=20))
        self.assertEqual(state["warning"], "conflict")
        self.assertFalse(state.get("partial"))
        self.assertEqual([args[2] for args in self.writes()], ["dpi", "report-rate", "smartshift"])

    def test_disconnect_during_readback_clears_stale_controls(self):
        self.cli.side_effect = [
            inventory(MOUSE), *mouse(), success(device=MOUSE["id"], persistence="saved"),
            failure("device_offline"),
        ]
        state = openlogi.panel(edit(dpi=400))
        self.assertEqual(state["warning"], "offline")
        self.assertEqual(state["devices"][0]["problem"], "offline")
        self.assertEqual(state["values"], {})
        self.assertNotIn("saved", state)
        self.assertEqual(len(self.writes()), 1)

    def test_hardware_change_and_persistence_are_independent(self):
        for error, warning in [
            (failure("config_conflict", persistence="not_saved"), "unsaved"),
            (failure("config_reload_failed", persistence="saved"), "reload"),
            (success(device=MOUSE["id"], persistence="saved"), "conflict"),
        ]:
            self.cli.side_effect = [inventory(MOUSE), *mouse(), error, *mouse(dpi=1800)]
            state = openlogi.panel(edit(dpi=400))
            self.assertEqual(state["warning"], warning)
            self.assertEqual(state["values"]["dpi"], 1800)
            self.assertNotIn("saved", state)

    def test_wheel_modes(self):
        for draft, mode, threshold, args in [
            (edit(wheel="fixed"), "ratchet", 255, ["--auto-disengage", "255"]),
            (edit(wheel="free", threshold=30), "free", 16, []),
            (edit(threshold=24), "ratchet", 24, ["--auto-disengage", "24"]),
        ]:
            self.cli.side_effect = [
                inventory(MOUSE), *mouse(), success(device=MOUSE["id"], persistence="saved"),
                *mouse(mode=mode, threshold=threshold),
            ]
            state = openlogi.panel(draft)
            self.assertTrue(state["saved"])
            self.assertEqual(state["values"]["wheel"], draft["draft"]["wheel"])
            self.assertEqual(self.writes()[-1][5:], ["--mode", mode, *args, "--save"])

    def test_keyboard_queries_only_supported_controls(self):
        route = KEYBOARD["id"]
        self.cli.side_effect = [
            inventory(KEYBOARD), success(device=route, fn_lock=False),
            success(device=route, persistence="saved"), success(device=route, fn_lock=True),
        ]
        state = openlogi.panel(dict(KEYBOARD, before={"fn": False}, draft={"fn": True}))
        self.assertTrue(state["saved"])
        self.assertEqual(state["values"], {"fn": True})
        self.assertEqual(self.writes(), [["openlogi", "api", "fn-lock", "--device", route, "--set", "on", "--save"]])


if __name__ == "__main__":
    unittest.main()
