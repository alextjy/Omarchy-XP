"""Command-line adapter for the operation catalog."""
import json
from pathlib import Path
import sys

from .. import tr
from . import call
from .catalog import OPERATIONS, SCOPES
from .common import ControlError, decode, require, same_json


GROUPS = {name.split(".")[0] for name in OPERATIONS} | {"run", "mcp"}


def register_mcp(commands):
    mcp = commands.add_parser("mcp", help=tr("Start a local MCP server over standard input and output"))
    mcp.add_argument("--settings", action="store_true",
                     help=tr("Serve Luna and Omarchy settings over MCP on stdin and stdout"))
    mcp.add_argument("--allow", action="append", choices=SCOPES, default=[],
                     help=tr("Grant this server one scope. Repeat for more scopes."))
    mcp.add_argument("--print-config", action="store_true", help=tr("Print an XP MCP client configuration and exit"))
    mcp.add_argument("--with-computer-use", action="store_true", help=tr("Include available Cua and computer-use-linux servers"))
    mcp.set_defaults(control=True)


def register(commands, only=None):
    if only is None or only == "mcp":
        register_mcp(commands)
    for group in sorted(GROUPS - {"mcp"}):
        # The widget command also has a positional CLI for shell refreshes.
        if group in commands.choices:
            continue
        if only is not None and group != only:
            continue
        parser = commands.add_parser(group, help={
            "capabilities": tr("Discover operations and parameter schemas"),
            "status": tr("Check desktop and control API availability"),
            "config": tr("Inspect, change, reset or export preferences"),
            "snapshot": tr("Manage saved preference snapshots"),
            "run": tr("Run a named operation with JSON arguments"),
        }.get(group))
        parser.set_defaults(control=True)
        if group == "capabilities":
            parser.add_argument("name", nargs="?")
        elif group == "run":
            parser.add_argument("name")
            parser.add_argument("body", nargs="?")
        elif group != "status":
            verbs = [name.split(".")[1] for name in OPERATIONS if name.startswith(group + ".")]
            parser.add_argument("verb", choices=verbs)
            parser.add_argument("body", nargs="?")
            if group == "config":
                parser.add_argument("value", nargs="?")
                parser.add_argument("--expected")
            if group in ("config", "snapshot", "system"):
                parser.add_argument("--dry-run", action="store_true", help=tr("Validate and preview without saving"))
        parser.add_argument("--json", action="store_true", help=tr("Print a JSON report"))


def value(raw):
    try:
        return decode(raw)
    except ControlError:
        require(not raw.startswith(("{", "[", '"')))
        return raw


def parse(args):
    group = args.command
    if group == "capabilities":
        return group, {"name": args.name} if args.name else {}
    if group == "status":
        return group, {}
    name = args.name if group == "run" else group + "." + args.verb
    raw = args.body
    from_stdin = raw == "-"
    if from_stdin:
        raw = sys.stdin.read()
    body = {}
    if group == "config":
        if args.verb == "apply":
            require(raw is not None)
            data = decode(raw if from_stdin or raw.lstrip().startswith("{") else Path(raw).read_bytes())
            require(isinstance(data, dict))
            if "schema" in data:
                require(same_json(data["schema"], 1) and data.keys() == {"schema", "changes"})
                data = data["changes"]
            body["changes"] = data
        elif raw is not None:
            body["key"] = raw
        if args.value is not None:
            body["value"] = value(args.value)
        if args.expected is not None:
            body["expected"] = value(args.expected)
    elif group == "snapshot" and raw:
        body["name"] = raw
    elif raw is not None:
        body = decode(raw)
    require(isinstance(body, dict))
    if getattr(args, "dry_run", False):
        body["preview"] = True
    return name, body


def main(desktop, args):
    try:
        if args.command == "mcp":
            if args.settings:
                require(not args.print_config and not args.allow and not args.with_computer_use)
                from ..mcp import serve
                return serve(desktop)
            if args.print_config:
                command = desktop.launcher if desktop.theme == desktop.source else desktop.source / "luna"
                options = ["mcp"]
                for scope in dict.fromkeys(args.allow):
                    options.extend(["--allow", scope])
                servers = {"omarchy-xp": {"command": str(command), "args": options}}
                if args.with_computer_use:
                    from .common import run
                    response = run([desktop.source / "luna", "computer-use", "--print-config"], seconds=45)
                    servers.update(decode(response)["mcpServers"])
                print(json.dumps({"mcpServers": servers}, indent=2, ensure_ascii=False))
                return 0
            require(not args.with_computer_use)
            from .server import serve
            return serve(desktop, args.allow)
        name, body = parse(args)
        result = call(desktop, SCOPES, name, body)
    except ControlError as error:
        result = error.result()
    except OSError:
        result = ControlError("invalid").result()
    print(json.dumps(result, ensure_ascii=False, indent=None if args.json else 2, allow_nan=False))
    return int("error" in result)
