"""Local, newline-delimited MCP transport for the installed omarchy-xp launcher."""
import asyncio
import json
import os
import sys

from . import refresh_language, tr
from . import mcp_settings as settings


MODERN = "2026-07-28"
LEGACY = ("2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05")
MAX_LINE = 65536
CAPABILITIES = {"tools": {}}
TOOLS = {
    "get_theme_settings": ("theme", False, "Read Luna settings, ranges and choices. Omit key for all settings."),
    "set_theme_setting": ("theme", True, "Change one Luna setting. Use get_theme_settings for keys and allowed values."),
    "get_omarchy_settings": ("system", False,
                              "Read Omarchy settings and choices. Omit key for all settings. Null means unavailable."),
    "set_omarchy_setting": ("system", True,
                            "Change one Omarchy setting from get_omarchy_settings. Switching themes pauses MCP access."),
}


def tool(name):
    scope, write, description = TOOLS[name]
    key = {"type": "string", "minLength": 1, "maxLength": 128}
    if scope == "system":
        key["enum"] = list(settings.SYSTEM)
    properties = {"key": key}
    if write:
        value = {"type": ["integer", "string"]}
        if scope == "theme":
            value.update(type=["integer", "string", "boolean", "array"], items={"type": "string"},
                         minItems=1, uniqueItems=True)
        properties["value"] = value
        properties["expected"] = {**value, "description": tr("Only apply if the current value still matches.")}
    return {
        "name": name,
        "description": tr(description),
        "inputSchema": {"type": "object", "properties": properties, "additionalProperties": False,
                        "required": ["key", "value"] if write else []},
        "annotations": {"readOnlyHint": not write, "destructiveHint": write,
                        "idempotentHint": True, "openWorldHint": False},
    }


def error(code, message, **data):
    result = {"code": code, "message": message}
    if data:
        result["data"] = data
    return {"error": result}


async def tools(desktop, method, params):
    if method == "tools/list":
        try:
            access = await settings.access(desktop)
        except (settings.SettingsError, OSError, ValueError):
            return {"tools": []}
        return {"tools": [tool(name) for name, (scope, write, _) in TOOLS.items() if not write or access[scope]]}

    name = params.get("name")
    if not isinstance(name, str) or name not in TOOLS:
        return error(-32602, tr("Unknown MCP tool."))
    arguments = params.get("arguments", {})
    definition = tool(name)["inputSchema"]
    if (not isinstance(arguments, dict) or arguments.keys() - definition["properties"].keys()
            or set(definition["required"]) - arguments.keys()):
        return error(-32602, tr("Invalid MCP parameters."))
    scope, write, _ = TOOLS[name]
    try:
        data = await settings.call(desktop, scope, write, arguments)
    except settings.SettingsError as exc:
        message = str(exc)
    except TimeoutError:
        message = tr("The request timed out. Read the setting again.")
    except (KeyError, OSError, ValueError):
        message = tr("Check that the XP desktop is running and the setting is available.")
    else:
        return {"content": [{"type": "text", "text": json.dumps(data, ensure_ascii=False)}],
                "structuredContent": data, "isError": False}
    return {"content": [{"type": "text", "text": message}], "isError": True}


def send(request_id, response):
    message = {"jsonrpc": "2.0", "id": request_id, **response}
    print(json.dumps(message, allow_nan=False), flush=True)


def invalid_constant(token):
    # The default decoder accepts NaN and infinities outside the JSON grammar.
    raise ValueError(token)


async def session(desktop):
    info = {"name": "omarchy-xp", "version": (desktop.source / "VERSION").read_text().strip()}
    initialized = False
    pending = {}
    serial = asyncio.Lock()

    async def respond(request_id, method, params, modern):
        async with serial:
            try:
                result = await tools(desktop, method, params)
            except Exception:
                result = error(-32603, tr("Could not process the MCP request."))
            if "error" in result:
                send(request_id, result)
            else:
                if modern:
                    result["resultType"] = "complete"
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
        send(request_id, {"result": result})

    # Keep accepting cancellation and ping while a CLI command is running.
    while line := await asyncio.to_thread(sys.stdin.buffer.readline, MAX_LINE + 1):
        if len(line) > MAX_LINE:
            while line and not line.endswith(b"\n"):
                line = await asyncio.to_thread(sys.stdin.buffer.readline, MAX_LINE + 1)
            send(None, error(-32600, tr("Invalid MCP request.")))
            continue
        try:
            request = json.loads(line.decode("utf-8"), parse_constant=invalid_constant)
        except (ValueError, RecursionError):
            send(None, error(-32700, tr("Invalid JSON.")))
            continue
        dispatch(request)
    await asyncio.gather(*pending.values(), return_exceptions=True)


def serve(desktop):
    # Some clients start servers with only HOME and a minimal PATH.
    root = os.environ.setdefault("OMARCHY_PATH", "/usr/share/omarchy")
    os.environ["PATH"] = os.environ.get("PATH", os.defpath) + ":" + root + "/bin"
    os.environ.setdefault("XDG_RUNTIME_DIR", f"/run/user/{os.getuid()}")
    asyncio.run(session(desktop))
