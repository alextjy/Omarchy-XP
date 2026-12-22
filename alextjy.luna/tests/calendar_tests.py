"""Offline tests for the clock's all-day subscriptions and private cache."""
from datetime import date, timedelta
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
            "DTSTART:20250106\nSUMMARY:First\nRRULE:FREQ=YEARLY;BYDAY=+1MO;BYMONTH=1",
            "DTSTART:20250101\nSUMMARY:Skipped\nRRULE:FREQ=YEARLY\nEXDATE:20260101",
            "DTSTART:20250105\nSUMMARY:Expired\nRRULE:FREQ=YEARLY;UNTIL=20251231",
            "DTSTART:20250101\nUID:abc\nSUMMARY:Original\nRRULE:FREQ=YEARLY;COUNT=2",
            "DTSTART:20260103\nUID:abc\nRECURRENCE-ID;VALUE=DATE:20260101\nSUMMARY:Moved\nDURATION:P2D",
            "DTSTART:20250130\nSUMMARY:Last\nRRULE:FREQ=YEARLY;BYDAY=-1TH;BYMONTH=1",
            "DTSTART:20240101\nSUMMARY:Done\nRRULE:FREQ=YEARLY;COUNT=2\nRDATE:20260131",
        )
        self.assertEqual(feeds.visible_events(feeds.parse_calendar(raw), FIRST), {
            "2026-01-03": ["Moved"], "2026-01-04": ["Moved"], "2026-01-05": ["First"], "2026-01-19": ["Monday"],
            "2026-01-29": ["Last"], "2026-01-31": ["Done"],
        })

    def test_quoted_parameter_is_not_part_of_the_cached_title(self):
        raw = calendar('DTSTART;VALUE=DATE:20260101\n'
                       'SUMMARY;ALTREP="https://example.org/info:1";LANGUAGE=en:Holiday: "Day One"')
        with patch.object(feeds, "download", return_value=raw):
            report = list(feeds.holidays([], "en", LINK, FIRST))[-1]
        self.assertEqual(report["events"], {"2026-01-01": ['Holiday: "Day One"']})
        self.assertNotIn("example.org", feeds.cache_path(LINK).read_text())

    def test_yearly_lists_expand_when_paging_the_cached_calendar(self):
        raw = calendar(
            "DTSTART:20250501\nSUMMARY:Market\nRRULE:FREQ=YEARLY;BYMONTH=5,9;BYMONTHDAY=1",
            "DTSTART:20250701\nSUMMARY:Fair\nRRULE:FREQ=YEARLY;BYMONTH=7;BYMONTHDAY=1,2\nRDATE:20260103",
            "DTSTART:20250101\nSUMMARY:New Year\nRRULE:FREQ=YEARLY",
        )
        with patch.object(feeds, "download", return_value=raw) as fetch:
            spring = list(feeds.holidays([], "en", LINK, date(2025, 5, 1)))
            self.assertEqual(spring[-1]["events"], {"2025-05-01": ["Market"]})
            autumn = list(feeds.holidays([], "en", LINK, date(2025, 9, 1)))
            self.assertEqual(autumn, [{"events": {"2025-09-01": ["Market"]}, "status": ""}])
            winter = list(feeds.holidays([], "en", LINK, FIRST))
            self.assertEqual(winter, [{"events": {"2026-01-01": ["New Year"], "2026-01-03": ["Fair"]},
                                       "status": ""}])
            summer = list(feeds.holidays([], "en", LINK, date(2026, 7, 1)))
            self.assertEqual(summer, [{"events": {"2026-07-01": ["Fair"], "2026-07-02": ["Fair"]},
                                       "status": ""}])
            fetch.assert_called_once_with(LINK)

    def test_yearly_count_uses_unique_valid_dates_from_dtstart_in_interval_years(self):
        raw = calendar("DTSTART:20250131\nSUMMARY:Fair\n"
                       "RRULE:FREQ=YEARLY;BYMONTH=3,2,1,1;BYMONTHDAY=31,1,-1,1;COUNT=6;INTERVAL=2")
        events = feeds.parse_calendar(raw)
        self.assertEqual(feeds.visible_events(events, date(2025, 1, 1)), {
            "2025-01-31": ["Fair"], "2025-02-01": ["Fair"],
        })
        self.assertEqual(feeds.visible_events(events, date(2025, 2, 22)), {
            "2025-02-28": ["Fair"], "2025-03-01": ["Fair"], "2025-03-31": ["Fair"],
        })
        self.assertEqual(feeds.visible_events(events, FIRST), {})
        self.assertEqual(feeds.visible_events(events, date(2027, 1, 1)), {"2027-01-01": ["Fair"]})

    def test_weekday_lists_use_month_ordinals_and_intersect_month_days(self):
        raw = calendar(
            "DTSTART:20250105\nSUMMARY:Open\nRRULE:FREQ=YEARLY;BYMONTH=1,2;BYDAY=SU,+1MO,-1FR,1SU",
            "DTSTART:20250106\nSUMMARY:First week\nRRULE:FREQ=YEARLY;BYDAY=MO,TU;BYMONTHDAY=1,2,3,4,5,6,7",
            "DTSTART:20250106\nSUMMARY:Sixth\nRRULE:FREQ=YEARLY;BYMONTH=1;BYDAY=1MO;BYMONTHDAY=6",
        )
        self.assertEqual(feeds.visible_events(feeds.parse_calendar(raw), FIRST), {
            "2026-01-04": ["Open"], "2026-01-05": ["Open", "First week"], "2026-01-06": ["First week"],
            "2026-01-11": ["Open"], "2026-01-18": ["Open"], "2026-01-25": ["Open"], "2026-01-30": ["Open"],
            "2026-02-01": ["Open"], "2026-02-02": ["Open", "First week"], "2026-02-03": ["First week"],
            "2026-02-08": ["Open"],
        })

    def test_yearly_weekday_ordinals_without_month_count_from_both_ends_of_year(self):
        raw = calendar("DTSTART:20240101\nSUMMARY:Special\nRRULE:FREQ=YEARLY;BYDAY=1MO,+6MO,-1TH,-53TH,53TH")
        events = feeds.parse_calendar(raw)
        self.assertEqual(feeds.visible_events(events, FIRST), {
            "2026-01-01": ["Special"], "2026-01-05": ["Special"], "2026-02-09": ["Special"],
        })
        self.assertEqual(feeds.visible_events(events, date(2026, 12, 1)), {
            "2026-12-31": ["Special"], "2027-01-04": ["Special"],
        })

    def test_month_days_without_month_cover_each_month_after_the_first_date(self):
        raw = calendar("DTSTART:20251231\nSUMMARY:Boundary\nRRULE:FREQ=YEARLY;BYMONTHDAY=1,-1;COUNT=4")
        self.assertEqual(feeds.visible_events(feeds.parse_calendar(raw), FIRST), {
            "2026-01-01": ["Boundary"], "2026-01-31": ["Boundary"], "2026-02-01": ["Boundary"],
        })

    def test_yearly_until_includes_last_start_and_its_remaining_days(self):
        raw = calendar(
            "DTSTART:20241230\nDURATION:P4D\nSUMMARY:Break\n"
            "RRULE:FREQ=YEARLY;BYMONTH=1,12;BYMONTHDAY=2,30;UNTIL=20260102",
            "DTSTART:20221231\nSUMMARY:Eve\nDURATION:P2D\n"
            "RRULE:FREQ=YEARLY;BYMONTH=12,10;INTERVAL=3;UNTIL=20251231T235959Z",
        )
        self.assertEqual(feeds.visible_events(feeds.parse_calendar(raw), FIRST), {
            "2026-01-01": ["Break", "Eve"], "2026-01-02": ["Break"], "2026-01-03": ["Break"],
            "2026-01-04": ["Break"], "2026-01-05": ["Break"],
        })

    def test_exclusions_and_overrides_do_not_extend_yearly_count(self):
        raw = calendar(
            "DTSTART:20251231\nUID:fair\nSUMMARY:Fair\n"
            "RRULE:FREQ=YEARLY;BYMONTH=12,1;BYMONTHDAY=31,1,2,3,4,5;COUNT=5\n"
            "EXDATE:20260101\nRDATE:20260101,20260102,20260106",
            "UID:fair\nRECURRENCE-ID:20260102\nSTATUS:CANCELLED",
            "UID:fair\nRECURRENCE-ID:20260103\nDTSTART:20260107\nSUMMARY:Moved",
        )
        self.assertEqual(feeds.visible_events(feeds.parse_calendar(raw), FIRST), {
            "2026-01-04": ["Fair"], "2026-01-06": ["Fair"], "2026-01-07": ["Moved"],
        })

    def test_worker_reads_old_rules_without_losing_dates_to_invalid_selectors(self):
        events = [
            {"SUMMARY": "Market", "DTSTART": "20250101", "RRULE": "FREQ=YEARLY;BYMONTH=1;BYMONTHDAY=1,3"},
            {"SUMMARY": "Other", "DTSTART": "20260102"},
        ]
        for selector in ("BYMONTH=1,13", "BYMONTHDAY=1,0", "BYDAY=TH,54MO", "BYDAY=0TH",
                         "INTERVAL=0", "COUNT=bad", "UNTIL=20260230", "BYSETPOS=1"):
            events.append({"SUMMARY": selector, "DTSTART": "20250101", "RDATE": ["20260104"],
                           "RRULE": "FREQ=YEARLY;" + selector})
        path = feeds.cache_path(LINK)
        path.parent.mkdir()
        path.write_text(json.dumps({"saved": 100000, "checked": 100000, "events": events}))
        with (patch.object(feeds.time, "time", return_value=100001),
              patch.object(feeds, "download", side_effect=OSError()) as fetch,
              patch.object(helper, "publish") as publish):
            helper.main({"countries": [], "url": LINK, "start": "2026-01-01"})
            fetch.assert_not_called()
            publish.assert_called_once_with({"events": {
                "2026-01-01": ["Market"], "2026-01-02": ["Other"], "2026-01-03": ["Market"],
                "2026-01-04": [event["SUMMARY"] for event in events[2:]],
            }, "status": ""})

    def test_dense_yearly_history_counts_past_days_and_merges_overlapping_spans(self):
        daily = "RRULE:FREQ=YEARLY;BYDAY=MO,TU,WE,TH,FR,SA,SU"
        raw = calendar(
            f"DTSTART:00010101\nSUMMARY:Last\n{daily};COUNT={FIRST.toordinal()}",
            f"DTSTART:00010101\nSUMMARY:Open\nDURATION:P366D\n{daily}",
        )
        expected = {(FIRST + timedelta(days=i)).isoformat(): ["Open"] for i in range(42)}
        expected["2026-01-01"] = ["Last", "Open"]
        self.assertEqual(feeds.visible_events(feeds.parse_calendar(raw), FIRST), expected)

    def test_interval_count_across_gregorian_cycles_ends_on_leap_day(self):
        # The 673 interval years before 2020 include 673 March dates and 163 leap days.
        raw = calendar("DTSTART:00010329\nSUMMARY:Last\n"
                       "RRULE:FREQ=YEARLY;BYMONTH=2,3;BYMONTHDAY=29;INTERVAL=3;COUNT=837")
        self.assertEqual(feeds.visible_events(feeds.parse_calendar(raw), date(2020, 2, 20)),
                         {"2020-02-29": ["Last"]})

    def test_full_grid_keeps_first_titles_and_checks_later_dates_before_caching(self):
        entries = [f"DTSTART:20260101\nSUMMARY:{i}\nDURATION:P6W\nRRULE:FREQ=YEARLY" for i in range(25)]
        events = feeds.parse_calendar(calendar(*entries))
        expected = [str(i) for i in range(24)]
        self.assertEqual(feeds.visible_events(events, FIRST),
                         {(FIRST + timedelta(days=i)).isoformat(): expected for i in range(42)})
        events[-1]["RDATE"] = ["20260230"]
        with self.assertRaises(ValueError):
            feeds.visible_events(events, FIRST)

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

    def test_worker_refresh_and_retry_boundaries(self):
        reports = []

        def request(now):
            reports.clear()
            with patch.object(feeds.time, "time", return_value=now), patch.object(helper, "publish", reports.append):
                helper.main({"countries": ["US"], "start": FIRST.isoformat()})
            return [report["status"] for report in reports]

        start = 2 * feeds.DAY
        expiry = start + feeds.DAY
        retry = expiry + feeds.RETRY
        with patch.object(feeds, "download", side_effect=[EXAMPLE, OSError(), calendar()]) as fetch:
            self.assertEqual(request(start), ["loading", ""])
            self.assertEqual(request(expiry - 1), [""])
            self.assertEqual(request(expiry), ["loading", "stale"])
            self.assertEqual(request(retry - 1), ["stale"])
            self.assertEqual(reports[0]["events"], {"2026-01-01": ["New Year"]})
            self.assertEqual(request(retry), ["loading", "empty"])
            self.assertEqual(request(retry + 1), ["empty"])
            self.assertEqual(fetch.call_count, 3)

    def test_queued_sources_reuse_success_and_backoff_from_another_screen(self):
        job = feeds.holidays(["US", "CA"], "en", None, FIRST)
        self.assertEqual(next(job)["status"], "loading")
        with patch.object(feeds, "download", side_effect=[EXAMPLE, OSError()]):
            fresh = list(feeds.holidays(["US", "CA"], "en", None, FIRST))[-1]
        with patch.object(feeds, "download", return_value=calendar()) as fetch:
            self.assertEqual(list(job)[-1], fresh)
            fetch.assert_not_called()

    def test_concurrent_failure_and_interrupted_write_preserve_success(self):
        def interrupted(address):
            with patch.object(feeds, "download", return_value=EXAMPLE):
                list(feeds.holidays([], "en", address, FIRST))
            raise OSError()

        with patch.object(feeds, "download", side_effect=interrupted):
            result = list(feeds.holidays([], "en", LINK, FIRST))[-1]
        self.assertEqual(result, {"events": {"2026-01-01": ["New Year"]}, "status": ""})
        path = feeds.cache_path(LINK)
        saved = path.read_bytes()
        with patch.object(Path, "replace", side_effect=OSError()):
            with self.assertRaises(OSError):
                feeds.atomic_write(path, "interrupted")
        self.assertEqual(path.read_bytes(), saved)
        self.assertEqual(list(path.parent.iterdir()), [path])

    def test_unsubscribe_during_region_refresh_drops_cached_private_events(self):
        helper.save_url(LINK)
        path = helper.subscription_path()
        with patch.object(feeds, "download", return_value=EXAMPLE):
            list(feeds.holidays([], "en", LINK, FIRST, path))
        job = feeds.holidays(["US"], "en", LINK, FIRST, path)
        self.assertEqual(next(job)["events"], {"2026-01-01": ["New Year"]})
        helper.save_url("")
        with patch.object(feeds, "download", return_value=calendar("DTSTART:20260102\nSUMMARY:Regional")):
            self.assertEqual(list(job), [{"events": {"2026-01-02": ["Regional"]}, "status": ""}])

    def test_unsubscribe_while_queued_skips_download(self):
        helper.save_url(LINK)
        job = feeds.holidays([], "en", LINK, FIRST, helper.subscription_path())
        next(job)
        helper.save_url("")
        with patch.object(feeds, "download", return_value=EXAMPLE) as fetch:
            self.assertEqual(list(job), [{"events": {}, "status": ""}])
            fetch.assert_not_called()
        self.assertFalse(feeds.cache_path(LINK).exists())

    def test_unsubscribe_while_refreshing_drops_late_result(self):
        def unsubscribe(address):
            helper.save_url("")
            return EXAMPLE

        helper.save_url(LINK)
        with patch.object(feeds, "download", side_effect=unsubscribe) as fetch:
            reports = list(feeds.holidays([], "en", LINK, FIRST, helper.subscription_path()))
            fetch.assert_called_once_with(LINK)
        self.assertEqual(reports[-1], {"events": {}, "status": ""})
        self.assertFalse(feeds.cache_path(LINK).exists())

    def test_read_only_cache_keeps_live_results_only_for_current_subscription(self):
        helper.save_url(LINK)
        path = helper.subscription_path()
        with patch.object(feeds, "cache_lock", side_effect=OSError()):
            with patch.object(feeds, "download", return_value=EXAMPLE):
                current = list(feeds.holidays([], "en", LINK, FIRST, path))[-1]
            self.assertEqual(current["events"], {"2026-01-01": ["New Year"]})

            def replace(address):
                path.write_text("https://example.org/replacement.ics\n")
                return EXAMPLE

            with patch.object(feeds, "download", side_effect=replace):
                replaced = list(feeds.holidays([], "en", LINK, FIRST, path))[-1]
            self.assertEqual(replaced, {"events": {}, "status": ""})

    def test_cleanup_failure_keeps_original_subscription_for_retry(self):
        path = helper.subscription_path()
        old = feeds.cache_path(LINK)
        unlink = Path.unlink

        def deny_removal(target, **options):
            if target == old:
                raise PermissionError()
            unlink(target, **options)

        for replacement in ("", "https://example.org/replacement.ics"):
            with self.subTest(replacement=replacement):
                helper.main({"saveUrl": LINK})
                with patch.object(feeds, "download", return_value=EXAMPLE):
                    list(feeds.holidays([], "en", LINK, FIRST, path))
                with patch.object(Path, "unlink", deny_removal), self.assertRaises(PermissionError):
                    helper.main({"saveUrl": replacement})
                self.assertEqual(path.read_text().strip(), LINK)
                self.assertTrue(old.exists())
                helper.main({"saveUrl": replacement})
                self.assertFalse(old.exists())
                self.assertEqual(path.read_text().strip() if path.exists() else "", replacement)

    def test_interrupted_subscription_replacement_keeps_only_the_active_cache(self):
        child = """
import os, sys
import luna_calendar as helper
import luna_state
write = luna_state.atomic_write
def interrupt(path, content):
    if path == helper.subscription_path():
        if sys.argv[1] == 'after':
            write(path, content)
        os._exit(81)
    write(path, content)
luna_state.atomic_write = interrupt
helper.save_url('https://example.org/replacement.ics')
"""
        for step in ("before", "after"):
            with self.subTest(interruption=step):
                helper.save_url(LINK)
                old = feeds.cache_path(LINK)
                old.parent.mkdir(exist_ok=True)
                old.write_text("previous")
                child_result = subprocess.run([sys.executable, "-B", "-c", child, step], cwd=PLUGIN,
                                              timeout=5, capture_output=True)
                self.assertEqual(child_result.returncode, 81, child_result.stderr)
                pending = old.parent / "retiring"
                self.assertEqual(pending.read_text(), old.name)
                self.assertTrue(old.exists())
                with patch.object(helper, "publish"):
                    helper.main({"countries": [], "start": "2026-01-01"})
                self.assertFalse(pending.exists())
                self.assertEqual(old.exists(), step == "before")
                self.assertEqual(helper.subscription_path().read_text().strip() == LINK, step == "before")
                helper.save_url("")
                self.assertFalse(old.exists())

    def test_cache_cleanup_rejects_paths_outside_the_cache(self):
        helper.save_url(LINK)
        folder = feeds.cache_directory()
        folder.mkdir(exist_ok=True)
        personal = folder.parent / "personal"
        personal.write_text("keep")
        (folder / "retiring").write_text("../personal")
        with self.assertRaises(OSError):
            helper.save_url("")
        self.assertEqual(personal.read_text(), "keep")
        self.assertEqual(helper.subscription_path().read_text().strip(), LINK)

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
        self.assertEqual(path.parent.stat().st_mode & 0o777, 0o700)
        self.assertNotEqual(save("http://example.org/hidden-token.ics"), 0)
        self.assertEqual(path.read_text().strip(), LINK)
        raw = calendar("DTSTART:20250101\nSUMMARY:元旦\nRRULE:FREQ=YEARLY")
        with patch.object(feeds, "download", return_value=raw):
            list(feeds.holidays([], "en", LINK, FIRST, path))
        cache = feeds.cache_path(LINK)
        self.assertEqual(cache.parent.stat().st_mode & 0o777, 0o700)
        self.assertEqual(cache.stat().st_mode & 0o777, 0o600)
        with patch.object(Path, "replace", side_effect=OSError()):
            with self.assertRaises(OSError):
                helper.save_url("https://example.org/other.ics")
        self.assertEqual(path.read_text().strip(), LINK)
        self.assertEqual(list(path.parent.iterdir()), [path])
        request = {"url": LINK, "countries": [], "start": "2026-01-01"}
        process = subprocess.run([sys.executable, "-B", PLUGIN / "luna_calendar.py"],
                                 input=json.dumps(request), text=True, capture_output=True, check=True)
        self.assertEqual(process.stderr, "")
        self.assertEqual(json.loads(process.stdout), {"events": {"2026-01-01": ["元旦"]}, "status": ""})
        self.assertEqual(save(""), 0)
        self.assertFalse(path.exists())
        self.assertFalse(cache.exists())
