"""Exercise both transports with no display, and with disposable compositor endpoints."""
import argparse
from contextlib import chdir
import fcntl
import json
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time
import unittest
from unittest.mock import patch

from luna_installer import digest
from luna_installer.control import call
from luna_installer.control.catalog import OPERATIONS, SCOPES
from luna_installer.control.cli import parse, register
from luna_installer.control.common import ControlError
from luna_installer.control.network import public, mihomo, tailscale
from luna_installer.control.server import available
from luna_installer.desktop import Desktop
from luna_installer.journal import Journal


ROOT = Path(__file__).resolve().parents[1]


class ControlTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.home = Path(scratch.name)
        self.desktop = Desktop(ROOT, self.home)
        self.env = {"HOME": str(self.home), "XDG_RUNTIME_DIR": str(self.home),
                    "TMPDIR": str(self.home), "PATH": f"{self.home}:/usr/bin",
                    "QT_QPA_PLATFORM": "no-display", "LANG": "C.UTF-8"}
        self.settings = self.home / ".config/omarchy/luna-settings.json"

    def cli(self, *args, data="", code=0):
        proc = subprocess.run([ROOT / "luna", *args], env=self.env, capture_output=True, text=True,
                              input=data, timeout=20)
        self.assertEqual(proc.returncode, code, (args, proc.stdout[:400], proc.stderr[:400]))
        return json.loads(proc.stdout)

    def mcp(self, scopes, calls, *, modern=False):
        params = {"protocolVersion": "2025-11-25"}
        requests = [("server/discover", {})] if modern else [("initialize", params)]
        meta = {"io.modelcontextprotocol/protocolVersion": "2026-07-28"} if modern else {}
        requests.append(("tools/list", {"_meta": meta}))
        for name, arguments in calls:
            requests.append(("tools/call", {"name": name, "arguments": arguments, "_meta": meta}))
        data = "".join(json.dumps({"id": i, "jsonrpc": "2.0", "method": method, "params": params}) + "\n"
                       for i, (method, params) in enumerate(requests))
        flags = [value for name in scopes for value in ("--allow", name)]
        proc = subprocess.run([ROOT / "luna", "mcp", *flags], env=self.env, capture_output=True, text=True,
                              input=data, timeout=20, check=True)
        rows = {row["id"]: row for row in map(json.loads, proc.stdout.splitlines())}
        self.assertEqual(set(rows), set(range(len(requests))))
        self.assertEqual(rows[0]["result"]["capabilities"], {"tools": {}})
        tools = {tool["name"]: tool for tool in rows[1]["result"]["tools"]}
        self.assertEqual(tools.keys(), available(scopes).keys())
        for name, tool in available(scopes).items():
            self.assertEqual(tools[name]["inputSchema"], tool["inputSchema"])
        return [rows[i].get("result", rows[i]).get("structuredContent", rows[i]) for i in range(2, len(rows))]

    @patch("luna_i18n.messages", {})  # Match the isolated clients' default language.
    def test_discovery_and_protocol_share_every_registered_operation(self):
        self.assertFalse(self.cli("status")["live"])
        cli = self.cli("capabilities")["operations"]
        self.assertEqual(set(cli), set(OPERATIONS))
        listing, *descriptions = self.mcp(SCOPES, [("list_capabilities", {})] + [
            ("list_capabilities", {"name": name}) for name in cli])
        self.assertEqual(listing["operations"], cli)
        for name, result in zip(cli, descriptions, strict=True):
            self.assertEqual(result["operations"], {name: {**cli[name], "inputSchema": OPERATIONS[name].schema()}})
        self.assertEqual(self.cli("capabilities", "config.set")["operations"]["config.set"]["inputSchema"],
                         available(["theme"])["set_theme_setting"]["inputSchema"])
        enum = available(SCOPES)["run_action"]["inputSchema"]["properties"]["action"]["enum"]
        self.assertEqual(set(enum), set(OPERATIONS))
        self.assertTrue(all(not OPERATIONS[key].write for key in
                            available([])["run_action"]["inputSchema"]["properties"]["action"]["enum"]))
        config = self.cli("mcp", "--print-config", "--allow", "theme")["mcpServers"]["omarchy-xp"]
        self.assertEqual(config, {"command": str(ROOT / "luna"), "args": ["mcp", "--allow", "theme"]})

    def test_boot_cleanup_options_and_rejected_animation_requests(self):
        for verb in ("install", "update"):
            name = "lifecycle." + verb
            args = {"confirm": True, "boot": True}
            spec = self.cli("capabilities", name)["operations"][name]
            option = spec["inputSchema"]["properties"]["desktopOnly"]
            self.assertEqual(option, {"type": "boolean", "default": False,
                                      "description": "Skip cleanup of the old XP boot screen"})
            self.assertEqual(self.cli("run", name, json.dumps(args), code=1)["error"]["code"], "invalid")
            listing, rejected = self.mcp(["lifecycle"], [
                ("list_capabilities", {"name": name}),
                ("run_action", {"action": name, "arguments": args})])
            self.assertEqual(listing["operations"][name]["inputSchema"], spec["inputSchema"])
            self.assertEqual(rejected["error"]["code"], "invalid")

    def test_all_cli_verbs_and_mcp_actions_reach_shared_validation(self):
        parser = argparse.ArgumentParser()
        register(parser.add_subparsers(dest="command", required=True))
        calls = []
        for name in OPERATIONS:
            with self.subTest(operation=name):
                words = name.split(".")
                if name == "config.apply":
                    words.append("{}")
                self.assertEqual(parse(parser.parse_args(words))[0], name)
                invalid = {"unexpectedField": True}
                self.assertEqual(parse(parser.parse_args(["run", name, json.dumps(invalid)])), (name, invalid))
                calls.append(("run_action", {"action": name, "arguments": invalid}))
        results = self.mcp(SCOPES, calls)
        for name, result in zip(OPERATIONS, results, strict=True):
            with self.subTest(operation=name):
                self.assertEqual(result["error"]["code"], "invalid")

    def test_widget_source_and_layout_use_the_same_commands(self):
        folder = self.home / "my widgets" / "desk-card"
        source = {"directory": str(folder)}
        scopes = ["desktop", "files"]
        created, duplicate, feeds, trusted = self.mcp(scopes, [
            ("run_action", {"action": "widget.create", "arguments": source}),
            ("run_action", {"action": "widget.create", "arguments": source}),
            ("run_action", {"action": "widget.install", "arguments": dict(source, allowFeeds=True)}),
            ("run_action", {"action": "widget.install", "arguments": dict(source, trust=True, confirm=True)}),
        ])
        self.assertEqual(created, {**source, "id": "local.desk-card"})
        self.assertTrue((folder / "Widget.qml").is_file())
        self.assertEqual(duplicate, self.cli("run", "widget.create", json.dumps(source), code=1))
        self.assertEqual(duplicate["error"]["code"], "invalid")
        self.assertEqual(feeds["error"]["scopes"], ["network"])
        self.assertEqual(trusted["error"]["scopes"], ["lifecycle", "network"])
        self.assertEqual(self.cli("run", "widget.install", json.dumps(dict(source, trust=True)),
                                  code=1)["error"]["code"], "permission")
        self.assertFalse((self.home / ".config/omarchy/luna-widgets.json").exists())
        for size in ([], [144], [144, 108, 1]):
            request = {"target": str(folder), "size": size}
            self.assertEqual(self.cli("run", "widget.preview", json.dumps(request), code=1)["error"]["key"], "size")
        self.assertNotIn("widget.list", available(["files"])["run_action"]["inputSchema"]["properties"]["action"]["enum"])

        placed = self.cli("run", "widget.place", '{"id":"luna.note","key":"desk"}')
        self.assertEqual(placed["selected"], "desk")
        updated, invalid, state = self.mcp(scopes, [
            ("run_action", {"action": "widget.set", "arguments": {
                "key": "desk", "changes": {"options": {"text": "工作室"}, "position": [25, 45]}}}),
            ("run_action", {"action": "widget.set", "arguments": {"key": "desk", "changes": {"size": [10]}}}),
            ("run_action", {"action": "widget.list"}),
        ])
        self.assertEqual(updated["instances"][0]["options"]["text"], "工作室")
        self.assertEqual(invalid["error"]["code"], "invalid")
        self.assertEqual(updated, state)
        self.assertEqual(self.cli("widget", "list"), state)

    def test_phone_shelf_scopes_revisions_and_explicit_delete(self):
        scopes = ["devices", "files", "transfer"]
        target = {"kind": "notes", "name": "note.md", "version": "1"}
        denied, = self.mcp(["devices", "files"], [
            ("run_action", {"action": "phoneShelf.list", "arguments": {"kind": "clipboard"}})])
        self.assertEqual(denied["error"]["code"], -32602)
        for action, args, code in [
            ("save", {"kind": "notes", "body": "no title"}, "invalid"),
            ("save", {"kind": "clipboard", "name": "missing version", "body": "one"}, "invalid"),
            ("import", {"kind": "files", "path": "../private"}, "invalid"),
            ("copy", dict(target, kind="files"), "invalid"),
            ("favorite", dict(target, enabled=True), "invalid"),
            ("delete", dict(target, confirm=False), "permission"),
        ]:
            result = self.cli("phoneShelf", action, json.dumps(args), code=1)
            peer, = self.mcp(scopes, [("run_action", {"action": "phoneShelf." + action, "arguments": args})])
            self.assertEqual(result["error"]["code"], code)
            self.assertEqual(peer, result)

    def test_phone_clipboard_requires_live_session_and_network_scope(self):
        scopes = ["desktop", "devices", "network", "files", "transfer"]
        for action, args in (("clipboardStatus", {}), ("syncClipboard", {"enabled": True})):
            name = "phoneShelf." + action
            spec = self.cli("capabilities", name)["operations"][name]
            self.assertEqual(set(spec["scopes"]), set(scopes))
            self.assertEqual(spec["android"]["transport"], "tailscale")
            self.assertNotIn("adb", spec["android"])
            request = ("run_action", {"action": name, "arguments": args})
            denied, = self.mcp([s for s in scopes if s != "network"], [request])
            self.assertEqual(denied["error"]["code"], -32602)
            offline, = self.mcp(scopes, [request])
            self.assertEqual(offline["error"]["code"], "session")
            self.assertEqual(offline, self.cli("phoneShelf", action, json.dumps(args), code=1))

    def test_clipboard_sources_require_files_and_desktop_in_live_session(self):
        name = "clipboard.sources"
        action = ("run_action", {"action": name})
        for scopes in (["desktop"], ["files"]):
            denied, = self.mcp(scopes, [action])
            self.assertEqual(denied["error"]["code"], -32602)
        offline, = self.mcp(["desktop", "files"], [action])
        self.assertEqual(offline["error"]["code"], "session")
        self.assertEqual(self.cli("clipboard", "sources", code=1), offline)
        with patch("luna_installer.control.common.Context.session", return_value={}), \
                patch("luna_installer.control.common.Context.shell", return_value={"items": []}) as shell:
            self.assertEqual(call(self.desktop, ["desktop", "files"], name, {}), {"items": []})
            shell.assert_called_once_with(clipboard="sources")

    def test_open_folder_layout_through_both_transports(self):
        action = "files.open"
        scopes = ["desktop", "files"]
        schema = self.cli("capabilities", action)["operations"][action]["inputSchema"]
        lookup, = self.mcp(scopes, [("list_capabilities", {"name": action})])
        self.assertEqual(schema, lookup["operations"][action]["inputSchema"])
        folder = str(self.home / "Two words")
        Path(folder).mkdir()
        args = {"path": folder, "layout": "split", "panes": 5, "perRow": 3}
        for payload, error in ((args, "session"), (dict(args, layout="unknown"), "invalid"),
                               (dict(args, panes=65), "invalid"), (dict(args, perRow=0), "invalid")):
            cli = self.cli("files", "open", json.dumps(payload), code=1)
            mcp, = self.mcp(scopes, [("run_action", {"action": action, "arguments": payload})])
            self.assertEqual(cli, mcp)
            self.assertEqual(cli["error"]["code"], error)
        with patch("luna_installer.control.common.Context.session"), patch("subprocess.Popen") as launch:
            for bad in ({"app": "some.app"}, {"perRow": 6}, {"layout": "columns"}):
                self.assertEqual(call(self.desktop, scopes, action, args | bad)["error"]["code"], "invalid")
            launch.assert_not_called()
            for options, value in ((args, "split:5:3"), ({"layout": "split"}, "split:2:2"),
                                   ({"layout": "columns"}, "columns"), ({"layout": "tiles"}, "tiles"),
                                   ({"layout": "list"}, "list")):
                self.assertEqual(call(self.desktop, scopes, action, dict(options, path=folder)), {"requested": folder})
                self.assertEqual(launch.call_args.args[0], [self.desktop.state / "luna-files/luna-files",
                                                            "--layout", value, "--", folder])

    def test_settings_window_requires_desktop_access_and_a_live_session(self):
        action = "desktop.settings"
        spec = self.cli("capabilities", action)["operations"][action]
        self.assertEqual(spec["scopes"], ["desktop"])
        self.assertTrue(spec["session"] and spec["write"])
        denied, = self.mcp(["theme"], [("run_action", {"action": action, "arguments": {}})])
        self.assertEqual(denied["error"]["code"], -32602)
        for args, error in (({}, "session"), ({"page": "widget.tab"}, "session"),
                            ({"page": "unknown"}, "invalid"), ({"page": ""}, "invalid")):
            result = self.cli("desktop", "settings", json.dumps(args), code=1)
            peer, = self.mcp(["desktop"], [("run_action", {"action": action, "arguments": args})])
            self.assertEqual(result["error"]["code"], error)
            self.assertEqual(peer, result)

    def test_remote_access_requires_grants_confirmation_and_session(self):
        operations = self.cli("capabilities")["operations"]
        self.assertFalse(operations["remote.list"]["remote"]["phoneRequired"])
        self.assertEqual(operations["remote.start"]["remote"]["modes"], ["tailscale0", "userspace"])
        self.assertEqual(operations["remote.pointer"]["android"]["foreground"], "RemoteActivity")
        self.assertIn("wtype", operations["remote.type"]["requires"])
        denied, = self.mcp(["desktop", "files", "network"], [
            ("run_action", {"action": "remote.status", "arguments": {}})])
        self.assertEqual(denied["error"]["code"], -32602)
        for action, args, error in [
            ("start", {"confirm": False}, "permission"),
            ("start", {"confirm": True}, "session"),
            ("launch", {"path": "/bin/app"}, "invalid"),
            ("pointer", {"frame": 3, "kind": "tap", "x": 10001, "y": 1}, "invalid"),
            ("type", {"frame": 1, "key": "unknown"}, "invalid"),
            ("type", {"frame": 1, "text": "x" * 513}, "invalid"),
            ("stop", {}, "session"),
        ]:
            result = self.cli("remote", action, json.dumps(args), code=1)
            peer, = self.mcp(SCOPES, [("run_action", {"action": "remote." + action, "arguments": args})])
            self.assertEqual(result["error"]["code"], error)
            self.assertEqual(peer, result)

    def test_nearby_requires_unlocked_session_and_explicit_trust(self):
        trust = {"fingerprint": "ab" * 32, "confirm": True}
        self.assertEqual(self.cli("nearby", "status", code=1)["error"]["code"], "session")
        denied, = self.mcp(["devices"], [("run_action", {"action": "nearby.trust", "arguments": trust})])
        self.assertEqual(denied["error"]["code"], -32602)
        for action, args, error in [
            ("trust", dict(trust, fingerprint="abcd"), "invalid"),
            ("trust", dict(trust, confirm=False), "permission"),
            ("mode", {"mode": "auto", "confirm": False}, "permission"),
            ("forget", {"confirm": False}, "permission"),
            ("mode", {"mode": "other", "confirm": True}, "invalid"),
            ("threshold", {"near": -86}, "invalid"),
            ("adjust", {"delta": 1}, "invalid"),
            ("pair", trust, "invalid"),
            ("trust", trust, "session"),
        ]:
            result = self.cli("nearby", action, json.dumps(args), code=1)
            peer, = self.mcp(["security", "devices"], [
                ("run_action", {"action": "nearby." + action, "arguments": args})])
            self.assertEqual(result["error"]["code"], error)
            self.assertEqual(peer, result)
        self.assertEqual(self.cli("config", "set", "nearby", json.dumps(trust), code=1)["error"]["code"], "unknown")
        self.assertFalse(self.settings.exists())

    def test_mixed_layout_offline_cli_and_mcp(self):
        positions = {"last": 5, "second": {"column": 0, "row": 1}, "first": 0}
        self.cli("config", "apply", json.dumps({"iconRows": 3, "positions": positions}))
        args = {"key": "autoArrange", "value": True}
        result, = self.mcp(["theme", "files"], [("run_action", {"action": "config.set", "arguments": args})])
        expected = ["first", "second", "last"]
        self.assertEqual(result["changes"]["order"]["current"], expected)
        self.assertEqual(self.cli("config", "get", "order")["settings"]["order"]["current"], expected)

    def test_config_round_trip_and_preserve_newer_and_legacy_values(self):
        self.settings.parent.mkdir(parents=True)
        initial = {"sortByName": True, "windows": {"future": 42, "unsnapAll": False},
                   "positions": {"computer": 0}, "unknown": {"label": "中文"}}
        self.settings.write_text(json.dumps(initial))
        result = self.cli("config", "list")["settings"]
        self.assertEqual(result["sortMode"]["current"], "sort")
        self.assertEqual(result["windows.barIn"]["current"], "disabled")
        self.assertEqual(result["positions"]["current"], {"computer": 0})
        data = self.cli("config", "export")
        self.assertEqual(data["changes"].keys(), result.keys())
        preview = self.cli("config", "apply", "-", "--dry-run", data=json.dumps(data))
        self.assertEqual(preview["changes"], {})
        self.assertEqual(json.loads(self.settings.read_text()), initial)
        patch_data = '{"windows":{"anywhere":"Alt"},"resources.interval":2000,"largeIcons":true}'
        result = self.cli("config", "apply", "-", data=patch_data)
        self.assertEqual(result["state"], "pending_session")
        self.assertEqual(result["changes"]["windows.displays"]["current"], "Super")
        saved = json.loads(self.settings.read_text())
        self.assertEqual(saved["windows"]["future"], 42)
        self.assertEqual(saved["unknown"], initial["unknown"])
        self.assertEqual(self.settings.stat().st_mode & 0o777, 0o600)
        self.assertEqual(self.cli("config", "get", "largeIcons")["settings"]["largeIcons"]["current"], True)

    def test_all_advertised_preferences_round_trip_across_transports(self):
        fields = self.cli("config", "list")["settings"]
        edits = {
            "order": ["computer", "trash"], "positions": {"computer": {"row": 1, "column": 1}},
            "resources.app": "btop", "resources.adapter": "eth7", "resources.items": ["cpu"],
            "resources.order": list(reversed(fields["resources.order"]["current"])), "touchRules": [],
            "inputSources.fallback": "remember",
            "inputSources.rules": [dict(fields["inputSources.rules"]["example"], match="example")],
            "inputSources.shortcuts": [fields["inputSources.shortcuts"]["example"]],
            "selection.template": "https://example.org/?q={text}", "selection.excluded": ["editor"],
            "selection.local": ["unique-lines"], "selection.items": ["local:unique-lines", "custom", "copy"],
        }
        for key in ("windows.anywhere", "windows.displays", "windows.spaces", "windows.thirds"):
            edits[key] = "disabled"
        for key, spec in fields.items():
            current = spec["current"]
            if key in edits:
                continue
            if "choices" in spec:
                edits[key] = next(value for value in spec["choices"] if value != current)
            elif spec["type"] == "boolean":
                edits[key] = not current
            elif spec["type"] == "integer":
                edits[key] = current - 1 if current == spec["maximum"] else current + 1
        result, = self.mcp(["files", "theme", "rules"], [("apply_config", {"changes": edits})])
        self.assertEqual(result["changes"].keys(), fields.keys())
        self.assertEqual(self.cli("config", "export")["changes"], edits)
        self.assertEqual(self.cli("config", "reset", "all")["changes"].keys(), fields.keys())
        self.assertEqual(self.cli("config", "export")["changes"], {k: v["current"] for k, v in fields.items()})

    def test_selection_registration_permissions_and_removal(self):
        key = "selection.local"
        change = {"selection": {"local": ["unique-lines"]}}
        self.cli("config", "apply", json.dumps(change))
        before = self.cli("config", "get", "selection")["settings"]
        self.assertEqual(before["selection.items"]["current"], before["selection.items"]["default"])
        values = {"key": "selection.items", "value": ["copy", "local:unique-lines"]}
        private, denied = self.mcp(["theme"], [("get_theme_settings", {"key": key}), ("set_theme_setting", values)])
        self.assertNotIn("current", private["settings"][key])
        self.assertEqual(denied["error"]["code"], "permission")
        enabled, = self.mcp(["rules"], [("set_theme_setting", values)])
        self.assertEqual(enabled["changes"]["selection.items"]["current"], values["value"])
        original = self.settings.read_bytes()
        for name, value in [(key, ["../test"]), (key, ["x", "x"]), (key, ["x y"]), (key, ["a"] * 9),
                            ("selection.items", ["local:unknown"]), ("selection.items", ["custom"])]:
            error = self.cli("config", "set", name, json.dumps(value), code=1)["error"]
            self.assertEqual(error["code"], "invalid")
        self.assertEqual(original, self.settings.read_bytes())
        removed = self.cli("config", "reset", key)
        self.assertEqual(removed["changes"]["selection.items"]["current"], ["copy"])
        self.cli("config", "apply", json.dumps(change))
        self.assertEqual(self.cli("config", "get", "selection.items")["settings"]["selection.items"]["current"], ["copy"])

    def test_selection_requires_a_live_confirmed_request_and_polls_once_started(self):
        args = {"id": "local:unique-lines", "revision": "123-1", "confirm": True}
        operation = "selection.invoke"
        scopes = ["desktop", "rules", "files"]
        self.assertFalse(OPERATIONS[operation].background)
        for params, code in [(args, "session"), (dict(args, confirm=False), "permission"),
                             (dict(args, text="payload"), "invalid"), (dict(args, command="test"), "invalid")]:
            cli = self.cli("selection", "invoke", json.dumps(params), code=1)
            result, = self.mcp(scopes, [("run_action", {"action": operation, "arguments": params})])
            self.assertEqual(result, cli)
            self.assertEqual(result["error"]["code"], code)
        denied, = self.mcp(scopes, [("run_action", {"action": operation, "arguments": dict(args, id="custom")})])
        self.assertEqual(denied["error"]["code"], "permission")
        with patch("luna_installer.control.common.Context.session"), \
                patch("luna_installer.control.common.Context.shell", side_effect=[{"pending": True},
                                                                              {"copied": True}]) as shell:
            self.assertEqual(call(self.desktop, scopes, operation, args), {"copied": True})
            self.assertEqual([item.kwargs for item in shell.call_args_list],
                             [dict(selection="invoke", **args), {"selection": "result", "revision": "123-1"}])

    def test_large_layout_survives_qt_input_and_round_trips(self):
        positions = {f"file:项目-{index}": {"column": index // 10, "row": index % 10}
                     for index in range(4000)}
        self.cli("config", "apply", "-", data=json.dumps({"positions": positions}))
        result, = self.mcp(["files"], [("get_theme_settings", {"key": "positions"})])
        self.assertEqual(result["settings"]["positions"]["current"], positions)

    def test_window_page_reset_preserves_touch_page_and_unknown_preferences(self):
        self.settings.parent.mkdir(parents=True)
        self.settings.write_text(json.dumps({"windows": {"unsnapAll": False, "holdTime": 700,
                                                       "turnAngle": 34, "gap": 20, "future": "saved"}}))
        reset, = self.mcp(["theme"], [("reset_config", {"key": "windows"})])
        self.assertEqual(set(reset["changes"]), {"windows.gap", "windows.barIn"})
        self.assertEqual(json.loads(self.settings.read_text())["windows"],
                         {"holdTime": 700, "turnAngle": 34, "future": "saved"})
        self.assertEqual(self.cli("config", "get", "windows.barIn")["settings"]["windows.barIn"]["current"],
                         "centerWindow")

    def test_invalid_patches_preserve_disk(self):
        fixtures = ['{"largeIcons":true, "windows.gap":99}', '{"nonexistent":true}', '{"showIcons":1}',
                    '{"largeIcons":false,"largeIcons":true}', '{"positions":{"x":{"x":0}}}',
                    '{"resources.interval":1000,"resources":{"interval":2000}}', '{"__proto__":{}}',
                    '{"windows.anywhere":"Shift","windows.displays":"Shift"}', '{"touchRules":[{}]}',
                    '{"inputSources.rules":[{"match":"a"},{"match":"a"}]}',
                    '{"touchRules":[{"device":"touchMouse","trigger":"leftButton","action":"start"}]}',
                    '{"touchEnabled":true,"touchRules":[{"device":"touchKeyboard","trigger":"Space",'
                    '"mods":"Ctrl+Alt","action":"start"}],"inputSources":{"enabled":true,"shortcuts":[{}]}}']
        with patch.dict(os.environ, self.env, clear=True):
            for data in fixtures:
                with self.subTest(data=data):
                    self.assertIn("error", self.cli("config", "apply", "-", data=data, code=1))
                    self.assertFalse(self.settings.exists())
        self.settings.write_text("corrupt")
        self.assertEqual(self.cli("config", "set", "showIcons", "false", code=1)["error"]["code"], "corrupt")
        self.assertEqual(self.settings.read_text(), "corrupt")

    def test_boolean_schema_rejected_for_import_and_restore(self):
        data = json.dumps({"schema": True, "changes": {"largeIcons": True}})
        snapshots = self.desktop.state / "luna-control/snapshots"
        snapshots.mkdir(parents=True)
        (snapshots / "bad.json").write_text(data)
        with self.subTest(entry="cli"):
            result = self.cli("config", "apply", "-", data=data, code=1)
            self.assertEqual(result["error"]["code"], "invalid")
        with self.subTest(entry="mcp"):
            result, = self.mcp(["files", "rules", "theme"], [
                ("run_action", {"action": "snapshot.restore", "arguments": {"name": "bad"}})])
            self.assertEqual(result["error"]["code"], "corrupt")
        self.assertFalse(self.settings.exists())

    def test_offline_write_detects_concurrent_boolean_to_number_change(self):
        self.settings.parent.mkdir(parents=True)
        self.settings.write_text('{"newer":[true]}')

        def concurrent_edit(context, *, values, request):
            self.settings.write_text('{"newer":[1]}')
            return {"next": {**values, **request["patch"]}, "changes": request["patch"]}

        with patch.dict(os.environ, self.env, clear=True), \
                patch("luna_installer.control.preferences.qt_core", side_effect=concurrent_edit):
            result = call(self.desktop, ["theme"], "config.set", {"key": "largeIcons", "value": True})
        self.assertEqual(result.get("error", {}).get("code"), "conflict")
        self.assertEqual(self.settings.read_text(), '{"newer":[1]}')

    def test_boolean_version_rejected_for_shell_and_native_replies(self):
        with self.subTest(endpoint="native"), patch.dict(os.environ, self.env, clear=True), \
                patch("luna_installer.control.common.run", return_value='{"version":true,"result":{}}'):
            result = call(self.desktop, ["files"], "files.help", {})
            self.assertEqual(result.get("error", {}).get("code"), "version")
        with self.subTest(endpoint="shell"), patch.dict(os.environ, self.env, clear=True), \
                patch("luna_installer.control.common.Context.session", return_value=True), \
                patch("luna_installer.control.common.Context.shell", return_value={"version": True}):
            result = call(self.desktop, [], "status", {})
            self.assertEqual(result["error"]["code"], "version")

    def test_snapshots_and_compare_before_write(self):
        self.cli("snapshot", "create", "old")
        self.cli("snapshot", "create", "old", code=1)
        self.cli("config", "set", "windows.gap", "5", "--expected", "0")
        result = self.cli("config", "set", "windows.gap", "6", "--expected", "0", code=1)
        self.assertEqual(result["error"]["code"], "conflict")
        self.assertEqual(self.cli("snapshot", "diff", "old")["changes"]["windows.gap"]["previous"], 5)
        self.cli("snapshot", "restore", "old")
        self.assertFalse(self.cli("snapshot", "diff", "old")["changes"])
        self.cli("snapshot", "delete", "old")
        self.assertEqual(self.cli("snapshot", "list")["snapshots"], [])
        self.cli("snapshot", "create", "../escape", code=1)

    def test_offline_system_reads_keep_session_state_distinct(self):
        command = self.home / "omarchy"
        command.write_text('#!/bin/sh\ncase "$*" in\n'
                           '  "bar position") echo bottom ;;\n'
                           '  *) echo unsupported >&2; exit 1 ;;\nesac\n')
        command.chmod(0o700)
        bar = self.cli("system", "get", '{"key":"barPosition"}')
        self.assertEqual(bar["current"], "bottom")
        settings = self.cli("system", "list")["settings"]
        self.assertEqual(settings["barPosition"], bar)
        self.assertEqual(settings["dnd"], {"available": False, "reason": "session"})
        self.assertEqual(settings["animations"], {"available": False, "reason": "version"})
        write = self.cli("system", "set", '{"key":"barPosition","value":"top"}', code=1)
        self.assertEqual(write["error"]["code"], "session")

    def test_mcp_rechecks_scopes_and_does_not_expose_private_rules(self):
        change = {"key": "touchEnabled", "value": True}
        get = ("get_theme_settings", {"key": "touchRules"})
        write = ("run_action", {"action": "config.set", "arguments": change})
        read, denied, job = self.mcp([], [get, write, ("run_action", {"action": "jobs.start"})])
        self.assertNotIn("current", read["settings"]["touchRules"])
        self.assertEqual(denied["error"]["code"], -32602)
        self.assertEqual(job["error"]["code"], -32602)
        self.assertFalse(self.settings.exists())
        denied, allowed, duplicate = self.mcp(["theme"], [write, ("set_theme_setting", {"key": "largeIcons",
            "value": True}), ("apply_config", {"changes": {"largeIcons": False, "touchEnabled": True}})], modern=True)
        self.assertEqual(denied["error"]["code"], "permission")
        self.assertEqual(allowed["state"], "pending_session")
        self.assertEqual(duplicate["error"]["code"], "permission")
        self.assertEqual(json.loads(self.settings.read_text()), {"largeIcons": True})
        self.assertTrue(self.cli("config", "get", "largeIcons")["settings"]["largeIcons"]["current"])

    def test_concurrent_install_and_scope_checks(self):
        with (self.home / "omarchy-luna-install.lock").open("w") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            self.assertEqual(self.cli("config", "set", "showIcons", "false", code=1)["error"]["code"], "busy")
        with patch.dict(os.environ, self.env, clear=True):
            for name, args in [("config.reset", {"key": "all"}), ("jobs.start", {
                    "action": "files.search", "arguments": {"path": "/tmp", "pattern": "*"}})]:
                self.assertEqual(call(self.desktop, ["packages"], name, args)["error"]["code"], "permission")
        self.assertFalse(self.settings.exists())

    def test_start_menu_requires_a_separate_grant_and_a_matching_row(self):
        args = {"id": "test", "revision": "first", "confirm": True}
        self.assertEqual(call(self.desktop, ["desktop"], "menu.activate", args)["error"]["code"], "permission")
        with patch("luna_installer.control.common.Context.session"), \
                patch("luna_installer.control.common.Context.shell", side_effect=[{"pending": True},
                                                                              {"requested": "test"}]) as shell:
            result = call(self.desktop, ["desktop", "menu"], "menu.activate", args)
            self.assertEqual(result, {"requested": "test"})
            self.assertEqual(shell.call_count, 2)
            self.assertFalse(shell.call_args.kwargs["refresh"])
            self.assertEqual(shell.call_args.kwargs["revision"], "first")
            self.assertIn("error", call(self.desktop, SCOPES, "menu.activate", {**args, "command": "test"}))

    def test_window_action_description_follows_the_session_language(self):
        language = self.settings.parent / "language"
        language.parent.mkdir(parents=True)
        for code, fragment in (("zh-CN", "同一工作区"), ("zh-TW", "同一工作區"), ("en", "same workspace")):
            language.write_text(code)
            cli = self.cli("capabilities", "windows.action")
            mcp, = self.mcp(["desktop"], [("list_capabilities", {"name": "windows.action"})])
            action = cli["operations"]["windows.action"]["inputSchema"]["properties"]["action"]
            self.assertEqual(mcp["operations"]["windows.action"]["inputSchema"]["properties"]["action"], action)
            self.assertIn(fragment, action["description"])
            self.assertIn("maximize", action["enum"])

    def test_maximize_accepts_other_maximized_windows_and_verifies_the_target(self):
        args = {"id": 123, "pid": 10, "action": "maximize"}
        workspace = {"id": 1, "address": "1", "name": "1"}
        window = {"mapped": True, "address": "0x7b", "pid": 10, "workspace": workspace, "fullscreen": 0}
        maximized = dict(window, fullscreen=1)
        old = dict(maximized, address="0x7c")
        for after, error in [
            ([maximized, dict(old, fullscreen=0)], None),
            ([maximized, dict(old, workspace={"id": 2, "name": "2"}), dict(old, fullscreen=2)], None),
            ([maximized, dict(old, workspace={"name": "special:minimized"})], None),
            ([maximized, dict(old, workspace={"name": "1", "address": "name:1"})], None),
            ([maximized, dict(old, mapped=False)], None),
            ([maximized, old], None),
            ([window], "failed"),
            ([dict(window, fullscreen=2)], "failed"),
            ([dict(maximized, workspace={"id": -99, "name": "special:minimized"})], "failed"),
            ([dict(maximized, pid=11)], "conflict"),
            ([], "conflict"),
        ]:
            with self.subTest(after=after), patch("luna_installer.control.common.Context.session"), \
                    patch("luna_installer.control.actions.read_hyprland", side_effect=[[window, old], after]), \
                    patch("luna_installer.control.actions.dispatch_frame") as dispatch:
                result = call(self.desktop, ["desktop"], "windows.action", args)
                dispatch.assert_called_once()
                self.assertIn('hl.plugin.luna.control("7b", "maximize"', dispatch.call_args.args[1])
                if error:
                    self.assertEqual(result["error"]["code"], error)
                else:
                    self.assertEqual(result, {"requested": "maximize", "id": 123})

    def test_locked_ambiguous_and_stale_sessions_do_not_fall_back_to_disk(self):
        self.assertEqual(self.cli("windows", "list", code=1)["error"]["code"], "session")
        theme = self.desktop.state / "current/theme.name"
        theme.parent.mkdir(parents=True)
        theme.write_text("omarchy-xp")
        for name in ("wayland-1", "wayland-2"):
            sock = socket.socket(socket.AF_UNIX)
            self.addCleanup(sock.close)
            with chdir(self.home):  # Keep AF_UNIX names short in deep worktrees.
                sock.bind(name)
        sessions = [{"instance": str(n), "wl_socket": f"wayland-{n}"} for n in (1, 2)]
        (self.home / "instances").write_text(json.dumps(sessions))
        lock = self.home / "locked"
        lock.write_text('{"locked":true}')
        for name, body in (("hyprctl", 'cat "$HOME/$2"'), ("omarchy-shell", """
if [ "$1" = lock ]; then
    echo false
elif [ -f "$HOME/$3" ]; then
    cat "$HOME/$3" > "$HOME/request"
    echo '{"error":"version"}'
fi""")):
            path = self.home / name
            path.write_text("#!/bin/sh\n" + body + "\n")
            path.chmod(0o700)

        def try_change():
            return self.cli("config", "set", "showIcons", "false", code=1)["error"]["code"]

        self.assertEqual(try_change(), "session")
        self.env["WAYLAND_DISPLAY"] = "wayland-1"
        self.assertEqual(try_change(), "locked")
        lock.write_text('{"locked":false}')
        self.assertEqual(try_change(), "version")
        packet = json.loads((self.home / "request").read_text())
        self.assertEqual(packet["instance"], "1")
        self.assertEqual(packet["patch"], {"showIcons": False})
        self.assertFalse(list(self.home.glob("luna-request-*")))
        self.assertFalse(self.settings.exists())

    def test_stale_rules_redaction_and_private_job_results(self):
        self.assertEqual(public({"secret": "x", "nested": [{"password": "x", "bypass": True}]}),
                         {"nested": [{"bypass": True}]})
        with patch("luna_installer.control.network.local_request", return_value={"rules": [{"type": "changed"}]}) as req:
            with self.assertRaises(ControlError):
                mihomo(None, "rule", {"index": 0, "disabled": True, "expected": {"type": "old"}})
            self.assertEqual(req.call_count, 1)
        row = self.cli("jobs", "start", '{"action":"files.usage","arguments":{"path":"/tmp"}}')
        target = json.dumps({"id": row["id"]})
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            state = self.cli("jobs", "get", target)
            if state["state"] != "running":
                break
            time.sleep(0.1)
        self.assertEqual(state["state"], "failed")
        self.assertEqual(state["result"]["error"]["code"], "unavailable")
        denied, = self.mcp(["packages"], [("run_action", {"action": "jobs.get", "arguments": json.loads(target)})])
        self.assertEqual(denied["error"]["code"], "permission")
        self.cli("jobs", "delete", target)
        self.assertEqual(self.cli("jobs", "list")["jobs"], [])

    def test_update_prepares_only_managed_frame_and_keeps_installation_for_rollback(self):
        journal = Journal(self.home)
        current = self.desktop.state / "luna-frame/current"
        current.parent.mkdir(parents=True)
        stock = "luna-0.57.2-0123456789abcdef.so"
        updated = "luna-0.58.0-123456789abcdef0.so"
        current.write_text(stock + "\n")
        frame = self.desktop.plugin / "frame"
        frame.mkdir(parents=True)
        build = frame / "build"
        build.write_text('if [[ $1 == --name ]]; then echo ' + updated +
                         '\nelse mkdir -p "$1"\ntouch "$1/' + updated + '"\necho ' + updated + ' >"$1/current"\nfi\n')
        (frame / "frame.cpp").touch()
        info = {"changes": {journal.relative(p): digest(p) for p in (current, build, frame / "frame.cpp")}}
        self.assertTrue(self.desktop.refresh_frame(journal, info))
        cache = journal.directory / "frames" / stock
        self.assertTrue((cache / updated).is_file())
        self.assertEqual((cache / "current").read_text().strip(), updated)
        self.assertEqual(current.read_text().strip(), stock)
        self.assertFalse(self.desktop.refresh_frame(journal, info))
        build.write_text("user edit")
        with self.assertRaises(RuntimeError):
            self.desktop.refresh_frame(journal, info)
        self.assertEqual(build.read_text(), "user edit")

    def test_mole_validates_both_files_before_saving(self):
        folder = self.home / ".config/mole"
        folder.mkdir(parents=True)
        whitelist = folder / "whitelist"
        whitelist.write_text("# keep\nold\n")
        other = folder / "purge_paths"
        other.symlink_to(whitelist)
        args = {"key": "whitelist", "entries": ["new"], "expected": ["old"]}
        result = self.cli("mole", "configure", json.dumps(args), code=1)
        self.assertEqual(result["error"]["code"], "corrupt")
        self.assertEqual(whitelist.read_text(), "# keep\nold\n")
        other.unlink()
        result, = self.mcp(["files"], [("run_action", {"action": "mole.configure", "arguments": args})])
        self.assertEqual(result, {"whitelist": ["new"], "purge_paths": []})
        self.assertEqual(whitelist.read_text(), "# keep\nnew\n")

    def test_mole_uninstall_checks_packages_scope_before_dependency_lookup(self):
        args = {"command": "uninstall", "applications": ["example"]}
        cli = self.cli("capabilities", "mole.run")["operations"]["mole.run"]
        listing, denied = self.mcp(["files"], [
            ("list_capabilities", {"name": "mole.run"}),
            ("run_action", {"action": "mole.run", "arguments": args})])
        self.assertEqual(listing["operations"]["mole.run"], cli)
        self.assertEqual(cli.get("conditionalScopes"), {"command": {"uninstall": ["packages"]}})
        self.assertEqual(denied["error"]["code"], "permission")
        self.assertEqual(denied["error"]["scopes"], ["packages"])
        with patch.dict(os.environ, self.env, clear=True), \
                patch("luna_installer.control.actions.shutil.which", return_value=None) as lookup:
            result = call(self.desktop, ["files"], "mole.run", args)
            self.assertEqual(result["error"]["code"], "permission")
            self.assertEqual(result["error"]["scopes"], ["packages"])
            lookup.assert_not_called()

    def test_network_expected_values_distinguish_booleans_from_numbers(self):
        before = {"tun": {"enable": True, "mtu": 1500}}
        args = {"changes": {"tun": {"mtu": 1400}}, "expected": {"tun": {"mtu": 1500, "enable": 1}}}
        with self.subTest(service="mihomo"), \
                patch("luna_installer.control.network.local_request", return_value=before) as request:
            with self.assertRaises(ControlError) as error:
                mihomo(None, "configure", args)
            self.assertEqual(error.exception.code, "conflict")
            self.assertEqual(request.call_count, 1)
        args = {"changes": {"ssh": True}, "expected": {"ssh": 0}}
        with self.subTest(service="tailscale"), \
                patch("luna_installer.control.network.tailscale_settings", return_value={"ssh": False}), \
                patch("luna_installer.control.network.run", return_value='{"Self":{"ID":"one"}}') as run:
            with self.assertRaises(ControlError) as error:
                tailscale(None, "configure", args)
            self.assertEqual(error.exception.code, "conflict")
            self.assertEqual(run.call_count, 1)

    def test_network_readback_rejects_numbers_for_boolean_settings(self):
        before = {"tun": {"enable": True, "mtu": 1500}}
        after = {"tun": {"enable": 0, "mtu": 1500}}
        with self.subTest(service="mihomo"), \
                patch("luna_installer.control.network.local_request", side_effect=[before, {}, after]):
            with self.assertRaises(ControlError) as error:
                mihomo(None, "configure", {"changes": {"tun": {"enable": False}}})
            self.assertEqual(error.exception.code, "save")
        with self.subTest(service="tailscale"), \
                patch("luna_installer.control.network.tailscale_settings", side_effect=[{"ssh": False}, {"ssh": 1}]), \
                patch("luna_installer.control.network.run", return_value='{"Self":{"ID":"one"}}'):
            with self.assertRaises(ControlError) as error:
                tailscale(None, "configure", {"changes": {"ssh": True}})
            self.assertEqual(error.exception.code, "save")

    def test_mihomo_partial_updates_keep_enable_and_redact_credentials(self):
        before = {"tun": {"enable": True, "mtu": 1500}, "port": 8080, "socks-port": 8081,
                  "tuic-server": {"users": {"id": "password"}, "private-key": "key", "enable": False},
                  "ss-config": "private", "vmess-config": "private"}
        after = {**before, "tun": {"enable": True, "mtu": 1400}}
        with patch("luna_installer.control.network.local_request", side_effect=[before, {}, after]) as req:
            result = mihomo(None, "configure", {"changes": {"tun": {"mtu": 1400}}})
            self.assertEqual(req.call_args_list[1].args[-1], {"tun": after["tun"]})
            self.assertEqual(result["tuic-server"], {"enable": False})
            self.assertNotIn("private", json.dumps(result))
        with patch("luna_installer.control.network.local_request", return_value=before) as req:
            with self.assertRaises(ControlError):
                mihomo(None, "configure", {"changes": {"port": 8081}})
            self.assertEqual(req.call_count, 1)

    def test_mihomo_nested_fields_ranges_and_group_names(self):
        with patch.dict(os.environ, self.env, clear=True), \
                patch("luna_installer.control.network.local_request", return_value={}) as request:
            for changes in ({"tun": {"mtu": -1}}, {"tun": {"include-uid": [False]}},
                            {"tuic-server": {"users": {"one": False}}}, {"log-level": "info2"}):
                value = call(self.desktop, SCOPES, "mihomo.configure", {"changes": changes})
                self.assertEqual(value["error"]["code"], "invalid")
            for timeout in (99, 60001):
                args = {"group": "test", "timeout": timeout}
                self.assertEqual(call(self.desktop, SCOPES, "mihomo.delay", args)["error"]["code"], "invalid")
            request.assert_not_called()
            call(self.desktop, SCOPES, "mihomo.delay", {"group": "A/B ?", "timeout": 60000})
            self.assertIn("/group/A%2FB%20%3F/delay?", request.call_args.args[3])
            self.assertEqual(request.call_args.kwargs["timeout"], 63)
            request.return_value = {"tun": {"enable": True}}
            with self.assertRaises(ControlError):
                mihomo(None, "configure", {"changes": {"tun": {"route-address": ["bad"]}}})
            self.assertEqual(request.call_args.args[2], "GET")

    def test_mihomo_rule_rejects_boolean_index_in_snapshot(self):
        rule = {"type": "Domain", "payload": "host", "proxy": "DIRECT", "extra": {"disabled": False}}
        args = {"index": 0, "expected": {**rule, "index": False}, "disabled": True}
        with patch("luna_installer.control.network.local_request", return_value={"rules": [rule]}) as request:
            with self.assertRaises(ControlError) as error:
                mihomo(None, "rule", args)
            self.assertEqual(error.exception.code, "conflict")
            self.assertEqual(request.call_count, 1)

    def test_mihomo_search_preserves_targets_and_checks_pinned_nodes(self):
        group = {"name": "Automatic", "now": "fallback", "fixed": "TW", "all": ["TW", "JP"]}
        rule = {"type": "Domain", "payload": "host", "proxy": "DIRECT", "extra": {"disabled": False}}
        with patch("luna_installer.control.network.local_request") as request:
            request.return_value = {"proxies": [group]}
            item, = mihomo(None, "groups", {"filter": "tw"})["proxies"]
            self.assertEqual(item, {**group, "all": ["TW"]})
            request.return_value = group
            self.assertEqual(mihomo(None, "select", {"group": "Automatic", "proxy": "TW"}), group)
            request.return_value = {"providers": {"test": {"vehicleType": "HTTP"}, "other": {}}}
            for result in mihomo(None, "providers", {"filter": "http"}).values():
                self.assertEqual(list(result["providers"]), ["test"])
            connection = {"metadata": {"destinationIP": "::1", "destinationPort": 22}, "id": "active"}
            request.return_value = {"connections": [{}, connection]}
            result = mihomo(None, "connections", {"filter": "[::1]:22"})
            self.assertEqual(result["connections"], [connection])
            request.return_value = {"rules": [{"payload": "other"}, rule]}
            selected, = mihomo(None, "rules", {"filter": "HOST"})["rules"]
            self.assertEqual(selected["index"], 1)
            args = {"index": 1, "expected": selected, "disabled": True}
            mihomo(None, "rule", args)
            self.assertEqual(request.call_args.args[2:], ("PATCH", "/rules/disable", {"1": True}))
            request.return_value = {"rules": [{}, {**rule, "extra": {}}]}
            with self.assertRaises(ControlError) as error:
                mihomo(None, "rule", args)
            self.assertEqual(error.exception.code, "conflict")
            self.assertEqual(request.call_args.args[2], "GET")

    def test_tailscale_device_filters_keep_identity_and_unknown_state(self):
        data = {"User": {"1": {"LoginName": "Desk"}}, "ExitNodeStatus": {"ID": "current"},
                "Peer": {"x": {"ID": "current", "UserID": 1, "Online": True},
                         "y": {"ExitNodeOption": True, "Online": False, "TailscaleIPs": ["100.90.8.7"]},
                         "z": {"HostName": "phone"}}}
        with patch("luna_installer.control.network.run", return_value=json.dumps(data)):
            self.assertEqual(tailscale(None, "status", {})["data"], data)
            for args, ids in [({"state": "exit"}, {"x", "y"}), ({"state": "online", "filter": "desk"}, {"x"}),
                              ({"state": "offline"}, {"y"}), ({"filter": "90.8"}, {"y"}),
                              ({"filter": "phone", "state": "offline"}, set())]:
                self.assertEqual(set(tailscale(None, "status", args)["data"]["Peer"]), ids)

    def test_package_terminal_requires_live_session_and_confirmed_input(self):
        arguments = {"text": "y\r", "revision": "old", "confirm": True}
        for action, args in (("terminal", {}), ("input", arguments)):
            result = self.cli("packages", action, json.dumps(args), code=1)
            self.assertEqual(result["error"]["code"], "session")
        calls = [("run_action", {"action": "packages.input", "arguments": dict(arguments, confirm=confirm)})
                 for confirm in (False, True)]
        rejected, offline = self.mcp(["packages"], calls)
        self.assertEqual(rejected["error"]["code"], "permission")
        self.assertEqual(offline["error"]["code"], "session")

    def test_package_batch_uses_one_request_and_validates_each_target(self):
        targets = [{"source": "Pacman", "name": "first"}, {"source": "AUR", "name": "second", "version": "2"}]
        args = {"targets": targets, "operation": "update", "confirm": True}
        with patch.dict(os.environ, self.env, clear=True), patch("luna_installer.control.actions.run") as run:
            for bad in [[], [targets[0], {}], [{**targets[0], "extra": 1}], [{**targets[1], "version": 2}]]:
                result = call(self.desktop, SCOPES, "packages.batch", {**args, "targets": bad})
                self.assertEqual(result["error"]["code"], "invalid")
            run.assert_not_called()
            self.assertEqual(call(self.desktop, SCOPES, "packages.batch", args)["targets"], targets)
            run.assert_called_once()
            self.assertEqual(run.call_args.args[0][2:], ["package", "update", "Pacman", "first", "", "AUR", "second", "2"])

    def test_package_update_details_in_cli_and_mcp(self):
        command = self.home / "timeout"
        command.write_text("""#!/bin/sh
shift 3
case "$1" in
    checkupdates) echo 'app 1 -> 2'; echo 'tool 3 -> 4' ;;
    pacman)
        test "$2" = -Si && test "$3" = --dbpath && test -d "$4" || exit 1
        echo 'Repository : core
Name : app
Version : 2

Repository : extra
Name : tool
Version : 4
Description : Text editor
Download Size : 5 MiB' ;;
    yay) echo offline >&2; exit 1 ;;
    mise|npm) echo '{}' ;;
esac
""")
        command.chmod(0o700)
        args = {"source": "Pacman", "filter": "EXTRA editor 4", "details": True}
        result = self.cli("packages", "updates", json.dumps(args))
        self.assertEqual(result, {"Pacman": {"items": [
            dict(name="tool", source="Pacman", version="3", available="4", repository="extra",
                 description="Text editor", downloadSize="5 MiB")], "error": ""}})
        original = self.cli("run", "packages.updates", '{"source":"Pacman"}')
        self.assertEqual(original, {"Pacman": {"items": [["app", "1", "2"], ["tool", "3", "4"]], "error": ""}})
        peer, partial, invalid = self.mcp(["packages"], [
            ("run_action", {"action": "packages.updates", "arguments": options})
            for options in (args, {"details": True}, {"details": "yes"})])
        self.assertEqual(peer, result)
        self.assertIn("offline", partial["AUR"]["error"])
        self.assertEqual(partial["Pacman"]["items"][1], result["Pacman"]["items"][0])
        self.assertEqual(invalid["error"]["code"], "invalid")

    def test_package_filters_follow_source_and_installation_type(self):
        items = [{"name": "doc", "description": "Text editor"}, {"name": "text", "automatic": True},
                 {"name": "editor", "description": "Plain Text", "automatic": True, "orphan": True}]
        report = {"AUR": {"items": items, "error": ""}, "Pacman": {"items": [], "error": ""}}
        with patch.dict(os.environ, self.env, clear=True), \
                patch("luna_installer.control.actions.helper", return_value=json.dumps(report)):
            for reason, selected in [("explicit", items[:1]), ("dependency", items[1:]), ("orphan", items[2:])]:
                args = {"source": "AUR", "reason": reason, "filter": "text"}
                result = call(self.desktop, SCOPES, "packages.list", args)
                self.assertEqual(result, {"AUR": {"items": selected, "error": ""}})
            result = call(self.desktop, SCOPES, "packages.list", {"filter": "TEXT editor"})
            self.assertEqual(result["AUR"]["items"], [items[0], items[2]])

    def test_old_or_unregistered_actions_are_unavailable(self):
        for name in ("files.paste", "tailscale.legacy", "clipboard.unknown", "config.missing"):
            self.assertEqual(self.cli("run", name, "{}", code=1)["error"]["code"], "unknown")
            result, = self.mcp(SCOPES, [("run_action", {"action": name})])
            self.assertEqual(result["error"]["code"], -32602)

    def test_sensitive_actions_check_authority_before_launching(self):
        for operation, args, scope in [
            ("notifications.list", {}, "notifications"),
            ("notifications.activate", {"id": "a", "revision": "1", "confirm": True}, "menu"),
            ("tailscale.tool", {"command": "status", "confirm": True}, "tailscale-tools"),
            ("clamav.askAgent", {"evidence": {}, "expected": "prompt", "confirm": True}, "agent"),
        ]:
            with self.subTest(operation=operation):
                result, = self.mcp(set(SCOPES) - {scope}, [("run_action", {"action": operation, "arguments": args})])
                self.assertEqual(result["error"]["code"], -32602)
                self.assertEqual(call(self.desktop, set(SCOPES) - {scope}, operation, args)["error"]["code"], "permission")
        with patch("luna_installer.control.common.Context.session"), \
                patch("luna_installer.control.actions.native_call", return_value={"prompt": "new"}), \
                patch("luna_installer.control.actions.run") as run:
            self.assertEqual(call(self.desktop, SCOPES, "clamav.askAgent", {
                "evidence": {}, "expected": "old", "confirm": True})["error"]["code"], "conflict")
            run.assert_not_called()

    def test_process_view_uses_search_grouping_and_sorting_without_display(self):
        args = {"interval": 100, "grouped": True, "sort": "count", "descending": True}
        data = self.cli("resources", "processes", json.dumps(args))
        self.assertTrue(data["items"])
        counts = [row["count"] for row in data["items"]]
        self.assertEqual(counts, sorted(counts, reverse=True))
        result, = self.mcp(["devices"], [("run_action", {"action": "resources.processes",
                                            "arguments": {**args, "search": "absent-xp-process-2439587654321"}})])
        self.assertEqual(result["items"], [])

    def test_tailscale_rechecks_device_and_clears_dependent_preferences(self):
        before = {"relay-server-port": "", "exit-node": "node", "exit-node-allow-lan-access": True}
        after = {"relay-server-port": "0", "exit-node": "", "exit-node-allow-lan-access": False}
        args = {"changes": {"relay-server-port": 0, "exit-node": ""}}
        identity = '{"Self":{"ID":"one"}}'
        with patch("luna_installer.control.network.tailscale_settings", side_effect=[before, after]), \
                patch("luna_installer.control.network.run", side_effect=[identity, identity, ""]) as run:
            self.assertEqual(tailscale(None, "configure", args), after)
            self.assertEqual(run.call_args.args[0], ["tailscale", "set", "--relay-server-port=0",
                                                     "--exit-node=", "--exit-node-allow-lan-access=false"])
        with patch("luna_installer.control.network.tailscale_settings", return_value=before), \
                patch("luna_installer.control.network.run", side_effect=[identity, '{"Self":{"ID":"two"}}']) as run:
            with self.assertRaises(ControlError):
                tailscale(None, "configure", args)
            self.assertEqual(run.call_count, 2)

    def test_skill_registration_and_user_edits(self):
        journal = Journal(self.home)
        desktop = self.desktop
        self.assertEqual({s.name for s in desktop.skills}, {"omarchy-xp", "omarchy-xp-computer-use"})
        journal.directory.parent.mkdir(parents=True)
        journal.prepare()
        staged = journal.staged(desktop.plugin)
        staged.mkdir(parents=True)
        (staged / "luna.lua").touch()
        with patch("luna_installer.desktop.run"):
            desktop.prepare(journal, journal.directory, register_skill=True)
        paths = list(desktop.skills)
        desktop.preflight(paths, {})
        info = journal.begin(paths, desktop.shell, {})
        for skill in paths:
            skill.parent.mkdir(parents=True, exist_ok=True)
            journal.staged(skill).rename(skill)
        journal.verify(info)
        desktop.preflight(paths, info)
        with self.assertRaises(RuntimeError):
            desktop.preflight(paths, {})
        custom = paths[1] / "SKILL.md"
        custom.write_text("user copy")
        journal.restore(info)
        self.assertEqual(custom.read_text(), "user copy")
        self.assertFalse(paths[0].exists())
