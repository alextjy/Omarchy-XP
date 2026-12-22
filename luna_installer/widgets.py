"""Shared command and settings entry point for Luna desktop widgets."""
from contextlib import contextmanager
import fcntl
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import uuid

from . import read_json, tr, write_json
from . import widget_packages as packages


DEFAULTS = {"enabled": True, "locked": False, "snap": True, "avoidIcons": True,
            "powerSave": True, "network": True, "localData": True, "style": "classic", "opacity": 100}


def add_commands(commands):
    parser = commands.add_parser("widget", help=tr("Manage desktop widgets and the Agent skill"))
    actions = parser.add_subparsers(dest="action", required=True)
    create = actions.add_parser("create")
    create.add_argument("directory", type=Path)
    create.add_argument("--template", choices=packages.CREATE_TEMPLATES, default="custom")
    for name in ("validate", "preview"):
        render = actions.add_parser(name)
        render.add_argument("target")
        render.add_argument("--options", default="{}")
        render.add_argument("--language", choices=packages.LANGUAGES)
        render.add_argument("--samples", type=Path, help=tr("Preview with named sample values from a JSON file"))
        if name == "preview":
            render.add_argument("--output", type=Path)
            render.add_argument("--size", type=int, nargs=2)
            render.add_argument("--style", choices=packages.STYLES)
    install = actions.add_parser("install")
    install.add_argument("directory", type=Path)
    install.add_argument("--trust", action="store_true", help=tr("Run this QML inside the desktop shell"))
    install.add_argument("--allow-feeds", action="store_true", help=tr("Allow the host to fetch declared HTTPS feeds"))
    actions.add_parser("list")
    actions.add_parser("skill").add_argument("operation", choices=("status", "install", "remove"))
    actions.add_parser("settings").add_argument("changes")
    place = actions.add_parser("place")
    place.add_argument("id")
    place.add_argument("--screen", default="primary")
    place.add_argument("--anchor", choices=packages.ANCHORS, default="top-right")
    place.add_argument("--position", type=int, nargs=2)
    place.add_argument("--size", type=int, nargs=2)
    place.add_argument("--options", default="{}")
    place.add_argument("--key")
    for name in ("uninstall", "reload", "rollback"):
        actions.add_parser(name).add_argument("id")
    for name in ("set", "remove", "duplicate", "frame", "data"):
        command = actions.add_parser(name)
        command.add_argument("key")
        if name == "set":
            command.add_argument("changes")
        if name in ("data", "frame"):
            command.add_argument("--snapshot", help=tr("Local component values as JSON, or - for stdin"))
    actions.add_parser("calendar").add_argument("month")
    expire = actions.add_parser("expire")
    expire.add_argument("key")
    expire.add_argument("deadline", type=int)
    actions.metavar = "{" + ",".join(actions.choices) + "}"


def object_arg(value):
    if isinstance(value, dict):
        return value
    data = json.loads(sys.stdin.readline(131072) if value == "-" else value)
    packages.require(isinstance(data, dict), "JSON")
    return data


def check_settings(settings):
    for key, value in settings.items():
        packages.require(key in DEFAULTS and type(value) is type(DEFAULTS[key]), key)
    packages.require(settings["style"] in packages.STYLES and 30 <= settings["opacity"] <= 100, "style")


def check_instance(item):
    check = packages.require
    check(isinstance(item, dict) and packages.valid_id(item.get("id")), "id")
    check(isinstance(item.get("key"), str) and 0 < len(item["key"]) <= 96 and not item["key"].startswith("-"), "key")
    check(item.get("anchor") in packages.ANCHORS, "anchor")
    check(isinstance(item.get("screen"), str) and 0 < len(item["screen"]) <= 256, "screen")
    check(packages.size(item.get("size")), "size")
    if item.get("position") is not None:
        pos = item["position"]
        check(isinstance(pos, list) and len(pos) == 2 and all(type(n) is int and 0 <= n <= 65536 for n in pos), "position")
    check(item.get("style", "") in ("", *packages.STYLES), "style")
    check(type(item.get("opacity", 100)) is int and 30 <= item.get("opacity", 100) <= 100, "opacity")
    check(all(isinstance(item.get(key, False), bool) for key in ("locked", "hidden", "network", "localData")), "flags")
    packages.validate_options(item.get("options"))


class Registry:
    def __init__(self):
        self.home = Path.home()
        self.path = Path(os.getenv("XDG_CONFIG_HOME") or self.home / ".config") / "omarchy/luna-widgets.json"
        self.base = self.home / ".local/share/omarchy-xp/widgets"
        raw = read_json(self.path)
        packages.require(isinstance(raw, dict), self.path)
        if self.path.exists():
            packages.require(type(raw.get("version")) is int and raw["version"] == 1, self.path)
        self.state = {"version": 1, "installed": {}, "instances": [], "settings": {}, **raw}
        self.installed = self.state["installed"]
        self.instances = self.state["instances"]
        packages.require(isinstance(self.installed, dict) and isinstance(self.instances, list)
                         and isinstance(self.state["settings"], dict), self.path)
        self.settings = {**DEFAULTS, **self.state["settings"]}
        check_settings(self.settings)
        for item in self.instances:
            check_instance(item)
        packages.require(len({item["key"] for item in self.instances}) == len(self.instances), "key")
        self.catalog = dict(packages.BUILTINS)
        self.discard = []
        self.created = None
        self.installed_id = None
        for identifier, record in self.installed.items():
            packages.require(packages.valid_id(identifier) and not identifier.startswith("luna.")
                             and isinstance(record, dict) and "current" in record, "installed")
            for version in record.values():
                packages.revision_path(self.base, version)
            try:
                entry = packages.describe(self.base, identifier, record["current"])
            except (OSError, ValueError):
                entry = {"id": identifier, "name": identifier, "broken": True}
            self.catalog[identifier] = dict(entry, rollback="previous" in record)

    def report(self, selected=None):
        return {"settings": self.settings, "instances": self.instances, "catalog": list(self.catalog.values()),
                "selected": selected, "skill": packages.manage_skill(self.home)}

    def find(self, key):
        item = next((item for item in self.instances if item["key"] == key), None)
        packages.require(item is not None, key)
        return item

    def place(self, item):
        spec = self.catalog.get(item["id"])
        packages.require(spec and not spec.get("broken"), item["id"])
        packages.require(not any(old["key"] == item["key"] for old in self.instances), "key")
        packages.require(spec.get("allowMultiple", True) or not any(old["id"] == item["id"]
                         for old in self.instances), "allowMultiple")
        item.setdefault("size", spec["defaultSize"])
        item["options"] = {**spec.get("options", {}), **item["options"]}
        self.validate(item)
        self.instances.append(item)
        return item["key"]

    def validate(self, item):
        check_instance(item)
        spec = self.catalog.get(item["id"])
        packages.require(spec and not spec.get("broken") and packages.size(item["size"], spec["minimumSize"])
                         and (spec.get("resizable", True) or item["size"] == spec["defaultSize"]), "size")

    def change_package(self, args):
        from .widget_render import verify
        if args.action == "install":
            spec, self.created = packages.publish(self.base, args.directory, args.trust, verify,
                                                  allow_feeds=args.allow_feeds, expected=getattr(args, "expected", None))
            identifier = spec["id"]
            self.installed_id = identifier
            old = self.installed.get(identifier, {})
            new = {"current": self.created}
            if old and self.catalog[identifier].get("broken"):
                # A repair must not rotate a damaged copy into the rollback slot.
                if "previous" in old:
                    new["previous"] = old["previous"]
            elif old:
                # Retrying an install must not displace the last working rollback.
                current = old["current"]
                if (current.get("hash") == self.created["hash"]
                        and current.get("trusted") == self.created["trusted"]):
                    self.discard.append(self.created)
                    return
                new["previous"] = old["current"]
                self.discard.append(old.get("previous"))
            self.installed[identifier] = new
        else:
            identifier = args.id
            packages.require(identifier in self.installed, identifier)
            record = self.installed[identifier]
            if args.action == "uninstall":
                self.instances[:] = [item for item in self.instances if item["id"] != identifier]
                self.discard.extend(self.installed.pop(identifier).values())
                del self.catalog[identifier]
                return
            packages.require("previous" in record, "previous")
            if self.catalog[identifier].get("broken"):
                record["current"] = record.pop("previous")
            else:
                record["current"], record["previous"] = record["previous"], record["current"]
        record = self.installed[identifier]
        spec = packages.describe(self.base, identifier, record["current"])
        self.catalog[identifier] = dict(spec, rollback="previous" in record)
        copies = [item for item in self.instances if item["id"] == identifier]
        packages.require(len(copies) < 2 or spec.get("allowMultiple", True), "allowMultiple")
        for item in copies:
            if not spec.get("resizable", True):
                item["size"] = spec["defaultSize"]
            item["size"] = [max(a, b) for a, b in zip(item["size"], spec["minimumSize"])]
            item["options"] = {**spec.get("options", {}), **item["options"]}
            self.validate(item)

    def update(self, args):
        if args.action == "settings":
            self.settings.update(object_arg(args.changes))
            check_settings(self.settings)
            self.state["settings"] = self.settings
        elif args.action == "place":
            item = {"key": args.key or uuid.uuid4().hex, "id": args.id, "screen": args.screen,
                    "anchor": args.anchor, "position": args.position, "options": object_arg(args.options)}
            if args.size is not None:
                item["size"] = args.size
            return self.place(item)
        elif args.action == "expire":
            item = self.find(args.key)
            if (item["options"].get("deadline") == args.deadline and 0 < args.deadline <= time.time() * 1000
                    and self.settings["enabled"] and not item.get("hidden")
                    and self.catalog.get(item["id"], {}).get("template") == "countdown"):
                item["options"].update(deadline=0, remaining=0)
                self.notification = item["options"].get("label") or tr("Countdown finished")
        elif args.action in ("set", "duplicate", "remove"):
            item = self.find(args.key)
            if args.action == "remove":
                self.instances.remove(item)
                return
            if args.action == "duplicate":
                return self.place(dict(item, key=uuid.uuid4().hex, position=None, hidden=False))
            changes = object_arg(args.changes)
            packages.require(changes.keys() <= {"options", "screen", "anchor", "position", "size",
                                                "locked", "hidden", "style", "opacity", "network", "localData"}, "changes")
            if "options" in changes:
                packages.validate_options(changes["options"])
                changes["options"] = {**item["options"], **changes["options"]}
                if changes["options"].get("offset") is None:
                    changes["options"].pop("offset", None)
            item.update(changes)
            self.validate(item)
        elif args.action == "reload":
            packages.require(args.id in self.catalog, args.id)
            for item in self.instances:
                if item["id"] == args.id:
                    item["generation"] = uuid.uuid4().hex
        elif args.action == "skill":
            packages.manage_skill(self.home, args.operation)
        else:
            self.change_package(args)

    def save(self, args):
        try:
            selected = self.update(args)
            report = self.report(selected)
            if self.installed_id:
                report["installedId"] = self.installed_id
            write_json(self.path, self.state)
        except BaseException:
            # A signal can arrive after the atomic rename and before write_json returns.
            if self.created and read_json(self.path) != self.state:
                packages.discard(self.base, self.created)
            raise
        for old in self.discard:
            packages.discard(self.base, old)
        if getattr(self, "notification", None):
            subprocess.run(["omarchy-notification-send", "Luna", self.notification],
                           check=False, stdout=subprocess.DEVNULL)
        return report


@contextmanager
def widget_lock(home):
    directory = home / ".local/state/omarchy"
    directory.mkdir(parents=True, exist_ok=True)
    # Lock the directory so clean uninstall doesn't have to replace a live lock file.
    fd = os.open(directory, os.O_DIRECTORY | os.O_RDONLY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)


def render_target(args):
    from . import widget_render
    path = Path(args.target)
    if path.is_absolute():
        digest = packages.package_digest(path)
        spec = packages.manifest(path)
    else:
        digest = None
        registry = Registry()
        spec = registry.catalog.get(args.target)
        packages.require(spec and not spec.get("broken"), args.target)
        path = (packages.revision_path(registry.base, registry.installed[args.target]["current"])
                if args.target in registry.installed else None)
    options = {**spec.get("options", {}), **object_arg(args.options)}
    packages.validate_options(options)
    result = {"id": spec["id"], "template": spec["template"], "feeds": spec.get("feeds", {})}
    if digest:
        result["digest"] = digest
    return result, widget_render.preview(spec, path, options, args)


def perform(args):
    """Run a widget command without writing transport-specific output to stdout."""
    if args.action == "create":
        identifier = packages.create(args.directory, args.template)
        return {"id": identifier, "directory": str(args.directory)}
    if args.action in ("preview", "validate"):
        result, png = render_target(args)
        if args.action == "preview":
            import base64
            result["image"] = "data:image/png;base64," + base64.b64encode(png).decode()
        return result
    if args.action in ("data", "calendar", "frame"):
        from . import widget_data
        snapshot = object_arg(args.snapshot) if getattr(args, "snapshot", None) is not None else None
        return widget_data.fetch(args, Registry(), snapshot)
    if args.action == "list" or (args.action == "skill" and args.operation == "status"):
        return Registry().report()
    with widget_lock(Path.home()):
        return Registry().save(args)


def execute(args):
    if args.action in ("preview", "validate") and Path(args.target).is_dir():
        args.target = str(Path(args.target).absolute())
    if args.action == "preview":
        result, png = render_target(args)
        output = args.output or Path(result["id"] + ".png")
        packages.require(output.suffix.lower() == ".png" and not output.is_symlink(), "output")
        output.write_bytes(png)
        print(output.absolute())
        return
    report = perform(args)
    if args.action == "create":
        print(report["directory"])
    elif args.action == "validate":
        print(report["id"])
    else:
        print(json.dumps(report, ensure_ascii=False, allow_nan=False))
