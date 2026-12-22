"""Widget CLI, reversible publication, shared data sources and offline previews."""
import base64
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from luna_installer import widget_data, widget_packages, widget_render, widgets
from luna_installer.desktop import Desktop
from luna_installer.journal import Journal
from luna_installer.lifecycle import revert

ROOT = Path(__file__).resolve().parents[1]


def renderer_available():
    if not shutil.which("bwrap") or not Path("/usr/lib/qt6/bin/qml").is_file():
        return False
    # Some build containers install Bubblewrap but prohibit nested user namespaces.
    probe = subprocess.run(["bwrap", "--unshare-all", "--ro-bind", "/", "/", "--", "/usr/bin/true"],
                           capture_output=True, timeout=10)
    return probe.returncode == 0


RENDERER = renderer_available()


class WidgetTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.home = Path(scratch.name)
        self.env = {"HOME": str(self.home), "XDG_CONFIG_HOME": str(self.home / ".config"),
                    "XDG_CACHE_HOME": str(self.home / ".cache"), "TMPDIR": str(self.home)}
        self.enterContext(patch.dict(os.environ, self.env))
        self.package = self.home / "desk"
        self.path = self.home / ".config/omarchy/luna-widgets.json"

    def cli(self, *args, fail=False, stdin=None):
        result = subprocess.run([ROOT / "luna", "widget", *args], text=True, capture_output=True,
                                input=stdin, cwd=self.home, timeout=25)
        if fail:
            self.assertNotEqual(result.returncode, 0)
            self.assertNotIn("Traceback", result.stderr)
            return result.stderr
        self.assertEqual(result.returncode, 0, result.stderr)
        if result.stdout.startswith("{"):
            return json.loads(result.stdout)
        return result.stdout.strip()

    def test_placement_and_concurrent_edits(self):
        self.assertEqual(len(self.cli("list")["catalog"]), 8)
        self.assertFalse(self.path.exists())
        self.cli("place", "luna.note", "--key", "a", "--screen", "DP-1", "--position", "50", "70")
        self.cli("place", "luna.note", "--key", "a", fail=True)
        copy = self.cli("duplicate", "a")["selected"]
        with ThreadPoolExecutor(max_workers=3) as executor:
            jobs = [executor.submit(self.cli, "set", "a", "-", stdin='{"options":{"text":"α\\nβ"}}'),
                    executor.submit(self.cli, "settings", '{"locked":true,"style":"glass"}'),
                    executor.submit(self.cli, "set", copy, '{"anchor":"center","size":[215,180]}')]
            for job in jobs:
                job.result()
        result = self.cli("list")
        first, second = result["instances"]
        self.assertEqual(first["options"], {"text": "α\nβ"})
        self.assertEqual(first["position"], [50, 70])
        self.assertEqual(second["options"], {})
        self.assertIsNone(second["position"])
        self.assertEqual(second["size"], [215, 180])
        self.assertTrue(result["settings"]["locked"])
        self.cli("set", copy, '{"size":[1,2]}', fail=True)
        self.cli("settings", '{"network":"true"}', fail=True)
        self.assertEqual(self.cli("list"), result)
        self.assertEqual(self.cli("remove", copy)["instances"], [first])

    def test_corrupt_state_is_protected(self):
        self.path.parent.mkdir(parents=True)
        for text in ("{", '{"version":true}', '{"version":1.0}'):
            with self.subTest(text=text):
                self.path.write_text(text)
                self.cli("place", "luna.music", fail=True)
                self.assertEqual(self.path.read_text(), text)

    def test_countdown_discards_late_alarm(self):
        self.cli("place", "luna.countdown", "--key", "tea", "--options", '{"deadline":2}')
        self.cli("expire", "tea", "1")
        self.assertEqual(self.cli("list")["instances"][0]["options"]["deadline"], 2)
        with patch("luna_installer.widgets.subprocess.run") as notify:
            args = type("Alarm", (), dict(action="expire", key="tea", deadline=2))
            widgets.Registry().save(args)
            widgets.Registry().save(args)
            notify.assert_called_once()
        self.assertEqual(self.cli("list")["instances"][0]["options"]["remaining"], 0)

    def test_skill_ownership(self):
        skill = self.home / ".agents/skills/luna-make-widget/SKILL.md"
        self.assertEqual(self.cli("skill", "install")["skill"], "installed")
        self.assertEqual(self.cli("skill", "install")["skill"], "installed")
        self.assertTrue(skill.read_text().startswith("---\nname: luna-make-widget"))
        self.cli("skill", "remove")
        self.assertFalse(skill.exists())
        self.cli("skill", "install")
        skill.write_text("edited by user")
        self.cli("skill", "install", fail=True)
        self.assertEqual(self.cli("skill", "remove")["skill"], "external")
        self.assertEqual(skill.read_text(), "edited by user")

    def test_theme_uninstall_keeps_user_layout_and_removes_managed_skill(self):
        self.cli("place", "luna.note", "--options", '{"text":"keep me"}')
        self.cli("skill", "install")
        journal = Journal(self.home)
        desktop = Desktop(ROOT, self.home)
        with (patch.object(desktop, "check_integrations"), patch.object(desktop, "deactivate"),
              patch("luna_installer.lifecycle.uninstall_boot"), patch("luna_installer.lifecycle.Components")):
            revert(desktop, journal, {"phase": "installed", "changes": {}, "original": {}, "uninstall_widgets": True})
        result = self.cli("list")
        self.assertEqual(result["skill"], "missing")
        self.assertEqual(result["instances"][0]["options"]["text"], "keep me")

    def test_offline_weather_cache_and_calendar(self):
        self.assertEqual(widget_data.lunar_month("2026-02")["days"][16], [1, 1, 0])
        location = {"results": [{"name": "Taipei", "country_code": "TW", "latitude": 25, "longitude": 121}]}
        conditions = {"current": {"temperature_2m": 21, "weather_code": 2, "relative_humidity_2m": 50},
                      "daily": {"temperature_2m_max": [24], "temperature_2m_min": [19]}}
        with patch.object(widget_data, "request", side_effect=[location, conditions]) as fetch:
            self.assertTrue(widget_data.weather("Taipei", False)["offline"])
            self.assertEqual(widget_data.weather("Taipei", True)["low"], 19)
            self.assertEqual(widget_data.weather("Taipei", True)["place"], "Taipei")
            self.assertEqual(fetch.call_count, 2)
        with patch.object(widget_data.time, "time", return_value=0), patch.object(widget_data, "request", side_effect=OSError):
            self.assertTrue(widget_data.weather("Taipei", True)["stale"])

    def test_templates_and_invalid_package(self):
        for template in widget_packages.TEMPLATES:
            path = self.home / template
            widget_packages.create(path, template)
            self.assertEqual(widget_packages.manifest(path)["template"], template)
        self.cli("create", self.package)
        for code in ("en", "zh-CN", "zh-TW"):
            labels = json.loads((self.package / "i18n" / (code + ".json")).read_text())
            self.assertTrue(labels["greeting"])
        (self.package / "link").symlink_to(self.package / "Widget.qml")
        self.cli("install", self.package, fail=True)
        self.assertFalse(self.path.exists())

    def test_feed_requires_permission_and_respects_offline_mode(self):
        self.cli("create", self.package)
        manifest = self.package / "manifest.json"
        doc = json.loads(manifest.read_text())
        doc["feed"] = "https://example.org/status"
        manifest.write_text(json.dumps(doc))
        self.cli("install", self.package, fail=True)
        with patch.object(widget_data, "request", return_value={"count": 2}) as fetch:
            def load():
                return {"value": widget_data.request(doc["feed"])}
            self.assertTrue(widget_data.cached_request(doc["feed"], 900, False, load)["offline"])
            for _ in range(2):
                self.assertEqual(widget_data.cached_request(doc["feed"], 900, True, load)["value"]["count"], 2)
            fetch.assert_called_once()

    def test_source_names_addresses_and_limits(self):
        widget_packages.create(self.package, "custom")
        path = self.package / "manifest.json"
        base = json.loads(path.read_text())
        for bad in ({"sources": ["processes"]}, {"localFiles": ["../queue"]}, {"localFiles": ["queue", "queue"]},
                    {"localFiles": ["queue"], "feeds": {"queue": "https://example.org"}},
                    {"feeds": {"system": "https://example.org"}}, {"providerInput": "sources"},
                    {"localInterval": 4}, {"localInterval": True},
                    {"feeds": {f"item{i}": "https://example.org" for i in range(5)}}):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                path.write_text(json.dumps({**base, **bad}))
                widget_packages.manifest(self.package)
        for url in ("http://example.org", "file:///etc/passwd", "https://token@example.org/",
                    "https://example.org:99999", "https://[::1]/test", "https://127.0.0.1",
                    "https://169.254.169.254", "https://localhost", "https://a.example/\r\n"):
            with self.subTest(url=url), self.assertRaises(ValueError):
                widget_packages.feed_url(url)
        private = [(2, 1, 6, "", ("10.0.0.1", 443))]
        with (patch.object(widget_data.socket, "getaddrinfo", return_value=private),
              patch.object(widget_data.socket, "create_connection") as connect):
            with self.assertRaises(OSError):
                widget_data.public_socket("example.org", 443)
            connect.assert_not_called()
        for raw in (b"NaN", b"1e999", b"{" + b" " * 65535 + b"}", b"{"):
            with self.assertRaises(ValueError):
                widget_data.decode_value(raw)

    def test_local_files_are_bounded_and_confined(self):
        folder = self.home / ".local/share/omarchy-xp/widget-data"
        folder.mkdir(parents=True)
        file = folder / "queue.json"
        self.assertTrue(widget_data.local_file("queue")["error"])
        file.write_text('{"jobs": 4}')
        self.assertEqual(widget_data.local_file("queue")["value"], {"jobs": 4})
        file.write_bytes(b" " * 65536 + b"[]")
        self.assertTrue(widget_data.local_file("queue")["error"])
        file.unlink()
        file.symlink_to(folder.parent / "data.json")
        (folder.parent / "data.json").write_text('{"private":true}')
        self.assertTrue(widget_data.local_file("queue")["error"])

    def test_mixed_feeds_share_cache_and_fail_independently(self):
        ready = "https://example.org/ready"
        missing = "https://example.org/missing"
        spec = {"feeds": {"first": ready, "second": missing, "copy": ready},
                "sources": ["system", "battery"], "interval": 60}
        values = {"system": {"cpu": 3}, "media": {"trackTitle": "private"}}

        def download(url):
            if url == missing:
                raise TimeoutError
            return {"tasks": 5}

        def read():
            return widget_data.collect(spec, {}, widgets.DEFAULTS, values)

        with patch.object(widget_data, "request", side_effect=download) as get:
            with ThreadPoolExecutor(max_workers=2) as pool:
                first, second = pool.submit(read), pool.submit(read)
                first, second = first.result(), second.result()
            self.assertEqual(first, second)
            self.assertEqual(get.call_count, 2)
            self.assertEqual(first["first"]["value"], {"tasks": 5})
            self.assertEqual(first["copy"], first["first"])
            self.assertTrue(first["second"]["error"])
            self.assertEqual(first["system"]["value"], values["system"])
            self.assertTrue(first["battery"]["unavailable"])
            self.assertNotIn("media", first)
            offline = widget_data.collect(spec, {}, dict(widgets.DEFAULTS, network=False), values)
            self.assertTrue(offline["first"]["offline"])
            self.assertEqual(offline["first"]["value"], first["first"]["value"])
            self.assertEqual(get.call_count, 2)
            get.side_effect = OSError
            with patch.object(widget_data.time, "time", return_value=first["first"]["updated"] + 61):
                stale = read()["first"]
            self.assertTrue(stale["stale"])
            self.assertEqual(stale["value"], {"tasks": 5})

    @unittest.skipUnless(RENDERER, "needs working Bubblewrap namespaces and Qt Quick")
    def test_isolated_sources_preview_provider_and_permissions(self):
        widget_packages.create(self.package, "custom")
        path = self.package / "manifest.json"
        spec = json.loads(path.read_text())
        url = "https://example.org/jobs"
        spec.update(sources=["system", "media"], feeds={"jobs": url}, localFiles=["queue"],
                    provider="provider.py", providerInput="sources", localInterval=10)
        path.write_text(json.dumps(spec))
        (self.package / "provider.py").write_text(
            'import json, sys\n'
            'data = json.load(sys.stdin)\n'
            'sources = data["sources"]\n'
            'def value(name, key):\n'
            '    return sources[name].get("value", {}).get(key, 0)\n'
            'print(json.dumps({"total": value("jobs", "active") + value("queue", "pending"),\n'
            '    "cpu": value("system", "cpu"), "label": data["options"].get("label")}))\n')
        (self.package / "Widget.qml").write_text(
            'import QtQuick\nText { required property var api\n'
            'text: api.payload.total + " / " + (api.sources.system.value?.cpu ?? 0) }\n')
        samples = self.home / "samples.json"
        samples.write_text('{"system":{"cpu":21},"jobs":{"active":2},"queue":{"pending":3}}')
        self.assertEqual(widget_render.preview_sources(spec, samples)["jobs"]["value"], {"active": 2})
        self.cli("preview", self.package, "--samples", samples)
        self.assertIn("--allow-feeds", self.cli("install", self.package, fail=True))
        installed = self.cli("install", self.package, "--allow-feeds")["catalog"][-1]
        self.assertTrue(installed["isolated"])
        self.assertNotIn("source", installed)
        self.assertEqual(installed["sources"], spec["sources"])
        self.cli("place", "local.desk", "--key", "mixed", "--options", '{"label":"Jobs"}')
        folder = self.home / ".local/share/omarchy-xp/widget-data"
        folder.mkdir()
        (folder / "queue.json").write_text('{"pending":4}')
        widget_data.cached_request(url, 900, True, lambda: {"value": {"active": 7}})

        def snapshot():
            return self.cli("data", "mixed", "--snapshot", "-", stdin='{"system":{"cpu":12}}\n')

        self.assertEqual(snapshot()["payload"], {"total": 11, "cpu": 12, "label": "Jobs"})
        self.assertIn("image", self.cli("frame", "mixed", "--snapshot", '{"system":{"cpu":12}}'))
        self.cli("set", "mixed", '{"network":false}')
        local = snapshot()
        self.assertEqual(local["payload"]["total"], 4)
        self.assertEqual(local["sources"]["jobs"], {"disabled": True})
        self.cli("set", "mixed", '{"network":true,"localData":false}')
        remote = snapshot()
        self.assertEqual(remote["payload"]["total"], 7)
        self.assertEqual(remote["payload"]["cpu"], 0)
        self.assertTrue(remote["sources"]["queue"]["disabled"])
        self.cli("set", "mixed", '{"localData":true}')
        self.cli("settings", '{"localData":false,"network":false}')
        paused = snapshot()
        self.assertTrue(paused["sources"]["jobs"]["offline"])
        self.assertTrue(paused["sources"]["system"]["disabled"])

    @unittest.skipUnless(RENDERER, "needs working Bubblewrap namespaces and Qt Quick")
    def test_custom_example_edit_preview_publish_and_update(self):
        def control(action, **params):
            data = subprocess.check_output([ROOT / "luna", "run", "widget." + action, "-", "--json"],
                                           text=True, input=json.dumps(params), cwd=self.home, timeout=25)
            return json.loads(data)

        self.assertEqual(self.cli("create", "desk"), "desk")
        source = self.package / "Widget.qml"
        original = source.read_text()
        self.cli("create", "desk", fail=True)
        self.assertEqual(source.read_text(), original)
        labels = self.package / "i18n/zh-TW.json"
        labels.write_text(json.dumps({"name": "今日", "greeting": "早安"}))
        edited = original.replace("pixels: 22", "pixels: 18")
        source.write_text(edited)
        self.assertEqual(self.cli("validate", "desk"), "local.desk")
        preview = control("preview", target=str(self.package), language="zh-TW", size=[144, 108])
        self.assertEqual(preview["id"], "local.desk")
        self.assertEqual(preview["template"], "custom")
        png = base64.b64decode(preview["image"].split(",")[1])
        self.assertEqual(struct.unpack_from(">II", png, 16), (144, 108))
        self.assertFalse(self.path.exists())
        self.assertFalse(list(self.home.glob("*.png")))
        first = control("install", directory=str(self.package), expected=preview["digest"])
        self.assertEqual(first["installedId"], preview["id"])
        self.assertTrue(first["catalog"][-1]["isolated"])
        key = control("place", id=first["installedId"])["selected"]
        self.cli("set", key, '{"options":{"label":"Studio"}}')
        self.assertTrue(control("frame", key=key)["image"].startswith("data:image/png;base64,"))
        source.write_text(original.replace('widget.api.t("greeting")', '"Luna"'))
        stale = subprocess.run([ROOT / "luna", "run", "widget.install", "-"], cwd=self.home, text=True,
                               input=json.dumps({"directory": str(self.package), "expected": preview["digest"],
                                                 "trust": True, "confirm": True}), capture_output=True, timeout=25)
        self.assertEqual(stale.returncode, 1)
        self.assertEqual(self.cli("list")["catalog"], first["catalog"])
        updated = control("install", directory=str(self.package))
        self.assertEqual(updated["instances"][0]["options"]["label"], "Studio")
        revision = updated["catalog"][-1]["revision"]
        self.assertEqual((widgets.Registry().base / revision / "Widget.qml").read_text(), source.read_text())
        restored = control("rollback", id=first["installedId"])
        self.assertEqual(restored["catalog"][-1]["revision"], first["catalog"][-1]["revision"])
        self.assertEqual(control("uninstall", id=first["installedId"], confirm=True)["instances"], [])
        self.assertTrue(source.exists())

    @unittest.skipUnless(RENDERER, "needs working Bubblewrap namespaces and Qt Quick")
    def test_package_preview_and_rollback(self):
        self.cli("create", self.package)
        manifest = self.package / "manifest.json"
        doc = json.loads(manifest.read_text())
        doc["provider"] = "provider.py"
        manifest.write_text(json.dumps(doc))
        (self.package / "provider.py").write_text('import json, sys\nprint(json.dumps(json.load(sys.stdin)))\n')
        self.cli("validate", self.package)
        self.cli("install", self.package)
        self.cli("place", "local.desk", "--key", "demo", "--options", '{"label":"Test"}')
        self.assertEqual(self.cli("data", "demo"), {"label": "Test"})
        self.assertTrue(self.cli("frame", "demo")["image"].startswith("data:image/png;base64,"))
        doc["version"] = "2.0"
        manifest.write_text(json.dumps(doc))
        (self.package / "Settings.qml").write_text("import QtQuick\nItem { required property var api }")
        current = self.cli("install", self.package, "--trust")
        self.assertIn("source", current["catalog"][-1])
        self.assertIn("settingsSource", current["catalog"][-1])
        self.assertEqual(self.cli("install", self.package, "--trust"), current)
        (self.package / "Widget.qml").write_text("import QtQuick\nItem { broken syntax }")
        self.cli("install", self.package, fail=True)
        self.assertEqual(self.cli("list")["catalog"], current["catalog"])
        self.assertTrue(self.cli("rollback", "local.desk")["catalog"][-1]["isolated"])
        self.assertEqual(self.cli("list")["instances"][0]["options"]["label"], "Test")
        self.assertEqual(self.cli("uninstall", "local.desk")["instances"], [])
        self.assertTrue(manifest.exists())

    @unittest.skipUnless(RENDERER, "needs working Bubblewrap namespaces and Qt Quick")
    def test_repair_preserves_last_working_widget_and_local_edits(self):
        self.cli("create", self.package)
        first = self.cli("install", self.package)["catalog"][-1]
        manifest = self.package / "manifest.json"
        doc = json.loads(manifest.read_text())
        doc["version"] = "2.0"
        manifest.write_text(json.dumps(doc))
        second = self.cli("install", self.package)["catalog"][-1]
        edited = widgets.Registry().base / second["revision"] / "Widget.qml"
        edited.write_text("local edits")
        self.assertTrue(self.cli("list")["catalog"][-1]["broken"])
        repaired = self.cli("install", self.package)["catalog"][-1]
        self.assertTrue(repaired["rollback"])
        restored = self.cli("rollback", "local.desk")["catalog"][-1]
        self.assertEqual(restored["revision"], first["revision"])
        self.assertEqual(edited.read_text(), "local edits")
        current = widgets.Registry().base / restored["revision"]
        (current / "Widget.qml").unlink()
        recovered = self.cli("rollback", "local.desk")["catalog"][-1]
        self.assertEqual(recovered["revision"], repaired["revision"])
        self.assertFalse(recovered["rollback"])

    @unittest.skipUnless(RENDERER, "needs working Bubblewrap namespaces and Qt Quick")
    def test_every_builtin_renders(self):
        from PIL import Image
        for identifier, spec in widget_packages.BUILTINS.items():
            with self.subTest(identifier=identifier):
                path = self.cli("preview", identifier, "--language", "zh-TW", "--size", *map(str, spec["minimumSize"]))
                with Image.open(path) as preview:
                    self.assertEqual(list(preview.size), spec["minimumSize"])
                    colors = preview.crop((10, 32, preview.width - 10, preview.height - 10)).convert("RGB")
                    self.assertGreater(len(colors.getcolors(100000)), 10)
