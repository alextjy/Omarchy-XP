"""The operation IDs, scopes and parameter schemas used by both transports."""
from dataclasses import dataclass
from pathlib import Path
import re

from .. import tr, widget_packages
from ..boot import desktop_only_help
from .common import require
from .system import SYSTEM


@dataclass(frozen=True)
class Operation:
    scopes: tuple
    required: dict
    optional: dict
    live: bool
    write: bool
    background: bool

    def schema(self):
        properties = self.required | self.optional
        for name, field in properties.items():
            if "description" in field:
                properties[name] = {**field, "description": tr(field["description"])}
        if "desktopOnly" in properties:
            properties["desktopOnly"] = BOOL | {"default": False, "description": desktop_only_help()}
        return {"type": "object", "properties": properties,
                "required": list(self.required), "additionalProperties": False}

    def check(self, args):
        check_field(self.schema(), args, "arguments")


def check_field(field, value, key):
    types = {"integer": int, "string": str, "boolean": bool, "array": list, "object": dict}
    if "type" in field:
        require(type(value) is types[field["type"]], key=key)
    if "enum" in field:
        require(value in field["enum"], key=key)
    if type(value) is int:
        require(field.get("minimum", value) <= value <= field.get("maximum", value), key=key)
    if isinstance(value, str):
        require("\0" not in value, key=key)
        if "pattern" in field:
            require(re.fullmatch(field["pattern"], value), key=key)
        if field.get("format") == "path":
            require(Path(value).is_absolute() and ".." not in Path(value).parts, key=key)
    if isinstance(value, list) and "items" in field:
        require(field.get("minItems", 0) <= len(value) <= field.get("maxItems", len(value)), key=key)
        for index, item in enumerate(value):
            require(item != "", key=key)
            check_field(field["items"], item, f"{key}[{index}]")
    if isinstance(value, dict):
        fields = field.get("properties", {})
        require(set(field.get("required", [])) <= value.keys(), key=key)
        extra = field.get("additionalProperties", True)
        if extra is False:
            require(value.keys() <= fields.keys(), key=key)
        elif isinstance(extra, dict):
            for name in value.keys() - fields.keys():
                require(name and "\0" not in name, key=key)
                check_field(extra, value[name], key)
        for name in fields.keys() & value.keys():
            check_field(fields[name], value[name], name)


def choice(*names):
    return {"type": "string", "enum": list(names)}


def fields(properties):
    return {"type": "object", "properties": properties, "additionalProperties": False}


def integer(low, high):
    return {"type": "integer", "minimum": low, "maximum": high}


def records(fields, *required):
    return {"type": "array", "items": {"type": "object", "additionalProperties": False,
            "properties": fields, "required": list(required)}}


TEXT = {"type": "string"}
PATH = {"type": "string", "format": "path"}
OBJECT = {"type": "object"}
LIST = {"type": "array", "items": TEXT}
INT = {"type": "integer"}
BOOL = {"type": "boolean"}
ANY = {}
SCOPES = ("theme", "rules", "desktop", "menu", "system", "devices", "files", "network", "packages", "security",
          "transfer", "lifecycle", "notifications", "tailscale-tools", "agent")
OPERATIONS = {}
CONDITIONAL_SCOPES = {
    "mole.run": {"command": {"uninstall": ["packages"]}},
    "selection.invoke": {"id": {key: ["transfer"] for key in ("link", "mail", "search", "translate", "custom")}},
    "widget.install": {"allowFeeds": {True: ["network"]}, "trust": {True: ["network", "lifecycle"]}},
}


def authorized(name, scopes):
    spec = OPERATIONS[name]
    if name.startswith("config.") and spec.write:
        return bool({"theme", "rules", "files"}.intersection(scopes))
    if name.startswith("jobs."):
        return any(item.background and set(item.scopes) <= scopes for item in OPERATIONS.values())
    return set(spec.scopes) <= scopes


def add(name, scopes="", required=None, optional=None, *, live=False, write=False, background=False):
    if name in OPERATIONS:
        raise ValueError(name)
    OPERATIONS[name] = Operation(tuple(scopes.split()), required or {}, optional or {}, live, write, background)


add("capabilities", optional={"name": TEXT})
add("status")
add("config.list", optional={"key": TEXT})
add("config.get", required={"key": TEXT})
add("config.export")
add("config.set", required={"key": TEXT, "value": ANY}, optional={"preview": BOOL, "expected": ANY}, write=True)
add("config.apply", required={"changes": OBJECT}, optional={"preview": BOOL, "expected": OBJECT}, write=True)
add("config.reset", required={"key": TEXT}, optional={"preview": BOOL}, write=True)
add("snapshot.list", "files rules")
for verb in ("create", "diff", "restore", "delete"):
    add("snapshot." + verb, "files rules theme" if verb in ("diff", "restore") else "files rules", {"name": TEXT}, {"preview": BOOL} if verb == "restore" else {},
        write=verb != "diff")
add("system.list", "system")
add("system.about", "system devices")
add("system.get", "system", {"key": choice(*SYSTEM)})
add("system.set", "system", {"key": choice(*SYSTEM), "value": ANY}, {"preview": BOOL, "expected": ANY},
    live=True, write=True)
add("wallpaper.list")
add("wallpaper.set", "desktop", {"name": TEXT}, live=True, write=True)
add("wallpaper.next", "desktop", live=True, write=True)
add("avatar.list")
add("avatar.set", "theme", {"name": TEXT}, write=True)
add("avatar.import", "files theme", {"path": PATH}, write=True)
add("apps.list", "files", optional={"search": TEXT})
add("apps.properties", "files", {"id": TEXT})
add("apps.launch", "desktop", {"id": TEXT}, live=True, write=True)
menu_options = {"parent": TEXT, "alternate": BOOL}
add("menu.list", "desktop", optional=menu_options, live=True)
add("menu.activate", "desktop menu", {"id": TEXT, "revision": TEXT, "confirm": BOOL}, menu_options,
    live=True, write=True)
add("desktop.icons", "desktop files", live=True)
add("desktop.open", "desktop files", {"key": TEXT}, live=True, write=True)
add("desktop.settings", "desktop", optional={"page": choice(
    "desktop", "widget.tab", "settingsStart", "resourceTab", "settingsSystem", "nearbyTab", "hotCorners",
    "shelfTab", "clipTab", "calendarSettings", "omarchySettings", "omarchyPlugins", "logiTab", "settingsMcp",
    "settingsAbout", "settingsSnap", "titleGestures", "settingsBar", "settingsLayout", "touchpadTab", "touchTab",
    "sensitivity", "inputTab", "abcmTab", "inputRules", "settingsKeys")}, live=True, write=True)
add("desktop.action", "desktop", {"action": choice("start", "volumeUp", "volumeDown", "muteSound",
    "brighter", "dimmer", "playPause", "trackPrev", "trackNext", "appMenu", "showClipboard", "captureMenu")},
    live=True, write=True)
add("desktop.refresh", "desktop", live=True, write=True)
add("desktop.show", "desktop", {"show": BOOL}, live=True, write=True)
add("widget.create", "files", {"directory": PATH}, {"template": choice(*widget_packages.CREATE_TEMPLATES)}, write=True)
widget_preview = {"options": OBJECT, "language": choice(*widget_packages.LANGUAGES), "samples": PATH}
widget_pair = {"type": "array", "items": INT, "minItems": 2, "maxItems": 2}
widget_style = choice(*widget_packages.STYLES)
widget_anchor = choice(*widget_packages.ANCHORS)
add("widget.validate", "files", {"target": TEXT}, widget_preview)
add("widget.preview", "files", {"target": TEXT}, {**widget_preview, "size": widget_pair, "style": widget_style})
add("widget.list", "desktop files")
add("widget.install", "desktop files", {"directory": PATH}, {"allowFeeds": BOOL, "trust": BOOL,
    "confirm": BOOL, "expected": TEXT}, write=True)
add("widget.uninstall", "desktop files", {"id": TEXT, "confirm": BOOL}, write=True)
for verb in ("reload", "rollback"):
    add("widget." + verb, "desktop files", {"id": TEXT}, write=True)
add("widget.place", "desktop files", {"id": TEXT}, {"key": TEXT, "screen": TEXT, "anchor": widget_anchor,
    "position": widget_pair, "size": widget_pair, "options": OBJECT}, write=True)
widget_flags = {"locked": BOOL, "network": BOOL, "localData": BOOL, "opacity": integer(30, 100)}
add("widget.set", "desktop files", {"key": TEXT, "changes": fields({**widget_flags, "hidden": BOOL,
    "style": choice("", *widget_packages.STYLES), "screen": TEXT, "anchor": widget_anchor,
    "position": {"anyOf": [widget_pair, {"type": "null"}]},
    "size": widget_pair, "options": OBJECT})}, write=True)
add("widget.settings", "desktop files", {"changes": fields({**widget_flags, "enabled": BOOL, "snap": BOOL,
    "avoidIcons": BOOL, "powerSave": BOOL, "style": widget_style})}, write=True)
for verb in ("remove", "duplicate"):
    add("widget." + verb, "desktop files", {"key": TEXT}, write=True)
for verb in ("data", "frame"):
    add("widget." + verb, "desktop files network", {"key": TEXT}, {"snapshot": OBJECT})
add("widget.skill", "desktop files agent", {"operation": choice("status", "install", "remove")}, write=True)
add("shortcuts.list", "files")
add("shortcuts.set", "files", {"ids": LIST}, {"expected": LIST}, write=True)
add("shortcuts.edit", "desktop files", {"expected": LIST}, {"add": LIST, "remove": LIST}, live=True, write=True)
add("shortcuts.undo", "desktop files", {"expected": LIST, "removed": LIST}, live=True, write=True)
add("sounds.list")
add("sounds.play", "desktop", {"name": TEXT}, live=True, write=True)
add("input.list", "desktop", live=True)
add("input.switch", "desktop", {"action": TEXT}, live=True, write=True)
add("tray.list", "desktop", live=True)
add("tray.drawer", "desktop", {"open": BOOL}, live=True, write=True)
add("tray.set", "desktop", {"id": TEXT, "state": choice("hidden", "pinned", "drawer")}, live=True, write=True)
add("notifications.count", "desktop", live=True)
add("notifications.list", "desktop notifications", optional={"history": BOOL}, live=True)
add("notifications.close", "desktop notifications", {"id": TEXT, "revision": TEXT}, live=True, write=True)
add("notifications.activate", "desktop notifications menu", {"id": TEXT, "revision": TEXT, "confirm": BOOL},
    {"button": INT}, live=True, write=True)
add("notifications.history", "desktop notifications", live=True, write=True)
add("notifications.dismiss", "desktop", optional={"summary": TEXT}, live=True, write=True)
add("notifications.clear", "desktop", {"confirm": BOOL}, live=True, write=True)
add("selection.show", "desktop rules", live=True, write=True)
add("selection.list", "desktop rules", live=True)
add("selection.dismiss", "desktop rules", {"revision": TEXT}, live=True, write=True)
add("selection.invoke", "desktop rules files", {"id": TEXT, "revision": TEXT, "confirm": BOOL},
    live=True, write=True)
add("clipboard.list", "desktop files", live=True)
add("clipboard.sources", "desktop files", live=True)
add("clipboard.copyText", "desktop files", {"text": TEXT}, live=True, write=True)
for verb in ("copy", "cut", "copyShortcuts", "copyPaths"):
    add("clipboard." + verb, "desktop files", {"items": LIST}, live=True, write=True)
add("clipboard.paste", "desktop files", {"destination": PATH, "expected": LIST, "mode": choice("copy", "cut")},
    {"link": BOOL}, live=True, write=True)
add("clipboard.pasteShortcuts", "desktop files", {"expected": LIST, "mode": choice("copy", "shortcuts")},
    live=True, write=True)
add("resources.snapshot", "devices", optional={"mode": choice("basic", "gpu", "viewer"), "interval": INT})
add("resources.processes", "devices", optional={"interval": INT, "search": TEXT, "grouped": BOOL,
    "sort": choice("name", "pid", "user", "threads", "cpu", "memory", "read", "write", "count", "seconds"),
    "scope": choice("all", "mine", "others", "active"), "descending": BOOL})
add("resources.history", "devices", optional={"minutes": {"type": "integer", "enum": [1, 5, 15]}}, live=True)
add("resources.open", "desktop rules", optional={"viewer": BOOL}, live=True, write=True)
add("resources.pause", "desktop devices", {"paused": BOOL}, live=True, write=True)
remote_scopes = "desktop devices files network security transfer"
add("remote.start", remote_scopes, {"confirm": BOOL}, live=True, write=True)
add("remote.stop", remote_scopes, live=True, write=True)
add("remote.status", remote_scopes, live=True)
add("remote.list", "desktop files", live=True)
for verb in ("focus", "launch"):
    add("remote." + verb, "desktop files", {"id": TEXT}, live=True, write=True)
add("remote.view", remote_scopes, {"enabled": BOOL}, live=True, write=True)
add("remote.pointer", remote_scopes, {"frame": INT, "x": integer(0, 10000), "y": integer(0, 10000),
    "kind": choice("tap", "right", "press", "move", "release", "up", "down")}, live=True, write=True)
add("remote.type", remote_scopes, {"frame": INT},
    {"text": TEXT | {"pattern": r"[\s\S]{1,512}"}, "key": choice("Return", "BackSpace", "Escape", "Tab")},
    live=True, write=True)
add("nearby.status", "devices security", live=True)
for verb, arguments in {
    "pair": {}, "preview": {}, "cancel": {},
    "trust": {"fingerprint": {"type": "string", "pattern": "^[0-9a-f]{64}$"}, "confirm": BOOL},
    "forget": {"confirm": BOOL},
    "mode": {"mode": choice("off", "lid", "lock", "touch", "auto"), "confirm": BOOL},
    "threshold": {"near": integer(-85, -35)},
    "adjust": {"delta": {"type": "integer", "enum": [-3, 3]}},
    "calibrate": {},
}.items():
    add("nearby." + verb, "devices security", arguments, live=True, write=True)

ANDROID_PACKAGE = "io.github.alextjy.omarchyxp"
phone_kind = choice("notes", "tasks", "files", "clipboard", "favorites")
phone_text = choice("notes", "tasks", "clipboard", "favorites")
phone_revision = {"name": TEXT, "version": TEXT}
phone_item = {"kind": phone_kind, **phone_revision}
phone_scopes = "devices files transfer"
add("phoneShelf.list", phone_scopes, {"kind": phone_kind}, {"search": TEXT})
add("phoneShelf.read", phone_scopes, {"kind": phone_text, **phone_revision})
add("phoneShelf.save", phone_scopes, {"kind": phone_text, "body": TEXT},
    {"title": TEXT, **phone_revision}, write=True)
add("phoneShelf.favorite", phone_scopes, {"kind": choice("clipboard", "favorites"),
    **phone_revision, "enabled": BOOL}, write=True)
add("phoneShelf.import", phone_scopes, {"kind": phone_kind, "path": PATH}, write=True)
add("phoneShelf.export", phone_scopes, {**phone_item, "path": PATH}, write=True)
add("phoneShelf.copy", phone_scopes, {"kind": phone_text, **phone_revision}, write=True)
add("phoneShelf.share", phone_scopes, phone_item, write=True)
add("phoneShelf.delete", phone_scopes, {**phone_item, "confirm": BOOL}, write=True)
add("phoneShelf.clipboardStatus", "desktop network " + phone_scopes, live=True)
add("phoneShelf.syncClipboard", "desktop network " + phone_scopes, {"enabled": BOOL}, live=True, write=True)

add("devices.list", "devices", optional={"id": TEXT})
add("devices.start", "devices", write=True)
device_options = fields({"dpi": INT, "report-rate": INT, "wheel": choice("free", "fixed", "auto"),
                         "threshold": INT, "fn": BOOL})
add("devices.configure", "devices", {"id": TEXT, "name": TEXT, "kind": TEXT,
    "before": device_options, "draft": device_options}, write=True)
add("cables.list", "devices")
add("cables.eject", "devices", {"id": TEXT}, write=True)
add("windows.list", "desktop", live=True)
target = {"id": INT, "pid": INT}
add("windows.move", "desktop", {**target, "x": INT, "y": INT}, live=True, write=True)
add("windows.resize", "desktop", {**target, "width": INT, "height": INT}, live=True, write=True)
add("windows.workspace", "desktop", {**target, "workspace": INT}, live=True, write=True)
add("windows.action", "desktop", {**target, "action": choice(
    "focus", "restore", "minimize", "maximize", "close", "topLeft", "topHalf", "topRight", "leftHalf",
    "centerWindow", "rightHalf", "bottomLeft", "bottomHalf", "bottomRight", "fullscreen", "previousWorkspace",
    "nextWorkspace", "hideApp", "closeApp", "cycleBack", "cycleForward", "activateWindow", "newWindow", "expose",
    "togglePin", "toggleFloat", "middle") | {
        "description": "Windows on the same workspace can stay maximized independently."
    }}, {"grid": choice("2x2", "3x2", "3x3")}, live=True, write=True)
add("workspaces.list", "desktop", live=True)
add("workspaces.action", "desktop", {"action": choice("cycleBack", "cycleForward", "centerWindow",
    "expose", "switchPrev", "switchNext", "minimize", "restore")}, live=True, write=True)
add("workspaces.focus", "desktop", {"id": INT}, live=True, write=True)
add("workspaces.reorder", "desktop", {"ids": {"type": "array", "items": INT}}, live=True, write=True)
location = {"path": PATH, "location": choice("computer", "trash", "search")}
add("files.settings", "files", optional=location)
add("files.help", "files")
file_options = {"view": integer(0, 5), "sidebarWidth": integer(0, 16384), "toolOrder": LIST, "favorites": LIST, "rememberViews": BOOL,
                "tasks": BOOL, "toolbar": BOOL, "addressBar": BOOL, "status": BOOL, "hidden": BOOL}
add("files.configure", "files", {"changes": fields(file_options)},
    {**location, "expected": LIST, "resetViews": BOOL}, write=True)
listing = {"filter": TEXT, "sort": choice("name", "size", "type", "modified", "folder"), "descending": BOOL}
add("files.drives", "files", optional=listing)
add("files.list", "files", {"path": PATH}, {**listing, "hidden": BOOL})
add("files.search", "files", {"path": PATH}, {**listing, "pattern": TEXT, "contents": TEXT, "hidden": BOOL, "recursive": BOOL},
    background=True)
add("files.usage", "files", {"path": PATH}, {"hidden": BOOL, "metric": choice("size", "files", "age"),
    "apparent": BOOL, "filter": TEXT, "candidates": BOOL, "depth": integer(1, 12)}, background=True)
add("files.open", "desktop files", {"path": PATH}, {
    "app": TEXT,
    "layout": choice("list", "tiles", "columns", "split") | {
        "description": "Open a folder in a new window. For split, set panes and perRow. Omit app."
    },
    "panes": integer(2, 64), "perRow": integer(1, 64),
}, live=True, write=True)
add("files.terminal", "desktop files", {"path": PATH}, live=True, write=True)
preview_options = {"page": integer(1, 2147483647), "maxEdge": integer(1, 2048), "rotation": INT,
                   "offset": integer(0, 2**63 - 1)}
add("files.preview", "files", {"path": PATH}, {**preview_options, "step": integer(-2147483647, 2147483647)})
for verb in ("copy", "move", "link"):
    add("files." + verb, "files", {"path": PATH, "destination": PATH},
        {"replace": TEXT} if verb != "link" else {}, write=True, background=verb == "copy")
for verb in ("create", "mkdir"):
    add("files." + verb, "files", {"destination": PATH}, write=True)
add("files.properties", "files", {"path": PATH}, {"additional": {"type": "array", "items": PATH}}, background=True)
add("files.erase", "files", {"path": PATH, "confirm": BOOL, "expected": TEXT}, write=True)
undo_step = {"type": "object", "additionalProperties": False,
             "required": ["kind", "path", "destination", "identity"],
             "properties": {"kind": choice("trash", "move", "restore"), "path": PATH,
                            "destination": TEXT, "identity": TEXT}}
add("files.undo", "files", {"steps": {"type": "array", "items": undo_step}}, write=True)
add("files.trash", "files", {"path": PATH}, write=True)
image_options = {"quality": integer(1, 100), "maxEdge": integer(0, 32768)}
add("files.compressImage", "files", {"path": PATH, "destination": PATH}, image_options, write=True)
add("files.compressImages", "files", {"paths": {"type": "array", "items": PATH},
    "format": choice("jpg", "webp", "png")}, image_options, write=True, background=True)
add("trash.list", "files", optional=listing)
add("trash.properties", "files")
add("trash.empty", "files", {"expected": records({"path": PATH, "identity": TEXT}, "path", "identity"),
                             "confirm": BOOL}, write=True)
add("trash.restore", "files", {"path": PATH}, {"destination": PATH}, write=True)
add("trash.erase", "files", {"path": PATH, "confirm": BOOL}, write=True)
add("archive.formats", "files")
archive = {"password": TEXT}
add("archive.list", "files", {"path": PATH}, {**archive, "filter": TEXT})
add("archive.preview", "files", {"path": PATH, "member": TEXT}, {**archive, **preview_options})
add("archive.test", "files", {"path": PATH}, archive, background=True)
add("archive.extract", "files", {"path": PATH, "destination": PATH}, {**archive, "members": LIST, "conflict": choice("keepBoth", "skip", "replace")},
    write=True, background=True)
add("archive.create", "files", {"destination": PATH, "members": LIST},
    {**archive, "level": INT, "solid": BOOL, "verify": BOOL, "encryptNames": BOOL, "volumeSize": INT},
    write=True, background=True)
add("archive.update", "files", {"path": PATH},
    {**archive, "members": LIST, "remove": LIST, "renameFrom": TEXT, "renameTo": TEXT}, write=True, background=True)
add("localsend.discover", "network transfer", optional={"seconds": INT})
add("localsend.info", "network transfer", {"address": TEXT}, {"port": INT})
add("localsend.send", "network transfer files",
    {"address": TEXT, "fingerprint": TEXT, "paths": LIST, "confirm": BOOL},
    {"port": INT, "pin": TEXT}, write=True, background=True)
add("localsend.receive", "network transfer files", {"destination": PATH},
    {"seconds": INT, "localOnly": BOOL}, write=True, background=True)
add("localsend.accept", "network transfer files", {"id": TEXT, "offer": TEXT, "confirm": BOOL},
    {"destination": PATH}, write=True)
add("localsend.reject", "network transfer files", {"id": TEXT, "offer": TEXT}, write=True)
package_sources = choice("Omarchy", "Pacman", "AUR", "mise", "Plugins", "npm", "uv", "Flatpak", "AppImage")
package_filter = {"source": package_sources, "filter": TEXT}
add("packages.list", "packages", optional={**package_filter, "reason": choice("all", "explicit", "dependency", "orphan")},
    background=True)
add("packages.search", "packages", {"term": TEXT}, {"source": choice("", *package_sources["enum"])}, background=True)
add("packages.updates", "packages", optional={**package_filter, "details": BOOL}, background=True)
add("packages.terminal", "packages", live=True)
add("packages.input", "packages", {"revision": TEXT, "text": TEXT, "confirm": BOOL}, live=True, write=True)
add("packages.upgrade", "packages", {"sources": {"type": "array", "items": package_sources}, "confirm": BOOL},
    {"all": BOOL}, write=True, live=True)
add("packages.change", "packages", {"operation": choice("install", "update", "remove"),
                                  "source": package_sources, "name": TEXT, "confirm": BOOL}, {"version": TEXT}, write=True)
add("packages.batch", "packages", {"operation": choice("install", "update", "remove"), "confirm": BOOL,
    "targets": records({"source": package_sources, "name": TEXT, "version": TEXT}, "source", "name")}, write=True)
add("mole.settings", "files")
add("mole.configure", "files", {"key": choice("whitelist", "purge_paths"), "entries": LIST, "expected": LIST},
    write=True)
add("mole.run", "files", {"command": choice("history", "clean", "optimize", "purge", "uninstall", "version",
                                           "applications", "analyze", "status")},
    {"preview": BOOL, "confirm": BOOL, "path": PATH, "applications": LIST}, write=True)
for verb in ("settings", "status"):
    add("clamav." + verb, "security")
add("clamav.history", "security", optional={"view": choice("pending", "quarantine", "handled")})
scan_flags = (
    "recursive cross-fs allmatch detect-pua detect-structured heuristic-alerts phishing-sigs phishing-scan-urls "
    "alert-encrypted alert-macros alert-broken alert-broken-media alert-exceeds-max alert-phishing-ssl "
    "alert-phishing-cloak official-db-only scan-archive scan-mail scan-pdf scan-html scan-ole2 scan-xmldocs "
    "scan-pe scan-elf scan-image scan-image-fuzzy-hash scan-onenote scan-swf scan-hwp3 normalize"
)
scan_limits = "max-filesize max-scansize max-files max-recursion max-dir-recursion max-scantime"
scan_options = {key: BOOL for key in scan_flags.split()}
scan_options.update({key: integer(0, 10000000) for key in scan_limits.split()})
add("clamav.configure", "security", {"changes": fields(scan_options)}, write=True)
add("clamav.reset", "security", write=True)
add("clamav.quick", "security files", optional={"report": PATH}, write=True, background=True)
add("clamav.analysis", "security", {"evidence": OBJECT})
add("clamav.askAgent", "security agent transfer", {"evidence": OBJECT, "expected": TEXT, "confirm": BOOL},
    live=True, write=True)
for kind in ("clamd", "freshclam"):
    add(kind + ".settings", "security")
    add(kind + ".configure", "security", {"changes": OBJECT, "expected": TEXT}, {"preview": BOOL}, write=True)
add("virustotal.recent", "security files", {"path": PATH})
add("virustotal.hash", "security files", {"path": PATH})
add("virustotal.lookup", "security transfer", {"sha256": TEXT, "confirm": BOOL})
add("virustotal.upload", "security transfer files", {"path": PATH, "sha256": TEXT, "confirm": BOOL},
    write=True, background=True)
add("virustotal.report", "security transfer", {"id": TEXT})
add("clamav.scan", "security files", {"path": PATH}, {"report": PATH}, write=True, background=True)
add("clamav.handle", "security files", {"id": TEXT, "operation": choice("dismiss", "reopen", "quarantine", "restore", "delete"),
                                       "confirm": BOOL}, write=True)
add("clamav.service", "security", {"service": choice("daemon", "clamonacc", "freshclam", "freshclam-once", "timer"),
                                   "operation": choice("start", "stop", "restart", "reload", "enable", "disable")}, write=True)
add("tailscale.status", "network", optional={"filter": TEXT, "state": choice("all", "online", "offline", "exit")})
for verb in ("settings", "accounts", "netcheck", "ip"):
    add("tailscale." + verb, "network")
tailscale_options = {
    "accept-dns": BOOL, "accept-routes": BOOL, "ssh": BOOL, "webclient": BOOL, "shields-up": BOOL,
    "hostname": TEXT, "nickname": TEXT, "update-check": BOOL, "exit-node-allow-lan-access": BOOL,
    "advertise-connector": BOOL, "auto-update": BOOL, "operator": TEXT, "report-posture": BOOL,
    "relay-server-port": ANY, "snat-subnet-routes": BOOL, "stateful-filtering": BOOL,
    "netfilter-mode": choice("off", "nodivert", "on"), "relay-server-static-endpoints": TEXT,
    "exit-node": TEXT, "advertise-routes": TEXT, "advertise-exit-node": BOOL,
}
add("tailscale.configure", "network", {"changes": fields(tailscale_options)}, {"expected": OBJECT}, write=True)
add("tailscale.help", "network", optional={"command": TEXT})
add("tailscale.tool", "network tailscale-tools", {"command": TEXT, "confirm": BOOL}, {"arguments": LIST}, write=True)
add("tailscale.console", "network desktop", live=True, write=True)
add("tailscale.switch", "network", {"account": TEXT}, write=True)
add("tailscale.connection", "network", {"operation": choice("up", "down", "logout", "login")}, write=True)
add("tailscale.ping", "network", {"host": TEXT})
add("tailscale.send", "network transfer files", {"host": TEXT, "path": PATH}, write=True)
add("tailscale.receive", "network transfer files", {"destination": PATH}, write=True)
for verb in ("status", "connections", "devices", "folders"):
    add("syncthing." + verb, "network")
add("syncthing.start", "network", write=True)
add("syncthing.folderStatus", "network", {"id": TEXT})
add("syncthing.scan", "network", {"id": TEXT}, write=True)
sync = {"kind": choice("folders", "devices"), "id": TEXT}
add("syncthing.add", "network files transfer", {**sync, "settings": OBJECT}, write=True)
add("syncthing.update", "network files transfer", {**sync, "changes": OBJECT}, write=True)
add("syncthing.remove", "network files transfer", {**sync, "confirm": BOOL}, write=True)
add("syncthing.pause", "network files transfer", {**sync, "paused": BOOL}, write=True)
for verb in ("settings", "version"):
    add("mihomo." + verb, "network")
for verb in ("groups", "connections", "rules", "providers"):
    add("mihomo." + verb, "network", optional={"filter": TEXT})
port_number = integer(0, 65535)
unsigned = integer(0, 2**32 - 1)
numeric_list = {"type": "array", "items": unsigned}
nonnegative = integer(0, 2**63 - 1)
tun_options = {
    "enable": BOOL, "stack": choice("System", "gVisor", "Mixed", "Mips"), "device": TEXT, "mtu": port_number,
    "dns-mode": TEXT, "dns-hijack": LIST, "auto-route": BOOL, "auto-detect-interface": BOOL, "strict-route": BOOL,
    "auto-redirect": BOOL, "inet6-address": LIST, "loopback-address": LIST, "route-address": LIST,
    "route-exclude-address": LIST, "route-address-set": LIST, "route-exclude-address-set": LIST,
    "include-interface": LIST, "exclude-interface": LIST, "include-uid": numeric_list, "exclude-uid": numeric_list,
    "include-uid-range": LIST, "exclude-uid-range": LIST, "include-mac-address": LIST, "exclude-mac-address": LIST,
    "include-android-user": numeric_list, "include-package": LIST, "exclude-package": LIST,
    "iproute2-table-index": nonnegative, "iproute2-rule-index": nonnegative, "auto-redirect-input-mark": unsigned,
    "auto-redirect-output-mark": unsigned, "auto-redirect-iproute2-fallback-rule-index": nonnegative,
    "gso": BOOL, "gso-max-size": unsigned, "endpoint-independent-nat": BOOL, "udp-timeout": nonnegative,
    "icmp-timeout": nonnegative, "congestion-controller": TEXT, "file-descriptor": nonnegative,
    "processors-per-channel": nonnegative, "recvmsgx": BOOL, "sendmsgx": BOOL, "inet4-route-address": LIST,
    "inet4-route-exclude-address": LIST, "inet6-route-address": LIST, "inet6-route-exclude-address": LIST,
}
tuic_options = {
    "enable": BOOL, "listen": TEXT, "certificate": TEXT, "private-key": TEXT, "token": LIST,
    "users": {"type": "object", "additionalProperties": TEXT}, "congestion-controller": TEXT,
    "bbr-profile": TEXT, "alpn": LIST, "max-idle-time": nonnegative, "authentication-timeout": nonnegative,
    "max-udp-relay-packet-size": nonnegative, "cwnd": nonnegative,
}
mihomo_options = {
    "mode": choice("rule", "global", "direct"), "log-level": choice("silent", "error", "warning", "info", "debug"),
    "find-process-mode": choice("strict", "always", "off"), "interface-name": TEXT, "ipv6": BOOL,
    "tcp-concurrent": BOOL, "sniffing": BOOL, "mixed-port": port_number, "port": port_number,
    "socks-port": port_number, "redir-port": port_number, "tproxy-port": port_number, "allow-lan": BOOL,
    "bind-address": TEXT, "lan-allowed-ips": LIST, "lan-disallowed-ips": LIST, "skip-auth-prefixes": LIST,
    "ss-config": TEXT, "vmess-config": TEXT, "tun": fields(tun_options), "tuic-server": fields(tuic_options),
}
add("mihomo.configure", "network", {"changes": fields(mihomo_options)}, {"expected": OBJECT}, write=True)
add("mihomo.select", "network", {"group": TEXT, "proxy": TEXT}, write=True)
add("mihomo.reset", "network", {"group": TEXT}, write=True)
add("mihomo.disconnect", "network", {"id": TEXT}, write=True)
add("mihomo.delay", "network", {"group": TEXT}, {"url": TEXT, "timeout": integer(100, 60000)})
add("mihomo.closeAll", "network", {"confirm": BOOL}, write=True)
add("mihomo.health", "network", {"name": TEXT})
add("mihomo.update", "network", {"kind": choice("proxies", "rules"), "name": TEXT}, write=True)
add("mihomo.rule", "network", {"index": INT, "expected": OBJECT, "disabled": BOOL}, write=True)
add("mihomo.reload", "network", {"confirm": BOOL}, write=True)
add("mihomo.replace", "network", {"yaml": TEXT, "confirm": BOOL}, write=True)
add("lifecycle.doctor", "lifecycle")
for verb, options in (("install", {"desktopOnly": BOOL, "agentSkill": BOOL}), ("update", {"desktopOnly": BOOL, "version": TEXT}),
                       ("rollback", {}), ("uninstall", {})):
    add("lifecycle." + verb, "lifecycle", {"confirm": BOOL}, options, live=True, write=True)
add("lifecycle.component", "lifecycle", {"name": choice("clamav", "syncthing", "mole"), "confirm": BOOL},
    live=True, write=True)
add("jobs.list")
add("jobs.start", required={"action": TEXT, "arguments": OBJECT}, write=True)
for verb in ("get", "pause", "resume", "cancel", "delete"):
    add("jobs." + verb, required={"id": TEXT}, write=verb != "get")
