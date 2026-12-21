"""Drive the actual stdio entry point with a private desktop and CLI."""
import fcntl
import json
import os
from pathlib import Path
import select
import subprocess
import tempfile
import time
import unittest


ROOT = Path(__file__).resolve().parents[1]


class McpTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.home = Path(scratch.name)
        self.theme = self.home / ".local/state/omarchy/current/theme.name"
        self.theme.parent.mkdir(parents=True)
        self.theme.write_text("omarchy-xp")
        self.permissions = self.home / "permissions"
        self.permissions.write_text('{"theme":false,"system":true}')
        self.position = self.home / "dock"
        self.position.write_text("bottom")
        self.program("omarchy-shell", """
test "$1 $2" = 'alextjy.luna mcp' || exit 1
case $3 in
  *access*) cat "$HOME/permissions" ;;
  *showIcons*) echo '{"settings":{"showIcons":{"current":true}}}' ;;
  *) exit 1 ;;
esac
""")
        self.program("omarchy", """
case "$*" in
  'dock position') cat "$HOME/dock" ;;
  'dock position top')
    touch "$HOME/started"
    while test -f "$HOME/hold"; do sleep 0.02; done
    echo 'Omarchy output'
    echo top > "$HOME/dock" ;;
  'dock position left') exit 0 ;;
  'dock position right') exit 1 ;;
  'theme list --folders') echo omarchy-xp; echo other; echo 'Blue Moon 2.0'; echo '../invalid' ;;
  'theme set other') echo other > "$HOME/.local/state/omarchy/current/theme.name" ;;
  'bar get omarchy.clock format') echo 'AP h:mm' ;;
  'hyprland workspace layout default')
    test "$WAYLAND_DISPLAY" = wayland-1 && test "$HYPRLAND_INSTANCE_SIGNATURE" = test || exit 1
    echo dwindle ;;
  'display text size') echo 'text size: 12 (default) px' ;;
  'powerprofiles list --active-state') printf 'power-saver\\t0\\nbalanced\\t1\\n' ;;
  'font current') exec sleep 20 ;;
  *) echo "$*" >> "$HOME/unexpected"; exit 2 ;;
esac
""")
        env = dict(HOME=str(self.home), XDG_RUNTIME_DIR=str(self.home), LANG="C.UTF-8",
                   PATH=f"{self.home}:/usr/bin", OMARCHY_PATH=str(self.home))
        self.server = subprocess.Popen([ROOT / "luna", "mcp", "--settings"], env=env, text=True,
                                       stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.addCleanup(self.close)
        self.sequence = 0

    def program(self, name, script):
        path = self.home / name
        path.write_text("#!/bin/sh\n" + script)
        path.chmod(0o700)

    def close(self):
        self.server.stdin.close()
        try:
            self.server.wait(timeout=6)
            self.assertEqual(self.server.stderr.read(), "")
            self.assertEqual(self.server.stdout.read(), "")
            self.assertEqual(self.server.returncode, 0)
        finally:
            if self.server.poll() is None:
                self.server.kill()
                self.server.wait()
            self.server.stdout.close()
            self.server.stderr.close()

    def send(self, method, params, **fields):
        message = dict(jsonrpc="2.0", method=method, params=params, **fields)
        self.server.stdin.write(json.dumps(message) + "\n")
        self.server.stdin.flush()

    def receive(self):
        self.assertTrue(select.select([self.server.stdout], [], [], 5)[0], "MCP response timed out")
        response = json.loads(self.server.stdout.readline())
        self.assertEqual(response["jsonrpc"], "2.0")
        return response

    def request(self, method, **params):
        self.sequence += 1
        self.send(method, params, id=self.sequence)
        response = self.receive()
        self.assertEqual(response["id"], self.sequence)
        return response

    def call(self, name, **args):
        return self.request("tools/call", name=name, arguments=args)["result"]

    def initialize(self):
        response = self.request("initialize", protocolVersion="2025-11-25", capabilities={},
                                clientInfo={"name": "test", "version": "1"})
        self.assertEqual(response["result"]["protocolVersion"], "2025-11-25")
        self.send("notifications/initialized", {})

    def test_discovery_and_malformed_requests(self):
        self.server.stdin.write("bad json\n")
        self.server.stdin.flush()
        self.assertEqual(self.receive()["error"]["code"], -32700)
        self.send("ping", {"value": float("nan")}, id=1)
        self.assertEqual(self.receive()["error"]["code"], -32700)
        version = "io.modelcontextprotocol/protocolVersion"
        error = self.request("server/discover", _meta={version: "unknown"})["error"]
        self.assertEqual(error["code"], -32022)
        meta = {version: "2026-07-28", "io.modelcontextprotocol/clientCapabilities": {}}
        self.assertIn(meta[version], self.request("server/discover", _meta=meta)["result"]["supportedVersions"])
        tools = self.request("tools/list", _meta=meta)["result"]
        self.assertEqual(tools["resultType"], "complete")
        self.assertEqual({tool["name"] for tool in tools["tools"]},
                         {"get_theme_settings", "get_omarchy_settings", "set_omarchy_setting"})
        self.assertEqual(self.request("tools/call", _meta=meta, name="unknown")["error"]["code"], -32602)
        self.assertEqual(self.request("unknown")["error"]["code"], -32601)

    def test_access_is_live_and_permissions_are_independent(self):
        self.initialize()
        self.assertTrue(self.call("set_theme_setting", key="showIcons", value=False)["isError"])
        theme = self.call("get_theme_settings", key="showIcons")["structuredContent"]
        self.assertFalse(theme["writable"])
        self.assertTrue(theme["settings"]["showIcons"]["current"])
        self.permissions.write_text('{"theme":true,"system":false}')
        self.assertTrue(self.call("set_omarchy_setting", key="dockPosition", value="top")["isError"])
        self.assertEqual(self.position.read_text(), "bottom")
        for state in ('{"error":"locked"}', '{"error":"disabled"}', '{"system":"yes"}', 'bad'):
            self.permissions.write_text(state)
            self.assertEqual(self.request("tools/list")["result"]["tools"], [])
            self.assertTrue(self.call("get_theme_settings", key="showIcons")["isError"])

    def test_language_follows_the_session(self):
        self.initialize()
        language = self.home / ".config/omarchy/language"
        language.parent.mkdir(parents=True)
        for code, word in (("zh-CN", "读取"), ("zh-TW", "讀取"), ("unknown", "Read")):
            language.write_text(code)
            tool = self.request("tools/list")["result"]["tools"][0]
            self.assertEqual(tool["name"], "get_theme_settings")
            self.assertIn(word, tool["description"])

    def test_commands_use_the_authorizing_desktop(self):
        self.initialize()
        session = {"WAYLAND_DISPLAY": "wayland-1", "HYPRLAND_INSTANCE_SIGNATURE": "test", "PATH": "/missing"}
        self.permissions.write_text(json.dumps({"theme": False, "system": True, "session": session}))
        result = self.call("get_omarchy_settings", key="workspace")
        self.assertEqual(result["structuredContent"]["settings"]["workspace"]["current"], "dwindle")
        self.assertNotIn("wayland-1", json.dumps(result))
        data = self.call("get_omarchy_settings", key="theme")["structuredContent"]
        self.assertEqual(data["settings"]["theme"]["choices"], ["omarchy-xp", "other", "Blue Moon 2.0"])

    def test_validate_serialize_and_verify_system_changes(self):
        self.initialize()
        for key in ("textSize", "profile", "clock"):
            item = self.call("get_omarchy_settings", key=key)["structuredContent"]["settings"][key]
            self.assertIn(item["current"], item["choices"])
        for key, value in (("dockPosition", "--help"), ("theme", "../other"), ("profile", "performance"),
                           ("textSize", "800"), ("unknown", "value"), ("dockPosition", "left"),
                           ("dockPosition", "right")):
            self.assertTrue(self.call("set_omarchy_setting", key=key, value=value)["isError"])
        self.assertFalse((self.home / "unexpected").exists())
        change = dict(key="dockPosition", value="top", expected="bottom")
        with (self.home / "omarchy-luna-install.lock").open("a") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            self.assertTrue(self.call("set_omarchy_setting", **change)["isError"])
        result = self.call("set_omarchy_setting", **change)["structuredContent"]
        self.assertEqual(result, {"key": "dockPosition", "previous": "bottom", "current": "top"})
        self.assertTrue(self.call("set_omarchy_setting", **change)["isError"])
        self.assertFalse(self.call("set_omarchy_setting", key="theme", value="other")["isError"])
        self.assertEqual(self.request("tools/list")["result"]["tools"], [])
        self.assertTrue(self.call("get_omarchy_settings", key="dockPosition")["isError"])

    def test_cancel_and_ignore_notifications(self):
        self.initialize()
        self.send("tools/call", {"name": "set_omarchy_setting", "arguments": {"key": "dockPosition", "value": "top"}})
        self.send("tools/call", {"name": "get_omarchy_settings", "arguments": {"key": "font"}}, id="slow")
        self.send("notifications/cancelled", {"requestId": "slow"})
        self.assertEqual(self.request("ping")["result"], {})
        result = self.call("get_omarchy_settings", key="dockPosition")
        self.assertEqual(result["structuredContent"]["settings"]["dockPosition"]["current"], "bottom")

    def test_cancel_keeps_a_dispatched_write_locked_until_completion(self):
        self.initialize()
        hold = self.home / "hold"
        hold.touch()
        try:
            args = {"key": "dockPosition", "value": "top"}
            self.send("tools/call", {"name": "set_omarchy_setting", "arguments": args}, id="write")
            deadline = time.monotonic() + 4
            while not (self.home / "started").exists():
                self.assertLess(time.monotonic(), deadline)
                time.sleep(0.01)
            self.send("notifications/cancelled", {"requestId": "write"})
            self.send("notifications/cancelled", {"requestId": "write"})
            self.assertEqual(self.request("ping")["result"], {})
            with (self.home / "omarchy-luna-install.lock").open("a") as lock:
                with self.assertRaises(BlockingIOError):
                    fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        finally:
            hold.unlink()
        result = self.call("get_omarchy_settings", key="dockPosition")
        self.assertEqual(result["structuredContent"]["settings"]["dockPosition"]["current"], "top")
