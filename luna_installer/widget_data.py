"""Bounded data sources for widgets. Called outside the UI process."""
import base64
import calendar
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
import ctypes as c
from ctypes.util import find_library
import datetime
import fcntl
import hashlib
import http.client
import json
import math
import os
from pathlib import Path
import socket
import ssl
import stat
import time
import urllib.parse

from . import read_json, write_json
from . import widget_packages as packages
from luna_i18n import language


def lunar_month(month):
    """Read the system ICU Chinese calendar at noon China time for each civil day."""
    date = datetime.date.fromisoformat(month + "-01")
    library = find_library("icui18n")
    if not library:
        return {}
    icu = c.CDLL(library)
    status = c.c_int(0)

    def bind(name, result, *args):
        fn = getattr(icu, "ucal_" + name + "_" + library.split(".")[-1])
        fn.restype = result
        fn.argtypes = args
        return fn

    error = c.POINTER(c.c_int)
    create = bind("open", c.c_void_p, c.c_char_p, c.c_int, c.c_char_p, c.c_int, error)
    close = bind("close", None, c.c_void_p)
    set_time = bind("setMillis", None, c.c_void_p, c.c_double, error)
    field = bind("get", c.c_int, c.c_void_p, c.c_int, error)
    zone = "GMT+08:00".encode("utf-16-le")
    handle = create(zone, len(zone) // 2, b"zh_CN@calendar=chinese", 0, c.byref(status))
    if not handle:
        return {}
    days = []
    try:
        for day in range(1, calendar.monthrange(date.year, date.month)[1] + 1):
            stamp = calendar.timegm((date.year, date.month, day, 4, 0, 0)) * 1000
            set_time(handle, stamp, c.byref(status))
            # UCalendarDateFields MONTH (zero based), DATE and IS_LEAP_MONTH.
            number, lunar_day, leap = [field(handle, key, c.byref(status)) for key in (2, 5, 22)]
            if status.value > 0:
                return {}
            days.append([number + 1, lunar_day, leap])
    finally:
        close(handle)
    return {"month": month, "days": days}


def decode_value(payload):
    packages.require(len(payload) <= 65536, "response")
    value = json.loads(payload)
    # Reject non-finite numbers and invalid Unicode before passing data to Qt.
    json.dumps(value, allow_nan=False, ensure_ascii=False).encode()
    return value


def public_socket(host, port):
    # Connect to the address we checked. TLS still uses the original DNS name.
    deadline = time.monotonic() + 6
    for _, _, _, _, address in socket.getaddrinfo(host, port, type=socket.SOCK_STREAM):
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            break
        # Mihomo TUN resolves public names into its fake-IP pool. Literal
        # private addresses are rejected by feed_url before resolution.
        proxy = address[0].startswith("198.18.") and any(letter.isalpha() for letter in host)
        if proxy or packages.public_address(address[0]):
            try:
                return socket.create_connection(address[:2], timeout=remaining)
            except OSError:
                continue
    raise OSError("HTTPS")


def request(url, **params):
    target = packages.feed_url(url + "?" + urllib.parse.urlencode(params) if params else url)
    path = target.path or "/"
    if target.query:
        path += "?" + target.query
    context = ssl.create_default_context()
    with closing(http.client.HTTPSConnection(target.hostname, target.port, timeout=6, context=context)) as client:
        with public_socket(client.host, client.port) as sock:
            client.sock = context.wrap_socket(sock, server_hostname=client.host)
            client.request("GET", path, headers={"Accept": "application/json", "User-Agent": "Omarchy-XP-Widgets/1"})
            with client.getresponse() as response:
                # Only the approved URL may be contacted, including on redirects.
                packages.require(response.status == 200, "response")
                return decode_value(response.read(65537))


def cached_request(key, interval, online, load):
    cache = Path(os.getenv("XDG_CACHE_HOME") or Path.home() / ".cache") / "omarchy-xp/feeds"
    path = cache / hashlib.sha256(key.encode()).hexdigest()
    path.mkdir(parents=True, exist_ok=True)
    # Two instances can start on the same frame. The second reader uses the first result.
    lock = os.open(path, os.O_DIRECTORY | os.O_RDONLY)
    try:
        fcntl.flock(lock, fcntl.LOCK_EX)
        try:
            stored = read_json(path / "result.json")
            if not isinstance(stored, dict) or not isinstance(stored.get("failedAt", stored.get("updated")), int):
                stored = {}
        except (OSError, ValueError, RecursionError):
            stored = {}
        if not online:
            return dict(stored, offline=True, stale=True)
        last = stored.get("failedAt", stored.get("updated"))
        if last is not None and 0 <= time.time() - last < interval:
            return stored
        try:
            fresh = {**load(), "updated": int(time.time())}
            json.dumps(fresh, allow_nan=False)
            write_json(path / "result.json", fresh)
            return fresh
        except (ValueError, TypeError, KeyError, IndexError, OSError, OverflowError, RecursionError,
                http.client.HTTPException):
            failed = dict(stored, stale=True, error=True, failedAt=int(time.time()))
            write_json(path / "result.json", failed)
            return failed
    finally:
        os.close(lock)


def weather(city, online):
    if not city:
        return {}
    code = language()

    def load():
        location = request("https://geocoding-api.open-meteo.com/v1/search", name=city,
                           count=1, language=code.split("-")[0])["results"][0]
        result = request("https://api.open-meteo.com/v1/forecast",
                         latitude=float(location["latitude"]), longitude=float(location["longitude"]),
                         current="temperature_2m,weather_code,relative_humidity_2m",
                         daily="temperature_2m_max,temperature_2m_min", forecast_days=1, timezone="auto")
        current = result["current"]
        values = [float(current["temperature_2m"]), float(result["daily"]["temperature_2m_min"][0]),
                  float(result["daily"]["temperature_2m_max"][0])]
        if not all(math.isfinite(v) for v in values):
            raise ValueError
        return {"place": str(location["name"])[:128], "country": str(location.get("country_code", ""))[:4],
                "temp": values[0], "low": values[1], "high": values[2],
                "humidity": int(current["relative_humidity_2m"]), "code": int(current["weather_code"])}

    return cached_request("weather/" + code + "/" + city, 1800, online, load)


def local_file(name):
    directory = Path.home() / ".local/share/omarchy-xp/widget-data"
    try:
        folder = os.open(directory, os.O_DIRECTORY | os.O_NOFOLLOW)
        try:
            fd = os.open(name + ".json", os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=folder)
        finally:
            os.close(folder)
        with os.fdopen(fd, "rb") as stream:
            info = os.fstat(stream.fileno())
            packages.require(stat.S_ISREG(info.st_mode), "localFiles")
            return {"value": decode_value(stream.read(65537)), "updated": int(info.st_mtime)}
    except (OSError, ValueError, RecursionError):
        return {"error": True}


def collect(spec, item, settings, snapshot):
    local = settings["localData"] and item.get("localData", True)
    sources = {}
    for key in spec.get("sources", []):
        if not local:
            sources[key] = {"disabled": True}
        elif isinstance(snapshot.get(key), dict):
            sources[key] = {"value": snapshot[key]}
        else:
            sources[key] = {"unavailable": True}
    for name in spec.get("localFiles", []):
        sources[name] = local_file(name) if local else {"disabled": True}
    feeds = spec.get("feeds", {})
    if feeds:
        def load(url):
            if not item.get("network", True):
                return {"disabled": True}
            try:
                return cached_request(url, spec.get("interval", 900), settings["network"],
                                      lambda: {"value": request(url)})
            except OSError:
                # A missing or unwritable cache must not suppress the local snapshot.
                return {"error": True}

        urls = list(dict.fromkeys(feeds.values()))
        with ThreadPoolExecutor(max_workers=len(urls)) as pool:
            results = dict(zip(urls, pool.map(load, urls)))
        sources.update({name: results[url] for name, url in feeds.items()})
    return sources


def fetch(args, registry, snapshot=None):
    from . import widget_render
    if args.action == "calendar":
        return lunar_month(args.month)
    item = registry.find(args.key)
    spec = registry.catalog.get(item["id"])
    packages.require(spec and not spec.get("broken"), item["id"])
    options = item["options"]
    if spec.get("template") == "weather":
        if not item.get("network", True):
            return {"offline": True}
        return weather(options.get("city", "").strip(), registry.settings["network"])
    packages.require(item["id"] in registry.installed, item["id"])
    revision = registry.installed[item["id"]]["current"]
    folder = packages.revision_path(registry.base, revision)
    sources = collect(spec, item, registry.settings, snapshot or {})
    data = widget_render.payload(spec, folder, options, sources)
    if args.action == "frame":
        packages.require(spec.get("isolated"), "frame")
        image = widget_render.render(spec, folder, options, item["size"],
                                     item.get("style") or spec.get("style") or registry.settings["style"],
                                     language(), data=data, sources=sources, preview=False)
        return {"image": "data:image/png;base64," + base64.b64encode(image).decode()}
    if snapshot is not None or (not spec.get("provider") and not spec.get("feed")):
        return {"sources": sources, "payload": data}
    return data
