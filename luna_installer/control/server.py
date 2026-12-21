"""Local, newline-delimited MCP transport for the installed omarchy-xp launcher."""
import asyncio
import json
import os
import sys

from .. import refresh_language, tr
from . import call
from .catalog import OPERATIONS, authorized
from .common import ControlError, decode


MODERN = "2026-07-28"
LEGACY = ("2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05")
MAX_LINE = 4 * 1024 * 1024
CAPABILITIES = {"tools": {}}
TOOLS = {
    "list_capabilities": ("capabilities", "List XP operations or describe one by name."),
    "get_status": ("status", "Check desktop and control API availability"),
    "get_theme_settings": ("config.list", "Read Luna settings, ranges and choices. Omit key for all settings."),
    "set_theme_setting": ("config.set", "Set a theme preference. Use preview to check changes first."),
    "apply_config": ("config.apply", "Validate and apply a preference patch."),
    "reset_config": ("config.reset", "Reset a preference, group or all preferences."),
    "get_omarchy_settings": ("system.list", "Read Omarchy settings and choices."),
    "set_omarchy_setting": ("system.set", "Change an Omarchy setting and verify it."),
}


def available(scopes):
    scopes = set(scopes)
    tools = {}
    for name, (operation, description) in TOOLS.items():
        spec = OPERATIONS[operation]
        if not authorized(operation, scopes):
            continue
        tools[name] = {"name": name, "description": tr(description), "inputSchema": spec.schema(),
                       "annotations": {"readOnlyHint": not spec.write, "destructiveHint": spec.write}}
    actions = [key for key in OPERATIONS if authorized(key, scopes)]
    tools["run_action"] = {
        "name": "run_action",
        "description": tr("Run a registered XP operation. Use list_capabilities with name for its schema."),
        "inputSchema": {"type": "object", "properties": {
            "action": {"type": "string", "enum": actions}, "arguments": {"type": "object"}},
            "required": ["action"], "additionalProperties": False},
        "annotations": {"readOnlyHint": not bool(scopes), "destructiveHint": bool(scopes)},
    }
    return tools


def error(code, message, **data):
    result = {"code": code, "message": message}
    if data:
        result["data"] = data
    return {"error": result}


async def tools(desktop, scopes, method, params):
    advertised = available(scopes)
    if method == "tools/list":
        return {"tools": list(advertised.values())}
    name = params.get("name")
    if not isinstance(name, str) or name not in advertised:
        return error(-32602, tr("Unknown MCP tool."))
    arguments = params.get("arguments", {})
    schema = advertised[name]["inputSchema"]
    if (not isinstance(arguments, dict) or arguments.keys() - schema["properties"].keys()
            or set(schema["required"]) - arguments.keys()):
        return error(-32602, tr("Invalid MCP parameters."))
    if name == "run_action":
        operation = arguments["action"]
        if operation not in schema["properties"]["action"]["enum"]:
            return error(-32602, tr("Unknown MCP tool."))
        arguments = arguments.get("arguments", {})
    else:
        operation = TOOLS[name][0]
    # A client can cancel queued work. Once mutation starts, let it reach a
    # consistent state under the lock and discard only the obsolete reply.
    task = asyncio.create_task(asyncio.to_thread(call, desktop, scopes, operation, arguments))
    try:
        data = await asyncio.shield(task)
    except asyncio.CancelledError:
        await task
        raise
    if not isinstance(data, dict):
        data = {"result": data}
    return {"content": [{"type": "text", "text": json.dumps(data, ensure_ascii=False)}],
            "structuredContent": data, "isError": isinstance(data.get("error"), dict)}


def send(request_id, response):
    message = {"jsonrpc": "2.0", "id": request_id, **response}
    print(json.dumps(message, allow_nan=False), flush=True)


async def session(desktop, scopes):
    info = {"name": "omarchy-xp", "version": (desktop.source / "VERSION").read_text().strip()}
    initialized = False
    pending = {}
    serial = asyncio.Lock()

    async def respond(request_id, method, params, modern):
        async with serial:
            try:
                result = await tools(desktop, scopes, method, params)
            except Exception:
                result = error(-32603, tr("Could not process the MCP request."))
            if "error" in result:
                send(request_id, result)
            else:
                if modern:
                    result["resultType"] = "complete"
                    result["_meta"] = {"io.modelcontextprotocol/serverInfo": info}
                send(request_id, {"result": result})

    def dispatch(request):
        nonlocal initialized
        refresh_language()
        if not isinstance(request, dict) or request.get("jsonrpc") != "2.0" or not isinstance(request.get("method"), str):
            return send(None, error(-32600, tr("Invalid MCP request.")))
        method = request["method"]
        params = request.get("params", {})
        if "id" not in request:
            if method == "notifications/cancelled" and isinstance(params, dict):
                target = params.get("requestId")
                if type(target) in (int, str) and target in pending and not pending[target].cancelling():
                    pending[target].cancel()
            return
        request_id = request["id"]
        if type(request_id) not in (int, str) or request_id in pending:
            return send(None, error(-32600, tr("Invalid MCP request.")))
        if not isinstance(params, dict) or not isinstance(params.get("_meta", {}), dict):
            return send(request_id, error(-32602, tr("Invalid MCP parameters.")))
        version = params.get("_meta", {}).get("io.modelcontextprotocol/protocolVersion")
        if version is not None and not isinstance(version, str):
            return send(request_id, error(-32602, tr("Invalid MCP parameters.")))
        if version is not None and version != MODERN:
            return send(request_id, error(-32022, tr("Unsupported MCP version."),
                                          requested=version, supported=[MODERN, *LEGACY]))
        if method == "initialize":
            version = params.get("protocolVersion")
            if not isinstance(version, str):
                return send(request_id, error(-32602, tr("Invalid MCP parameters.")))
            initialized = True
            result = {"protocolVersion": version if version in LEGACY else LEGACY[0],
                      "capabilities": CAPABILITIES, "serverInfo": info}
        elif method == "server/discover":
            result = {"resultType": "complete", "supportedVersions": [MODERN, *LEGACY],
                      "capabilities": CAPABILITIES, "_meta": {"io.modelcontextprotocol/serverInfo": info}}
        elif method == "ping":
            result = {"resultType": "complete"} if version else {}
        elif method in ("tools/list", "tools/call"):
            if not initialized and not version:
                return send(request_id, error(-32600, tr("Initialize the MCP client first.")))
            task = asyncio.create_task(respond(request_id, method, params, bool(version)))
            pending[request_id] = task
            task.add_done_callback(lambda _: pending.pop(request_id))
            return
        else:
            return send(request_id, error(-32601, tr("Unknown MCP method.")))
        if version or method == "server/discover":
            result["_meta"] = {"io.modelcontextprotocol/serverInfo": info}
        send(request_id, {"result": result})

    # Keep accepting cancellation and ping while a CLI command is running.
    while line := await asyncio.to_thread(sys.stdin.buffer.readline, MAX_LINE + 1):
        if len(line) > MAX_LINE:
            while line and not line.endswith(b"\n"):
                line = await asyncio.to_thread(sys.stdin.buffer.readline, MAX_LINE + 1)
            send(None, error(-32600, tr("Invalid MCP request.")))
            continue
        try:
            request = decode(line)
        except ControlError:
            send(None, error(-32700, tr("Invalid JSON.")))
            continue
        dispatch(request)
    await asyncio.gather(*pending.values(), return_exceptions=True)


def serve(desktop, scopes):
    # Some clients start servers with only HOME and a minimal PATH.
    root = os.environ.setdefault("OMARCHY_PATH", "/usr/share/omarchy")
    os.environ["PATH"] = os.environ.get("PATH", os.defpath) + ":" + root + "/bin"
    os.environ.setdefault("XDG_RUNTIME_DIR", f"/run/user/{os.getuid()}")
    asyncio.run(session(desktop, scopes))
