"""Public, all-day holiday subscriptions for the 42 civil dates in the clock."""

from calendar import isleap, monthrange
from contextlib import contextmanager
from datetime import date, timedelta
import fcntl
import gzip
import hashlib
import http.client
from io import BytesIO
import ipaddress
import json
import os
from pathlib import Path
import re
import socket
import time
from urllib.parse import quote, urljoin, urlsplit
import zlib

from luna_state import atomic_write

# The other Google public holiday calendars use lowercase ISO alpha-2.
# Checked against the calendars' X-WR-CALNAME, including SA / ZA.
GOOGLE_IDS = {
    "AT": "austrian", "AU": "australian", "BG": "bulgarian", "BR": "brazilian",
    "CA": "canadian", "CN": "china", "CZ": "czech", "DE": "german", "DK": "danish",
    "ES": "spain", "FI": "finnish", "FR": "french", "GB": "uk", "GR": "greek",
    "HK": "hong_kong", "HR": "croatian", "HU": "hungarian", "ID": "indonesian",
    "IE": "irish", "IL": "jewish", "IN": "indian", "IT": "italian", "JP": "japanese",
    "KR": "south_korea", "LT": "lithuanian", "LV": "latvian", "MX": "mexican",
    "MY": "malaysia", "NL": "dutch", "NO": "norwegian", "NZ": "new_zealand",
    "PH": "philippines", "PL": "polish", "PT": "portuguese", "RO": "romanian",
    "RU": "russian", "SA": "saudiarabian", "SE": "swedish", "SG": "singapore",
    "SI": "slovenian", "SK": "slovak", "TR": "turkish", "TW": "taiwan",
    "UA": "ukrainian", "US": "usa", "VN": "vietnamese", "ZA": "sa",
}
GOOGLE_LANGUAGES = {
    "ar": "ar", "bn": "bn", "es-MX": "es_419", "fr": "fr", "hi": "hi",
    "id": "id", "pt": "pt_pt", "pt-BR": "pt_br", "ur": "ur",
    "zh-CN": "zh_cn", "zh-TW": "zh_tw",
}

MAX_BYTES = 2 * 1024 * 1024
MAX_TITLES_PER_DAY = 24
DAY = 86400
RETRY = 15 * 60
PROXY_RANGE = ipaddress.ip_network("198.18.0.0/15")


def google_url(code, language):
    locale = GOOGLE_LANGUAGES.get(language, "en")
    calendar = GOOGLE_IDS.get(code, code.lower())
    return (f"https://calendar.google.com/calendar/ical/{locale}.{calendar}."
            "official%23holiday%40group.v.calendar.google.com/public/basic.ics")


def connect(address, timeout, source_address):
    # Reuse the resolved address for the connection. DNS proxies such as
    # Mihomo can return benchmarking addresses for public HTTPS hosts.
    host, port = address
    failure = OSError("address")
    for *_, target in socket.getaddrinfo(host, port, type=socket.SOCK_STREAM):
        ip = ipaddress.ip_address(target[0])
        if ip.is_multicast or not (ip.is_global or ip in PROXY_RANGE):
            continue
        try:
            return socket.create_connection((str(ip), port), timeout, source_address)
        except OSError as error:
            failure = error
    raise failure


def checked_url(url):
    parts = urlsplit(url)
    if (parts.scheme != "https" or not parts.hostname or parts.username is not None
            or parts.port not in (None, 443) or parts.fragment or "\\" in url
            or len(url) > 4096 or any(ch.isspace() or ord(ch) < 32 for ch in url)):
        raise ValueError("URL")
    return parts


def download(url):
    for _ in range(4):
        parts = checked_url(url)
        # Bind the socket to a checked address, retaining the original hostname
        # for certificate verification, SNI and Host. Check every redirect too.
        connection = http.client.HTTPSConnection(parts.hostname, timeout=6)
        connection._create_connection = connect
        try:
            path = (parts.path or "/") + ("?" + parts.query if parts.query else "")
            target = quote(path, safe="/:?#[]@!$&'()*+,;=%")
            connection.request("GET", target, headers={"Accept": "text/calendar", "Accept-Encoding": "gzip"})
            response = connection.getresponse()
            if response.status in (301, 302, 303, 307, 308) and response.getheader("Location"):
                url = urljoin(url, response.getheader("Location"))
                continue
            if response.status != 200:
                raise OSError("HTTP")
            content = response.read(MAX_BYTES + 1)
            if len(content) > MAX_BYTES:
                raise ValueError("size")
            if content.startswith(b"\x1f\x8b"):
                with gzip.GzipFile(fileobj=BytesIO(content)) as compressed:
                    content = compressed.read(MAX_BYTES + 1)
            if len(content) > MAX_BYTES:
                raise ValueError("size")
            return content
        finally:
            connection.close()
    raise ValueError("redirects")


def parse_calendar(data):
    # RFC 5545 folds octets, sometimes in the middle of a UTF-8 character.
    data = re.sub(rb"\r?\n[ \t]", b"", data).decode("utf-8-sig").strip()
    lines = data.splitlines()
    if not lines or lines[0].upper() != "BEGIN:VCALENDAR" or lines[-1].upper() != "END:VCALENDAR":
        raise ValueError("calendar")
    events = []
    overrides = {}
    stack = []
    fields = {}
    for line in lines:
        # A colon inside a quoted parameter (e.g. ALTREP="https://…") is
        # part of the parameter, not the start of the property value.
        field = re.match(r'([^;:]+)(?:;(?:[^":]|"[^"]*")*)?:(.*)', line)
        if not field:
            continue
        key, value = field[1].upper(), field[2]
        if key == "BEGIN":
            stack.append(value.upper())
            if len(stack) > 8:
                raise ValueError("nesting")
            if stack[-1] == "VEVENT":
                fields = {}
        elif key == "END":
            if not stack or stack.pop() != value.upper():
                raise ValueError("component")
            if value.upper() == "VEVENT":
                uid = fields.pop("UID", "")
                recurrence = fields.pop("RECURRENCE-ID", "")
                if uid and recurrence:
                    overrides.setdefault(uid, []).append(recurrence)
                if fields.pop("STATUS", "").upper() == "CANCELLED":
                    continue
                if fields.pop("CLASS", "PUBLIC").upper() != "PUBLIC":
                    continue
                if "DTSTART" not in fields:
                    raise ValueError("start")
                if "T" in fields["DTSTART"]:  # Timed appointments are not holidays.
                    continue
                title = re.sub(r"\\([nN,;\\])", lambda m: " " if m[1] in "nN" else m[1], fields.get("SUMMARY", ""))
                fields["SUMMARY"] = " ".join(title.split())[:256]
                if fields["SUMMARY"]:
                    events.append(("" if recurrence else uid, fields))
        elif stack == ["VCALENDAR", "VEVENT"]:
            if key in ("EXDATE", "RDATE"):
                fields.setdefault(key, []).extend(value.split(","))
            elif key in ("UID", "CLASS", "STATUS", "RECURRENCE-ID", "SUMMARY", "DTSTART", "DTEND", "DURATION", "RRULE"):
                fields[key] = value
    if stack or len(events) > 4096:
        raise ValueError("events")
    # A moved or cancelled exception suppresses the original occurrence.
    # Discard UIDs, attendees, descriptions, links and alarms before caching.
    for uid, fields in events:
        if uid in overrides:
            fields.setdefault("EXDATE", []).extend(overrides.pop(uid))
    return [fields for _, fields in events]


def yearly_selectors(rule, start):
    months = set(map(int, rule["BYMONTH"].split(","))) if "BYMONTH" in rule else set()
    month_days = set(map(int, rule["BYMONTHDAY"].split(","))) if "BYMONTHDAY" in rule else set()
    if any(not 1 <= m <= 12 for m in months) or any(not 1 <= abs(d) <= 31 for d in month_days):
        raise ValueError("month or day")
    weekdays = {}
    if "BYDAY" in rule:
        for token in rule["BYDAY"].split(","):
            match = re.fullmatch(r"([+-]?[0-9]{1,2})?(MO|TU|WE|TH|FR|SA|SU)", token)
            if not match:
                raise ValueError("weekday")
            ordinal = int(match[1] or 0)
            if match[1] and not 1 <= abs(ordinal) <= 53:
                raise ValueError("weekday ordinal")
            weekday = ("MO", "TU", "WE", "TH", "FR", "SA", "SU").index(match[2])
            weekdays.setdefault(weekday, set()).add(ordinal)
    if not month_days and not weekdays:
        months = months or {start.month}
        month_days = {start.day}
    return months, month_days, weekdays


def year_offsets(january, months, month_days, weekdays):
    """Combine the selectors as sets of zero-based days within the year."""
    dates = set()
    spans = []
    if months or month_days:
        for month in months or range(1, 13):
            first = (date(january.year, month, 1) - january).days
            end = first + monthrange(january.year, month)[1]
            spans.append((first, end))
            for day in month_days:
                offset = first + day - 1 if day > 0 else end + day
                if first <= offset < end:
                    dates.add(offset)
    if not weekdays:
        return sorted(dates)

    # RFC 5545 §3.3.10: ordinal weekdays apply to each specified month,
    # or to the entire year in the absence of BYMONTH.
    if not months:
        spans = [(0, 365 + isleap(january.year))]
    matches = set()
    for first, end in spans:
        first_weekday = (january.weekday() + first) % 7
        for weekday, ordinals in weekdays.items():
            days = range(first + (weekday - first_weekday) % 7, end, 7)
            if 0 in ordinals:
                matches.update(days)
            else:
                for index, day in enumerate(days):
                    if index + 1 in ordinals or index - len(days) in ordinals:
                        matches.add(day)
    return sorted(dates & matches if month_days else matches)


def yearly_occurrences(recurrence, start, first, last):
    if not recurrence or start >= last:
        return
    try:
        rule = dict(pair.split("=", 1) for pair in recurrence.upper().split(";"))
        if rule.get("FREQ") != "YEARLY" or rule.keys() - {
            "FREQ", "BYMONTH", "BYMONTHDAY", "BYDAY", "INTERVAL", "UNTIL", "COUNT", "WKST"
        }:
            return
        interval = int(rule.get("INTERVAL", 1))
        if "UNTIL" in rule:
            last = min(last, date.fromisoformat(rule["UNTIL"][:8]))
        possible_days = (last - start).days
        remaining = int(rule["COUNT"]) - 1 if "COUNT" in rule else possible_days
        if interval < 1 or remaining < 1 or last < first:
            return
        selectors = yearly_selectors(rule, start)
    except ValueError:
        # Keep explicit dates and other events, including in existing caches.
        return

    years = range(start.year, last.year + 1, interval)
    skipped = len(range(start.year, first.year, interval))
    if skipped >= len(years):
        return

    # A year has only 14 possible layouts, regardless of the age of the feed.
    layouts = {}

    def matches(year):
        january = date(year, 1, 1)
        layout = january.weekday(), isleap(year)
        if layout not in layouts:
            layouts[layout] = year_offsets(january, *selectors)
        offsets = layouts[layout]
        if year == start.year:
            # DTSTART already counted, even if an old feed disagrees with its rule.
            elapsed = (start - january).days
            return [offset for offset in offsets if offset > elapsed]
        return offsets

    if skipped and remaining < possible_days:
        remaining -= len(matches(start.year))
        # After the partial first year, every 400 interval steps repeat
        # the same Gregorian calendar, even for a non-unit INTERVAL.
        history = years[1:skipped]
        for index, year in enumerate(history[:400]):
            if remaining <= 0:
                return
            remaining -= len(matches(year)) * len(history[index::400])

    for year in years[skipped:]:
        if remaining <= 0:
            return
        january = date(year, 1, 1)
        lower, upper = (first - january).days, (last - january).days
        offsets = matches(year)
        for offset in offsets[:remaining]:
            if lower <= offset <= upper:
                yield january + timedelta(days=offset)
        remaining -= len(offsets)


def visible_events(events, first):
    last = first + timedelta(days=41)
    grid = [(first + timedelta(days=i)).isoformat() for i in range(42)]
    result = {}
    for event in events:
        if not isinstance(event, dict) or not isinstance(event.get("SUMMARY"), str):
            raise ValueError("event")
        start = date.fromisoformat(event["DTSTART"])
        # All-day DTEND is exclusive, including across a month or year boundary.
        if "DTEND" in event:
            length = (date.fromisoformat(event["DTEND"]) - start).days
        else:
            duration = re.fullmatch(r"P(\d+)([DW])", event.get("DURATION", "P1D"))
            length = int(duration[1]) * (7 if duration[2] == "W" else 1) if duration else 1
        if length < 1 or length > 366:
            raise ValueError("duration")
        # A start before the grid can still cover its first day.
        earliest = date.fromordinal(max(1, first.toordinal() - length + 1))
        included = map(date.fromisoformat, event.get("RDATE", []))
        starts = {day for day in included if earliest <= day <= last}
        excluded = set(event.get("EXDATE", []))
        # Validate explicit dates even when a full grid needs no more expansion.
        if len(result) == len(grid) and all(len(names) == MAX_TITLES_PER_DAY for names in result.values()):
            continue
        if earliest <= start <= last:
            starts.add(start)
        starts.update(yearly_occurrences(event.get("RRULE"), start, earliest, last))
        covered = 0
        for occurrence in sorted(starts):
            if excluded and occurrence.isoformat().replace("-", "") in excluded:
                continue
            # Overlapping spans of this event need only visit each cell once.
            offset = (occurrence - first).days
            for day in grid[max(covered, offset):offset + length]:
                names = result.setdefault(day, [])
                title = event["SUMMARY"]
                if len(names) < MAX_TITLES_PER_DAY and title not in names:
                    names.append(title)
            covered = offset + length
            if covered >= len(grid):
                break
    return result


def cache_directory():
    return Path(os.getenv("XDG_CACHE_HOME") or Path.home() / ".cache") / "alextjy.luna-calendar"


def cache_path(url):
    return cache_directory() / (hashlib.sha256(url.encode()).hexdigest() + ".json")


def read_cache(path, now, first, previous=None):
    try:
        if path.parent.is_symlink() or path.is_symlink() or path.stat().st_size > 2 * MAX_BYTES:
            raise ValueError("size")
        record = json.loads(path.read_bytes())
        if not isinstance(record["events"], list) or len(record["events"]) > 4096:
            raise ValueError("cache")
        if not 0 <= record["saved"] <= record["checked"] <= now:
            raise ValueError("age")
        if previous and record == previous[0]:
            return previous
        return record, visible_events(record["events"], first)
    except (OSError, ValueError, AttributeError, KeyError, TypeError, OverflowError, RecursionError):
        return previous or ({"saved": 0, "checked": 0, "events": []}, {})


@contextmanager
def cache_lock(directory):
    # Serialize only publication and removal. Reads are atomic and network
    # access on another screen never holds the lock.
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    fd = os.open(directory, os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)


def subscribed(subscription, path):
    if subscription is None:
        return True
    try:
        return cache_path(subscription.read_text().strip()) == path
    except (OSError, ValueError):
        return False


def save_cache(path, record, days, first, subscription):
    with cache_lock(path.parent):
        if not subscribed(subscription, path):
            return None
        if path.exists():
            current, cached = read_cache(path, time.time(), first)
            if (current["saved"], current["checked"]) > (record["saved"], record["checked"]):
                return current, cached
        atomic_write(path, json.dumps(record, ensure_ascii=False))
    return record, days


def feed_status(record, now):
    saved, checked = record["saved"], record["checked"]
    if now - saved >= DAY and now - checked >= RETRY:
        return "loading"
    if saved < checked:
        return "stale" if saved else "failed"
    return "empty" if saved and not record["events"] else ""


def report(feeds, now):
    days = {}
    issues = {"loading": [], "failed": [], "stale": [], "empty": []}
    for code, (record, events) in feeds.items():
        status = feed_status(record, now)
        if status:
            issues[status].append(code)
        for day, names in events.items():
            target = days.setdefault(day, [])
            for name in names:
                label = f"{code} · {name}" if code and len(feeds) > 1 else name
                if label not in target and len(target) < 64:
                    target.append(label)
    if issues["loading"]:
        return {"events": days, "status": "loading"}
    for status, codes in issues.items():
        if codes:
            return {"events": days, "status": status, "sources": codes}
    return {"events": days, "status": ""}


def refresh(address, first, previous, subscription):
    path = cache_path(address)
    if not subscribed(subscription, path):
        return None
    # Another screen may have refreshed this source while earlier feeds were downloading.
    checked = time.time()
    record, days = read_cache(path, checked, first, previous)
    if feed_status(record, checked) != "loading":
        return record, days
    try:
        events = parse_calendar(download(address))
        days = visible_events(events, first)
        record = {"events": events, "saved": checked, "checked": checked}
    except (OSError, ValueError, OverflowError, EOFError, http.client.HTTPException, zlib.error):
        record = {**record, "checked": checked}
    try:
        return save_cache(path, record, days, first, subscription)
    except OSError:
        # A read-only cache still allows a live result for a current subscription.
        return (record, days) if subscribed(subscription, path) else None


def holidays(codes, language, url, first, subscription=None):
    sources = {code: google_url(code, language) for code in codes}
    if url:
        sources[""] = url
    # One expiry cutoff per grid. A source already shown as fresh cannot become
    # pending halfway through the request while other sources finish.
    opened = time.time()
    feeds = {code: read_cache(cache_path(address), opened, first) for code, address in sources.items()}
    yield report(feeds, opened)
    for code, address in sources.items():
        if code not in feeds or feed_status(feeds[code][0], opened) != "loading":
            continue
        result = refresh(address, first, feeds[code], subscription if not code else None)
        if result is None:
            del feeds[code]
        else:
            feeds[code] = result
        # A regional refresh can outlive a private subscription, even when
        # its cached events were fresh enough to skip refresh altogether.
        if "" in feeds and not subscribed(subscription, cache_path(url)):
            del feeds[""]
        yield report(feeds, opened)
