"""Public, all-day holiday subscriptions for the 42 civil dates in the clock."""

from calendar import monthrange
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
import tempfile
import time
from urllib.parse import quote, urljoin, urlsplit
import zlib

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
        key, _, value = line.partition(":")
        key = key.split(";", 1)[0].upper()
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


def anniversary(start, year, rule):
    """The fixed-date and nth-weekday yearly rules used by Apple holidays."""
    month = int(rule.get("BYMONTH", start.month))
    last = monthrange(year, month)[1]
    if "BYDAY" in rule:
        weekday = re.fullmatch(r"(-?[1-5])(MO|TU|WE|TH|FR|SA|SU)", rule["BYDAY"])
        if not weekday:
            return None
        number = int(weekday[1])
        target = ("MO", "TU", "WE", "TH", "FR", "SA", "SU").index(weekday[2])
        if number > 0:
            day = 1 + (target - date(year, month, 1).weekday()) % 7 + (number - 1) * 7
        else:
            day = last - (date(year, month, last).weekday() - target) % 7 + (number + 1) * 7
    else:
        day = int(rule.get("BYMONTHDAY", start.day))
        if day < 0:
            day += last + 1
    return date(year, month, day) if 1 <= day <= last else None


def occurrences(event, start, first, last):
    yield start
    for included in event.get("RDATE", []):
        yield date.fromisoformat(included)
    rule = dict(pair.split("=", 1) for pair in event.get("RRULE", "").upper().split(";") if "=" in pair)
    if rule.get("FREQ") != "YEARLY" or rule.keys() - {
        "FREQ", "BYMONTH", "BYMONTHDAY", "BYDAY", "INTERVAL", "UNTIL", "COUNT", "WKST"
    }:
        return
    interval = max(1, int(rule.get("INTERVAL", 1)))
    until = date.fromisoformat(rule.get("UNTIL", "99991231")[:8])
    # Missing dates (e.g. February 29) do not consume COUNT. Unbounded
    # rules only need to check years that can overlap the visible grid.
    remaining = int(rule.get("COUNT", 9999)) - 1
    year = start.year + interval
    if "COUNT" not in rule and year < first.year - 1:
        earliest = first.year - 1
        year = earliest + (start.year - earliest) % interval
    while remaining > 0 and year <= min(last.year, until.year):
        current = anniversary(start, year, rule)
        if current and current <= until:
            remaining -= 1
            yield current
        year += interval


def visible_events(events, first):
    last = first + timedelta(days=41)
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
        excluded = set(event.get("EXDATE", []))
        for occurrence in occurrences(event, start, first, last):
            if occurrence > last or occurrence.strftime("%Y%m%d") in excluded:
                continue
            end = min(last, occurrence + timedelta(days=length - 1))
            day = max(first, occurrence)
            while day <= end:
                names = result.setdefault(day.isoformat(), [])
                title = event["SUMMARY"]
                if title not in names and len(names) < 24:
                    names.append(title)
                day += timedelta(days=1)
    return result


def cache_path(url):
    root = Path(os.getenv("XDG_CACHE_HOME") or Path.home() / ".cache") / "alextjy.luna-calendar"
    return root / (hashlib.sha256(url.encode()).hexdigest() + ".json")


def read_cache(path, now, first):
    try:
        if path.parent.is_symlink() or path.is_symlink() or path.stat().st_size > 2 * MAX_BYTES:
            raise ValueError("size")
        record = json.loads(path.read_bytes())
        if not isinstance(record["events"], list) or len(record["events"]) > 4096:
            raise ValueError("cache")
        if not 0 <= record["saved"] <= record["checked"] <= now:
            raise ValueError("age")
        return record, visible_events(record["events"], first)
    except (OSError, ValueError, AttributeError, KeyError, TypeError, OverflowError, RecursionError):
        return {"saved": 0, "checked": 0, "events": []}, {}


def atomic_write(path, content):
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent, delete=False) as handle:
            temporary = Path(handle.name)
            handle.write(content)
        temporary.replace(path)
    finally:
        if temporary:
            temporary.unlink(missing_ok=True)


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


def save_cache(path, record, days, first, subscription=None):
    with cache_lock(path.parent):
        if subscription and (not subscription.exists() or cache_path(subscription.read_text().strip()) != path):
            return {"saved": 0, "checked": 0, "events": []}, {}
        if path.exists():
            current, cached = read_cache(path, time.time(), first)
            if (current["saved"], current["checked"]) > (record["saved"], record["checked"]):
                return current, cached
        atomic_write(path, json.dumps(record, ensure_ascii=False))
    return record, days


def report(feeds, pending):
    days = {}
    issues = {"failed": [], "stale": [], "empty": []}
    for code, (record, events) in feeds.items():
        if record["saved"] < record["checked"]:
            issues["stale" if record["saved"] else "failed"].append(code)
        elif record["saved"] and not record["events"]:
            issues["empty"].append(code)
        for day, names in events.items():
            target = days.setdefault(day, [])
            for name in names:
                label = f"{code} · {name}" if code and len(feeds) > 1 else name
                if label not in target and len(target) < 64:
                    target.append(label)
    if pending:
        return {"events": days, "status": "loading"}
    for status, codes in issues.items():
        if codes:
            return {"events": days, "status": status, "sources": codes}
    return {"events": days, "status": ""}


def holidays(codes, language, url, first, subscription=None):
    sources = {code: google_url(code, language) for code in codes}
    if url:
        sources[""] = url
    now = time.time()
    feeds = {}
    pending = []
    for code, address in sources.items():
        record, days = read_cache(cache_path(address), now, first)
        feeds[code] = (record, days)
        if now - record["saved"] >= DAY and now - record["checked"] >= RETRY:
            pending.append(code)
    # Publish every cached calendar before the first network operation.
    yield report(feeds, pending)
    for index, code in enumerate(pending):
        address = sources[code]
        checked = time.time()
        record, days = feeds[code]
        try:
            events = parse_calendar(download(address))
            current = visible_events(events, first)
            record = {"events": events, "saved": checked, "checked": checked}
            days = current
        except (OSError, ValueError, OverflowError, EOFError, http.client.HTTPException, zlib.error):
            record["checked"] = checked
        try:
            record, days = save_cache(cache_path(address), record, days, first, subscription if not code else None)
        except OSError:
            pass  # A read-only cache still allows a live result.
        feeds[code] = (record, days)
        yield report(feeds, index + 1 < len(pending))
