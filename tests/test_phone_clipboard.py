"""Check the clipboard wire protocol without contacting a real tailnet."""
import asyncio
from collections import deque
import json
import socket
import unittest
from unittest.mock import patch

from luna_installer.control import phone_clipboard as bridge
from luna_installer.control.common import ControlError


class PhoneClipboardTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.status = {"TUN": False, "Self": {"TailscaleIPs": ["fd7a::1", "100.75.0.1"]},
                       "Peer": {"key": {"ID": "phone", "OS": "android", "Online": True}}}

    def test_identity_matches_online_android_node(self):
        host = "100.75.0.1"
        self.assertEqual(bridge.endpoint(self.status), (host, "127.0.0.1"))
        self.assertEqual(bridge.endpoint(dict(self.status, TUN=True)), (host, host))
        peer = ("127.0.0.1", 45000)
        with patch.object(bridge, "status", return_value=self.status), patch.object(bridge, "run") as whois:
            whois.return_value = '{"Node":{"StableID":"phone"}}'
            bridge.verify_peer(peer, host)
            self.assertIn("127.0.0.1:45000", whois.call_args.args[0])
            for change in ({"Online": False}, {"OS": "linux"}, {"ID": "other"}):
                with patch.dict(self.status["Peer"]["key"], change), self.assertRaises(ControlError):
                    bridge.verify_peer(peer, host)
            whois.return_value = "{}"
            with self.assertRaises(ControlError):
                bridge.verify_peer(peer, host)

    def test_byte_limit_and_type(self):
        self.assertTrue(bridge.valid_text("🚀" * 32768))
        for text in ("🚀" * 32769, "a\0b", "", None, 1, {"text": "abc"}):
            self.assertFalse(bridge.valid_text(text))

    async def test_only_paired_phone_can_exchange_text(self):
        with socket.create_server(("127.0.0.1", 0)) as listener, patch("builtins.print"), \
                patch.object(bridge.secrets, "randbelow", return_value=42), \
                patch.object(bridge, "verify_peer", side_effect=[ControlError("permission"), None]) as verify:
            listener.setblocking(False)
            pairing = asyncio.create_task(bridge.pair(listener, "100.75.0.1"))
            for attempt, code in enumerate(["00000000", "00000042", "00000042"]):
                phone, output = await asyncio.open_connection(*listener.getsockname(), limit=bridge.LINE_LIMIT)
                self.addCleanup(output.close)
                output.write(json.dumps({"code": code}).encode() + b"\n")
                await output.drain()
                if attempt < 2:
                    self.assertEqual(await asyncio.wait_for(phone.read(), timeout=2), b"")
            reader, writer = await asyncio.wait_for(pairing, timeout=2)
            self.addCleanup(writer.close)
            self.assertEqual(verify.call_count, 2)

        text = "手机\n剪贴板 🚀"
        source = asyncio.StreamReader()
        source.feed_data(b'""\n' + json.dumps(text).encode() + b"\n")
        source.feed_eof()
        incoming = deque()
        await bridge.send_changes(source, writer, incoming)
        packet = await asyncio.wait_for(phone.readline(), timeout=2)
        self.assertEqual(json.loads(packet), {"text": text})
        output.write(packet + b'{"text":"truncated"}')
        output.write_eof()
        with patch.object(bridge, "copy_text") as deliver, self.assertRaises(ControlError):
            await bridge.receive_changes(reader, incoming)
        deliver.assert_awaited_once_with(text)
        source = asyncio.StreamReader()
        source.feed_data(json.dumps(text).encode() + b"\n")
        source.feed_eof()
        await bridge.send_changes(source, writer, incoming)
        self.assertFalse(incoming)
