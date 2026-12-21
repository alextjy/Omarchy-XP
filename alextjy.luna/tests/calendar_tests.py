"""Offline tests for the clock's all-day subscriptions and private cache."""
from datetime import date
import gzip
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

PLUGIN = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PLUGIN))
import holiday_feeds as feeds
import luna_calendar as helper


def calendar(*events):
    content = "".join(f"BEGIN:VEVENT\n{event}\nEND:VEVENT\n" for event in events)
    return f"BEGIN:VCALENDAR\nVERSION:2.0\n{content}END:VCALENDAR\n".encode()


FIRST = date(2026, 1, 1)
EXAMPLE = calendar("DTSTART;VALUE=DATE:20260101\nSUMMARY:New Year\nDESCRIPTION:personal")
LINK = "https://example.org/public/hidden-token.ics"


class HolidayTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        environment = patch.dict(os.environ, XDG_CONFIG_HOME=folder.name, XDG_CACHE_HOME=folder.name)
        environment.start()
        self.addCleanup(environment.stop)

    def test_localized_regions(self):
        self.assertEqual(helper.country_names(["TW"], "zh-TW"), {"TW": "台灣"})
        self.assertEqual(helper.country_names(["TW"], "zh-CN"), {"TW": "台湾"})
        self.assertIn("zh_tw.taiwan.official", feeds.google_url("TW", "zh-TW"))
        self.assertIn("zh_cn.china.official", feeds.google_url("CN", "zh-CN"))
        self.assertIn("en.usa.official", feeds.google_url("US", "en"))
        self.assertIn("en.saudiarabian.official", feeds.google_url("SA", "en"))
        self.assertIn("en.sa.official", feeds.google_url("ZA", "en"))
        self.assertIn("en.ke.official", feeds.google_url("KE", "en"))
        self.assertIn("es_419.mexican.official", feeds.google_url("MX", "es-MX"))
        self.assertEqual(feeds.google_url("ZA", "unknown"), feeds.google_url("ZA", "en"))

    def test_all_day_only_unfold_and_exclusive_end(self):
        raw = calendar(
            "DTSTART;VALUE=DATE:20251231\nDTEND;VALUE=DATE:20260103\n"
            "SUMMARY;LANGUAGE=zh:假期\\, A\\;B\\ncontinued\nBEGIN:VALARM\nSUMMARY:alarm\nEND:VALARM",
            "DTSTART:20260101T000000Z\nSUMMARY:personal",
            "DTSTART:20260101\nCLASS:PRIVATE\nSUMMARY:private",
            "DTSTART:20260101\nSUMMARY:cancelled\nSTATUS:CANCELLED",
            "DTSTART:20260101\nSUMMARY:Another day",
            "DTSTART:20260101\nSUMMARY:Another day",
        ).replace(b"\xe5\x81\x87", b"\xe5\r\n \x81\x87")
        self.assertEqual(feeds.visible_events(feeds.parse_calendar(raw), FIRST), {
            "2026-01-01": ["假期, A;B continued", "Another day"],
            "2026-01-02": ["假期, A;B continued"],
        })

    def test_apple_annual_rules_exclusions_and_rescheduled_events(self):
        raw = calendar(
            "DTSTART:20250120\nSUMMARY:Monday\nRRULE:FREQ=YEARLY;COUNT=5;BYDAY=3MO;BYMONTH=1",
            "DTSTART:20250101\nSUMMARY:Skipped\nRRULE:FREQ=YEARLY\nEXDATE:20260101",
            "DTSTART:20250105\nSUMMARY:Expired\nRRULE:FREQ=YEARLY;UNTIL=20251231",
            "DTSTART:20250101\nUID:abc\nSUMMARY:Original\nRRULE:FREQ=YEARLY;COUNT=2",
            "DTSTART:20260103\nUID:abc\nRECURRENCE-ID;VALUE=DATE:20260101\nSUMMARY:Moved\nDURATION:P2D",
            "DTSTART:20250130\nSUMMARY:Last\nRRULE:FREQ=YEARLY;BYDAY=-1TH;BYMONTH=1",
            "DTSTART:20240101\nSUMMARY:Done\nRRULE:FREQ=YEARLY;COUNT=2\nRDATE:20260131",
        )
        self.assertEqual(feeds.visible_events(feeds.parse_calendar(raw), FIRST), {
            "2026-01-03": ["Moved"], "2026-01-04": ["Moved"], "2026-01-19": ["Monday"],
            "2026-01-29": ["Last"], "2026-01-31": ["Done"],
        })

    def test_leap_date_and_same_date_overrides(self):
        raw = calendar(
            "DTSTART:20240229\nSUMMARY:Leap day\nRRULE:FREQ=YEARLY;COUNT=2",
            "DTSTART:20240224\nUID:day\nSUMMARY:Old\nRRULE:FREQ=YEARLY",
            "DTSTART:20280224\nUID:day\nRECURRENCE-ID:20280224\nSUMMARY:New",
        )
        events = feeds.parse_calendar(raw)
        self.assertEqual(feeds.visible_events(events, date(2028, 2, 1)), {
            "2028-02-24": ["New"], "2028-02-29": ["Leap day"],
        })
        self.assertNotIn("2032-02-29", feeds.visible_events(events, date(2032, 2, 1)))

    def test_https_redirect_limit_private_addresses_and_gzip(self):
        with patch.object(feeds.http.client, "HTTPSConnection") as connection:
            response = connection.return_value.getresponse.return_value
            response.status = 200
            response.read.return_value = gzip.compress(EXAMPLE)
            self.assertEqual(feeds.download(LINK), EXAMPLE)
            response.read.return_value = gzip.compress(b"x" * (feeds.MAX_BYTES + 1))
            with self.assertRaises(ValueError):
                feeds.download(LINK)
            response.status = 302
            response.getheader.return_value = "http://example.org/insecure"
            with self.assertRaises(ValueError):
                feeds.download(LINK)
            response.getheader.return_value = LINK
            with self.assertRaises(ValueError):
                feeds.download(LINK)
        for url in ("file:///etc/passwd", "http://example.org/", "https://example.org:555/"):
            with self.assertRaises(ValueError):
                feeds.download(url)
        with patch.object(feeds.socket, "create_connection") as dial:
            with self.assertRaises(OSError):
                feeds.connect(("127.0.0.1", 443), 1, None)
            dial.assert_not_called()

    def test_cache_stale_fallback_backoff_and_recovery(self):
        def request():
            return list(feeds.holidays([], "en", LINK, FIRST))

        with patch.object(feeds, "download", return_value=EXAMPLE) as download:
            reports = request()
            self.assertEqual(reports[0]["status"], "loading")
            expected = {"2026-01-01": ["New Year"]}
            self.assertEqual(reports[-1], {"events": expected, "status": ""})
            self.assertEqual(request(), [reports[-1]])
            download.assert_called_once_with(LINK)
        path = feeds.cache_path(LINK)
        self.assertNotIn("hidden-token", str(path) + path.read_text())
        self.assertNotIn("personal", path.read_text())
        self.assertEqual(path.stat().st_mode & 0o777, 0o600)
        record = json.loads(path.read_text())
        record["saved"] -= 2 * feeds.DAY
        record["checked"] = record["saved"]
        path.write_text(json.dumps(record))
        with patch.object(feeds, "download", return_value=b"<html>login</html>") as fetch:
            reports = request()
            self.assertEqual(reports[0]["events"], expected)
            self.assertEqual(reports[-1], {"events": expected, "status": "stale", "sources": [""]})
            self.assertEqual(request(), [reports[-1]])
            fetch.assert_called_once()
        path.write_bytes(b"broken")
        with patch.object(feeds, "download", return_value=EXAMPLE):
            self.assertEqual(request()[-1], {"events": expected, "status": ""})

    def test_sources_independent_on_partial_failure(self):
        with patch.object(feeds, "download", side_effect=[OSError(), EXAMPLE]):
            results = list(feeds.holidays(["CN", "TW"], "zh-TW", None, FIRST))
        self.assertEqual(results[-1], {
            "events": {"2026-01-01": ["TW · New Year"]}, "status": "failed", "sources": ["CN"],
        })
        with patch.object(feeds, "download") as fetch:
            self.assertEqual(list(feeds.holidays([], "en", None, FIRST)), [{"events": {}, "status": ""}])
            fetch.assert_not_called()

    def test_concurrent_failure_and_interrupted_write_preserve_success(self):
        with patch.object(feeds, "download", return_value=EXAMPLE):
            earlier = feeds.holidays([], "en", LINK, FIRST)
            next(earlier)
            success = list(feeds.holidays([], "en", LINK, FIRST))[-1]
        path = feeds.cache_path(LINK)
        saved = path.read_bytes()
        with patch.object(feeds, "download", side_effect=OSError()):
            self.assertEqual(list(earlier)[-1], success)
        with patch.object(Path, "replace", side_effect=OSError()):
            with self.assertRaises(OSError):
                feeds.atomic_write(path, "interrupted")
        self.assertEqual(path.read_bytes(), saved)
        self.assertEqual(list(path.parent.iterdir()), [path])

    def test_unsubscribe_while_refreshing_drops_late_result(self):
        helper.save_url(LINK)
        job = feeds.holidays([], "en", LINK, FIRST, helper.subscription_path())
        next(job)
        helper.save_url("")
        with patch.object(feeds, "download", return_value=EXAMPLE):
            self.assertEqual(list(job)[-1]["events"], {})
        self.assertFalse(feeds.cache_path(LINK).exists())

    def test_private_link_lifecycle_through_worker(self):
        def save(url):
            process = subprocess.run([sys.executable, "-B", PLUGIN / "luna_calendar.py"],
                                     input=json.dumps({"saveUrl": url}), text=True, capture_output=True)
            self.assertEqual(process.stdout + process.stderr, "")
            return process.returncode

        path = self.root / "omarchy/luna-calendar.url"
        self.assertEqual(save(LINK), 0)
        self.assertEqual(path.read_text().strip(), LINK)
        self.assertEqual(path.stat().st_mode & 0o777, 0o600)
        self.assertNotEqual(save("http://example.org/hidden-token.ics"), 0)
        self.assertEqual(path.read_text().strip(), LINK)
        with patch.object(feeds, "download", return_value=EXAMPLE):
            list(feeds.holidays([], "en", LINK, FIRST))
        self.assertEqual(save(""), 0)
        self.assertFalse(path.exists())
        self.assertFalse(feeds.cache_path(LINK).exists())
