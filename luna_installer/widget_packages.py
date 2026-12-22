"""Luna widget v1 packages. Keep package code separate from the user's layout."""
import hashlib
import ipaddress
import json
import os
from pathlib import Path
import re
import shutil
import tempfile
from urllib.parse import urlsplit
import uuid

from . import copy_file, digest, read_json, tr, write_json


PLUGIN = Path(__file__).resolve().parents[1] / "alextjy.luna"
LIBRARY = PLUGIN / "widgets"
BUILTINS = {item["id"]: item for item in json.loads((LIBRARY / "catalog.json").read_text())}
TEMPLATES = {item["template"]: item for item in BUILTINS.values()}
CREATE_TEMPLATES = ("custom", *TEMPLATES, "clock")
LANGUAGES = ("en", "zh-CN", "zh-TW")
STYLES = ("classic", "glass", "minimal")
ANCHORS = ("top-left", "top-right", "bottom-left", "bottom-right", "center")
METRICS = ("cpu", "memory", "swap", "disk", "gpu", "temperature", "upload", "download", "read", "write")
LOCAL_SOURCES = ("system", "gpu", "network", "battery", "media", "updates")
SKILL = "luna-make-widget"


def require(condition, field):
    if not condition:
        raise ValueError(tr("Invalid widget field: {0}", field))


def valid_id(value):
    return isinstance(value, str) and re.fullmatch(r"[a-z][a-z0-9-]*(?:\.[a-z][a-z0-9-]*)+", value) and len(value) <= 96


def size(value, minimum=(100, 80)):
    return (isinstance(value, list) and len(value) == 2
            and all(type(n) is int and low <= n <= 4096 for n, low in zip(value, minimum)))


def validate_options(values):
    require(isinstance(values, dict) and len(json.dumps(values, allow_nan=False)) <= 65536, "options")
    for field, limit in (("city", 128), ("text", 8192), ("label", 128)):
        value = values.get(field, "")
        require(isinstance(value, str) and len(value) <= limit and "\0" not in value, field)
    for field, low, high in (("minutes", 1, 525600), ("offset", -720, 840),
                             ("remaining", 0, 31536000), ("deadline", 0, 8640000000000000)):
        if field in values and not (field == "offset" and values[field] is None):
            require(type(values[field]) is int and low <= values[field] <= high, field)
    for field in ("seconds", "twelveHour", "fahrenheit", "lunar"):
        if field in values:
            require(isinstance(values[field], bool), field)


def public_address(address):
    ip = ipaddress.ip_address(address)
    return ip.is_global and not ip.is_multicast


def feed_url(value):
    require(isinstance(value, str) and re.fullmatch(r"[!-~]{1,2048}", value)
            and "\\" not in value and "#" not in value, "feed")
    url = urlsplit(value)
    host = url.hostname
    require(url.scheme == "https" and host and url.username is None and "%" not in host
            and url.port != 0 and host.rstrip(".") != "localhost", "feed")
    try:
        address = ipaddress.ip_address(host)
    except ValueError:
        require(re.fullmatch(r"[a-z0-9.-]+", host), "feed")
    else:
        require(public_address(address), "feed")
    return url


def data_sources(raw, data):
    sources = raw.get("sources", [])
    require(isinstance(sources, list) and all(s in LOCAL_SOURCES for s in sources), "sources")
    data["sources"] = list(dict.fromkeys(sources))
    files = raw.get("localFiles", [])
    feeds = raw.get("feeds", {})
    require(isinstance(files, list) and len(files) <= 4, "localFiles")
    require(isinstance(feeds, dict) and len(feeds) + int("feed" in raw) <= 4, "feeds")
    reserved = {*LOCAL_SOURCES, "feed", "constructor", "toString", "valueOf", "hasOwnProperty"}
    for name in [*files, *feeds]:
        require(isinstance(name, str) and re.fullmatch(r"[a-z][a-zA-Z0-9_]{0,31}", name)
                and name not in reserved, "sources")
        reserved.add(name)
    if files:
        data["localFiles"] = files
    if "feed" in raw:
        data["feed"] = raw["feed"]
        feeds = {**feeds, "feed": raw["feed"]}
    if feeds:
        for url in feeds.values():
            feed_url(url)
        data["feeds"] = feeds
    if "providerInput" in raw:
        require(raw["providerInput"] == "sources" and "provider" in data, "providerInput")
        data["providerInput"] = "sources"
    if "localInterval" in raw:
        require(type(raw["localInterval"]) is int and 5 <= raw["localInterval"] <= 86400, "localInterval")
        data["localInterval"] = raw["localInterval"]


def manifest(path):
    raw = read_json(path / "manifest.json")
    require(isinstance(raw, dict) and type(raw.get("apiVersion")) is int and raw["apiVersion"] == 1, "apiVersion")
    require(valid_id(raw.get("id")) and not raw["id"].startswith("luna."), "id")
    require(isinstance(raw.get("name"), str) and 0 < len(raw["name"].strip()) <= 80, "name")
    require(isinstance(raw.get("version", "1.0.0"), str), "version")
    kind = raw.get("template", "custom")
    require(kind in (*TEMPLATES, "custom"), "template")
    # Only accept documented presentation fields. URLs and trust always come from the registry.
    data = dict(TEMPLATES.get(kind, {}))
    for key in ("name", "version", "id", "defaultSize", "minimumSize", "allowMultiple",
                "resizable", "items", "style", "onClick", "options", "interval", "provider"):
        if key in raw:
            data[key] = raw[key]
    data["template"] = kind
    data.setdefault("minimumSize", [128, 96])
    data.setdefault("defaultSize", raw.get("size", [256, 160]))
    if "size" in raw and "defaultSize" not in raw:
        data["defaultSize"] = raw["size"]
    if isinstance(data["defaultSize"], dict):
        data["defaultSize"] = [data["defaultSize"].get(k) for k in ("width", "height")]
    require(size(data["minimumSize"]) and size(data["defaultSize"], data["minimumSize"]), "size")
    if data.get("style") == "luna":
        data["style"] = "classic"
    require(data.get("style", "classic") in STYLES, "style")
    require(data.get("onClick", "") in ("", "openResourceViewer", "settings"), "onClick")
    require(type(data.get("interval", 900)) is int and 60 <= data.get("interval", 900) <= 86400, "interval")
    for flag in ("resizable", "allowMultiple"):
        require(isinstance(data.get(flag, True), bool), flag)
    validate_options(data.get("options", {}))
    if kind == "metrics":
        items = data["items"]
        require(isinstance(items, list) and 1 <= len(items) <= 8, "items")
        data["minimumSize"] = [data["minimumSize"][0], max(data["minimumSize"][1], 40 + 40 * len(items))]
        if "defaultSize" not in raw and "size" not in raw:
            data["defaultSize"] = [data["defaultSize"][0], max(data["defaultSize"][1], data["minimumSize"][1])]
        require(size(data["defaultSize"], data["minimumSize"]), "size")
        for item in items:
            require(isinstance(item, dict) and item.get("source") in ["system." + key for key in METRICS]
                    and item.get("display") in ("line-chart", "progress-bar", "value"), "items")
            require(item["display"] != "progress-bar" or item["source"].split(".")[1] in
                    ("cpu", "memory", "swap", "disk", "gpu"), "display")
    if kind == "custom":
        require(raw.get("entry") == "Widget.qml" and (path / "Widget.qml").is_file(), "entry")
        data_sources(raw, data)
    else:
        require("entry" not in raw and "provider" not in raw, "entry")
        require(not raw.keys() & {"feeds", "localFiles", "providerInput", "localInterval"}, "sources")
    if "provider" in raw:
        require(raw["provider"] == "provider.py" and (path / "provider.py").is_file(), "provider")
    data["translations"] = {}
    for code in LANGUAGES:
        labels = read_json(path / "i18n" / (code + ".json"))
        require(isinstance(labels, dict) and all(isinstance(v, str) for v in labels.values()), "i18n")
        data["translations"][code] = labels
    return data


def package_digest(path):
    require(path.is_dir() and not path.is_symlink(), "directory")
    fingerprint = hashlib.sha256()
    total = 0
    for index, item in enumerate(sorted(path.rglob("*"))):
        require(index < 256 and not item.is_symlink(), item.name)
        if item.is_dir():
            continue
        total += item.stat().st_size
        require(item.is_file() and total <= 16 * 1024 * 1024, item.name)
        fingerprint.update(os.fsencode(str(item.relative_to(path))) + b"\0")
        fingerprint.update(digest(item).encode("ascii"))
    return fingerprint.hexdigest()


def create(path, template="custom"):
    require(template in CREATE_TEMPLATES, "template")
    if template == "clock":
        template = "digital-clock"
    name = path.name
    identifier = name if "." in name else "local." + name
    require(valid_id(identifier) and not identifier.startswith("luna."), "id")
    if path.exists() or path.is_symlink():
        raise ValueError(tr("Choose a new folder. {0} already exists.", path))
    data = dict(TEMPLATES.get(template, {}))
    title = name.split(".")[-1].replace("-", " ").title()
    data.update(id=identifier, apiVersion=1, name=title, version="1.0.0")
    if template == "custom":
        data.update(template="custom", entry="Widget.qml", defaultSize=[256, 152],
                    minimumSize=[144, 108], options={"label": ""})
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=path.parent) as stage:
        folder = Path(stage) / name
        write_json(folder / "manifest.json", data)
        if template == "custom":
            copy_file(LIBRARY / "Widget.qml.in", folder / "Widget.qml")
            for control in ("WidgetText.qml", "WidgetButton.qml"):
                copy_file(LIBRARY / control, folder / "Luna" / control)
        for code, greeting in (("en", "Hello"), ("zh-CN", "你好"), ("zh-TW", "你好")):
            write_json(folder / "i18n" / (code + ".json"), {"name": title, "greeting": greeting})
        folder.rename(path)
    return identifier


def revision_path(base, revision):
    key = revision.get("key") if isinstance(revision, dict) else None
    require(isinstance(key, str) and re.fullmatch("[0-9a-f]{32}", key), "revision")
    return base / key


def describe(base, identifier, revision):
    path = revision_path(base, revision)
    require(package_digest(path) == revision.get("hash"), identifier)
    data = manifest(path)
    data["revision"] = revision["key"]
    require(data["id"] == identifier, "id")
    if data["template"] == "custom":
        if revision.get("trusted") is True:
            data["source"] = (path / "Widget.qml").as_uri()
            if (path / "Settings.qml").is_file():
                data["settingsSource"] = (path / "Settings.qml").as_uri()
        else:
            data["isolated"] = True
    return data


def publish(base, path, trusted, check, *, allow_feeds=False, expected=None):
    require(not base.resolve().is_relative_to(path.resolve()), path)
    original = package_digest(path)
    if expected is not None and expected != original:
        raise ValueError(tr("The target changed or a rule conflicts. Read it again."))
    base.mkdir(mode=0o700, parents=True, exist_ok=True)
    revision = {"key": uuid.uuid4().hex, "hash": original, "trusted": trusted}
    with tempfile.TemporaryDirectory(dir=base) as stage:
        folder = Path(stage) / "package"
        shutil.copytree(path, folder, symlinks=True)
        require(package_digest(folder) == original, "package")
        data = manifest(folder)
        if data.get("feeds") and not (trusted or allow_feeds):
            raise ValueError(tr("Allow HTTPS feeds with --allow-feeds to install this widget. {0}",
                                ", ".join(data["feeds"].values())))
        check(data, folder)
        folder.rename(revision_path(base, revision))
    return data, revision


def discard(base, revision):
    if not revision:
        return
    path = revision_path(base, revision)
    if not path.exists():
        return
    try:
        if package_digest(path) == revision["hash"]:
            shutil.rmtree(path)
    except (OSError, ValueError):
        # Keep local edits and unexpected files, including links added after publication.
        return


def manage_skill(home, action="status"):
    """A single-file skill gets a write-ahead ownership receipt, separate from widget data."""
    target = home / ".agents/skills" / SKILL / "SKILL.md"
    source = LIBRARY / SKILL / "SKILL.md"
    receipt = home / ".local/state/omarchy/luna-widget-skill.json"
    try:
        record = read_json(receipt)
    except ValueError:
        record = {}
    if not isinstance(record, dict) or not isinstance(record.get("digests", []), list):
        record = {}
    if target.parent.is_symlink() or target.is_symlink():
        if action == "install":
            raise ValueError(tr("Kept user change at {0}", target))
        return "external"
    current = digest(target)
    owned = current and current in record.get("digests", [])
    if action == "remove":
        if owned:
            target.unlink()
            if record.get("created") and not any(target.parent.iterdir()):
                target.parent.rmdir()
        receipt.unlink(missing_ok=True)
        return "external" if current and not owned else "missing"
    if current and not owned:
        if action == "install":
            raise ValueError(tr("Kept user change at {0}", target))
        return "external"
    desired = digest(source)
    if action == "install" and current != desired:
        created = record.get("created", not target.parent.exists())
        write_json(receipt, {"created": created, "digests": [desired, current]})
        copy_file(source, target)
        write_json(receipt, {"created": created, "digests": [desired]})
        return "installed"
    if not current:
        return "missing"
    return "installed" if current == desired else "outdated"
