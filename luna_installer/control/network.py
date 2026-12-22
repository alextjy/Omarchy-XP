"""Scoped clients for the same local controllers used by Explorer."""
import ipaddress
import json
import os
from pathlib import Path
import re
import subprocess
from urllib.parse import quote, urlencode, urlsplit

from .catalog import tailscale_options
from .common import ControlError, decode, native_call, require, run, same_json


def matches_fields(actual, expected):
    return all(key in actual and same_json(actual[key], value) for key, value in expected.items())


def public(data, section=""):
    if isinstance(data, list):
        return [public(item, section) for item in data]
    if isinstance(data, dict):
        return {k: public(v, k) for k, v in data.items()
                if not (section == "tuic-server" and k == "users")
                and not re.search(r"(secret|password|api.?key|token|authkey|private.?key|persist|^authentication$|"
                                  r"^pass$|^key$|^ss-config$|^vmess-config$)", k, re.I)}
    return data


def local_request(port, headers, method, path, data=None, *, tls=None, host="127.0.0.1", redact=True, timeout=15):
    import http.client

    require(0 < port <= 65535 and host in ("127.0.0.1", "::1"))
    body = None if data is None else json.dumps(data).encode()
    client = (http.client.HTTPSConnection(host, port, context=tls, timeout=timeout)
              if tls else http.client.HTTPConnection(host, port, timeout=timeout))
    try:
        client.request(method, path, body, {"Content-Type": "application/json", **headers})
        response = client.getresponse()
        require(200 <= response.status < 300, "failed", status=response.status)
        content = response.read(16 * 1024 * 1024 + 1)
        require(len(content) <= 16 * 1024 * 1024, "failed")
        result = decode(content) if content.strip() else {"completed": True}
        return public(result) if redact else result
    except (OSError, http.client.HTTPException):
        raise ControlError("unavailable") from None
    finally:
        client.close()


def segment(name, *, allow_slash=False):
    require(name and len(name) <= 512 and (allow_slash or "/" not in name))
    require(all(part not in (".", "..") for part in name.split("/")))
    return quote(name, safe="")


def check_ranges(edits):
    try:
        for section in (edits, edits.get("tun", {})):
            for field, values in section.items():
                if field == "loopback-address":
                    for value in values:
                        ipaddress.ip_address(value)
                elif field in ("lan-allowed-ips", "lan-disallowed-ips", "skip-auth-prefixes", "inet6-address",
                               "route-address", "route-exclude-address", "inet4-route-address",
                               "inet4-route-exclude-address", "inet6-route-address", "inet6-route-exclude-address"):
                    for value in values:
                        require("/" in value, key=field)
                        ipaddress.ip_interface(value)
    except ValueError:
        raise ControlError("invalid", key=field) from None


def filter_mihomo(data, field, query):
    if not query:
        return data

    def matches(*values):
        return any(query in str(value).casefold() for value in values if value is not None)

    rows = data.get(field)
    if field == "providers":
        require(isinstance(rows, dict), "version")
        selected = {name: row for name, row in rows.items()
                    if matches(name, row.get("vehicleType"), row.get("updatedAt"),
                               row.get("ruleCount", len(row.get("proxies") or [])))}
    elif field == "proxies":
        require(isinstance(rows, list), "version")
        selected = [{**row, "all": [node for node in row["all"] if matches(node)]}
                    for row in rows if isinstance(row.get("all"), list)]
    elif field == "connections":
        selected = []
        for row in rows or []:
            meta = row.get("metadata") or {}
            host = meta.get("host") or meta.get("destinationIP", "")
            if ":" in host:
                host = "[" + host + "]"
            if matches(host + ":" + str(meta.get("destinationPort", "")), meta.get("process"),
                       row.get("rule"), " / ".join(row.get("chains") or []), row.get("download"), row.get("upload")):
                selected.append(row)
    else:
        require(isinstance(rows, list), "version")
        selected = []
        for index, row in enumerate(rows):
            extra = row.get("extra") or {}
            if matches(row.get("payload") or "*", row.get("type"), row.get("proxy"), extra.get("hitCount"),
                       "disabled" if extra.get("disabled") else "enabled"):
                # Preserve the controller index when earlier rows are filtered out.
                selected.append({"index": index, **row})
    return {**data, field: selected}


def mihomo(context, action, args):
    port = int(os.getenv("MIHOMO_PORT", "9090"))
    secret = os.getenv("MIHOMO_SECRET")
    headers = {"Authorization": f"Bearer {secret}"} if secret else {}

    def request(path, method="GET", body=None, *, redact=True, timeout=15):
        return local_request(port, headers, method, path, body, host=os.getenv("MIHOMO_HOST", "127.0.0.1"),
                             redact=redact, timeout=timeout)

    paths = {"settings": "/configs", "groups": "/group", "connections": "/connections",
             "rules": "/rules", "version": "/version"}
    search = args.get("filter", "").strip().casefold()
    if action in paths:
        return filter_mihomo(request(paths[action]), "proxies" if action == "groups" else action, search)
    if action == "providers":
        return {kind: filter_mihomo(request("/providers/" + kind), "providers", search)
                for kind in ("proxies", "rules")}
    if action == "configure":
        before = request("/configs", redact=False)
        edits = args["changes"].copy()
        require(edits and edits.keys() <= before.keys())
        require(matches_fields(public(before), args.get("expected", {})), "conflict")
        check_ranges(edits)
        # Omitting enable disables the entire section on a partial update.
        for key in ("tun", "tuic-server"):
            if key in edits:
                require(isinstance(edits[key], dict) and edits[key] and isinstance(before[key].get("enable"), bool))
                edits[key] = {"enable": before[key]["enable"], **edits[key]}
                require(isinstance(edits[key]["enable"], bool))
        listeners = {"port", "socks-port", "mixed-port", "redir-port", "tproxy-port"}
        current = before | edits
        for key in listeners.intersection(edits):
            value = edits[key]
            require(type(value) is int and 0 <= value <= 65535)
            if value:
                require(value != port and all(current.get(k) != value for k in listeners - {key}), "conflict")
        if "bind-address" in edits and edits["bind-address"] != "*":
            try:
                ipaddress.ip_address(edits["bind-address"])
            except ValueError:
                raise ControlError("invalid") from None
        request("/configs", "PATCH", edits)
        actual = request("/configs", redact=False)
        for key, value in edits.items():
            if isinstance(value, dict):
                require(isinstance(actual.get(key), dict) and matches_fields(actual[key], value), "save")
            else:
                require(same_json(actual.get(key), value), "save")
        return public(actual)
    if action in ("reload", "replace"):
        return request("/configs?force=true", "PUT", {"payload": args["yaml"]} if action == "replace" else {"path": ""})
    if action == "closeAll":
        return request("/connections", "DELETE")
    if action == "health":
        return request("/providers/proxies/" + segment(args["name"], allow_slash=True) + "/healthcheck")
    if action == "update":
        return request("/providers/" + args["kind"] + "/" + segment(args["name"], allow_slash=True), "PUT")
    if action == "rule":
        index = args["index"]
        rules = request("/rules")["rules"]
        require(0 <= index < len(rules), "conflict")
        rule = rules[index]
        expected = args["expected"]
        disabled = (rule.get("extra") or {}).get("disabled")
        require(same_json(rule.get("index", index), index) and same_json(expected.get("index", index), index)
                and all(key in expected and expected[key] == rule.get(key) for key in ("type", "payload", "proxy"))
                and type(disabled) is bool and (expected.get("extra") or {}).get("disabled") is disabled, "conflict")
        request("/rules/disable", "PATCH", {str(index): args["disabled"]})
        return {"index": index, "disabled": args["disabled"]}
    if action == "disconnect":
        return request("/connections/" + segment(args["id"]), "DELETE")
    group = segment(args["group"], allow_slash=True)
    if action == "delay":
        timeout = args.get("timeout", 5000)
        url = args.get("url", "https://www.gstatic.com/generate_204")
        parts = urlsplit(url)
        require(parts.scheme in ("http", "https") and parts.hostname and parts.username is None)
        query = urlencode({"url": url, "timeout": timeout})
        return request("/group/" + group + "/delay?" + query, timeout=timeout / 1000 + 3)
    if action == "reset":
        return request("/proxies/" + group, "DELETE")
    request("/proxies/" + group, "PUT", {"name": args["proxy"]})
    result = request("/proxies/" + group)
    # An automatic group can keep using a fallback while the chosen node is pinned.
    require(result.get("fixed", result.get("now")) == args["proxy"], "save")
    return result


def syncthing_config(context):
    from xml.etree import ElementTree

    override = os.getenv("STCONFDIR") or os.getenv("STHOMEDIR")
    roots = [Path(override)] if override else [
        Path(os.getenv("XDG_STATE_HOME") or context.desktop.home / ".local/state") / "syncthing",
        context.config.parent / "syncthing"]
    path = next((folder / "config.xml" for folder in roots if (folder / "config.xml").is_file()), None)
    require(path, "unavailable")
    try:
        gui = ElementTree.parse(path).find("gui")
    except ElementTree.ParseError:
        raise ControlError("corrupt") from None
    require(gui is not None, "corrupt")
    addr = urlsplit("//" + gui.findtext("address", "").strip())
    key = gui.findtext("apikey", "").strip()
    require(key and addr.port, "corrupt")
    tls = None
    if gui.get("tls") == "true":
        import ssl
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        tls.load_verify_locations(cafile=str(path.with_name("https-cert.pem")))
        tls.check_hostname = False  # Trust only the daemon's own certificate.
    return addr.port, key, tls, "::1" if addr.hostname == "::1" else "127.0.0.1"


def syncthing(context, action, args):
    if action == "start":
        run(["systemctl", "--user", "start", "syncthing.service"])
        return {"requested": "start"}
    port, key, tls, host = syncthing_config(context)

    def request(path, method="GET", data=None):
        return local_request(port, {"X-API-Key": key}, method, "/rest/" + path, data, tls=tls, host=host)

    if action in ("status", "connections"):
        return request("system/" + action)
    if action in ("devices", "folders"):
        return {"items": request("config/" + action)}
    if action == "folderStatus":
        return request("db/status?folder=" + segment(args["id"]))
    if action == "scan":
        return request("db/scan?folder=" + segment(args["id"]), "POST")
    kind = args["kind"]
    field = "id" if kind == "folders" else "deviceID"
    path = "config/" + kind + "/" + segment(args["id"])
    if action == "add":
        require(not any(item[field] == args["id"] for item in request("config/" + kind)), "conflict")
        request("config/" + kind, "POST", {**args["settings"], field: args["id"]})
    else:
        require(request(path)[field] == args["id"], "conflict")
        if action == "remove":
            return request(path, "DELETE")
        edits = {"paused": args["paused"]} if action == "pause" else args["changes"]
        require(field not in edits)
        request(path, "PATCH", edits)
    return request(path)


def tailscale_settings(context):
    result = subprocess.run(["tailscale", "get", "--json"], stdin=subprocess.DEVNULL, text=True,
                            capture_output=True, timeout=10)
    if result.returncode:
        require("unknown" in (result.stderr + result.stdout).lower(), "failed")
        legacy = run(["tailscale", "debug", "prefs"])
        program = context.desktop.state / "luna-files/luna-files"
        prefs = native_call(program, "tailscale.legacy", decode(legacy))
    else:
        prefs = public(decode(result.stdout))
    require(isinstance(prefs, dict), "version")
    if "relay-server-port" in prefs:
        port = prefs["relay-server-port"]
        prefs["relay-server-port"] = "" if port is None else str(port)
    return prefs


def filter_peers(status, args):
    state = args.get("state", "all")
    query = args.get("filter", "").strip().casefold()
    exit_id = (status.get("ExitNodeStatus") or {}).get("ID")
    users = status.get("User") or {}

    def matches(peer):
        if state in ("online", "offline") and peer.get("Online") is not (state == "online"):
            return False
        if state == "exit" and not (peer.get("ExitNodeOption") or peer.get("ExitNode")
                                    or (exit_id and peer.get("ID") == exit_id)):
            return False
        owner = users.get(str(peer.get("UserID")), {}).get("LoginName") or ", ".join(peer.get("Tags") or [])
        names = [peer.get("DNSName"), peer.get("HostName"), peer.get("OS"), owner, *(peer.get("TailscaleIPs") or [])]
        return query in " ".join(name for name in names if name).casefold()

    peers = status.get("Peer") or {}
    return {**status, "Peer": {key: peer for key, peer in peers.items() if matches(peer)}}


def tailscale(context, action, args):
    def invoke(*argv):
        return run(["tailscale", *argv], seconds=60)

    if action == "console":
        run(["gio", "open", "https://console.tailscale.com/admin"], env=context.env)
        return {"requested": "console"}
    if action in ("help", "tool"):
        def help_for(*commands):
            result = subprocess.run(["tailscale", *commands, "--help"], stdin=subprocess.DEVNULL,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=10)
            require(result.returncode == 0, "failed")
            return result.stdout

        help_text = help_for()
        commands = re.findall(r"^  ([a-z][a-z0-9-]*) +\S", help_text.partition("SUBCOMMANDS")[2].split("\n\n")[0], re.M)
        command = args.get("command")
        if command is None:
            return {"commands": commands, "help": help_text}
        require(command in commands, "unknown")
        if action == "help":
            return {"help": help_for(command)}
        return {"result": invoke(command, *args.get("arguments", []))}

    commands = {"status": ["status", "--json"], "accounts": ["switch", "--list", "--json"],
                "netcheck": ["netcheck", "--format=json"]}
    if action in commands:
        data = public(decode(invoke(*commands[action])))
        if action == "status" and args:
            data = filter_peers(data, args)
        return {"data": data}
    if action == "settings":
        return tailscale_settings(context)
    if action == "configure":
        def device():
            status = decode(invoke("status", "--json", "--peers=false"))
            identity = status.get("Self", {})
            return identity.get("ID"), identity.get("UserID"), status.get("CurrentTailnet"), status.get("BackendState")

        original = device()
        current = tailscale_settings(context)
        edits = args["changes"].copy()
        require(edits and edits.keys() <= tailscale_options.keys() and edits.keys() <= current.keys())
        require(matches_fields(current, args.get("expected", {})), "conflict")
        for key, value in edits.items():
            if isinstance(value, str):
                edits[key] = value.strip()
        for key in ("advertise-routes", "relay-server-static-endpoints"):
            if not edits.get(key):
                continue
            items = [item.strip() for item in re.split("[,，]", edits[key])]
            for value in items:
                try:
                    if key == "advertise-routes":
                        require("/" in value)
                        ipaddress.ip_network(value)
                    else:
                        addr, _, port = value.rpartition(":")
                        require(re.fullmatch(r"[0-9]{1,5}", port) and int(port) <= 65535)
                        require(":" not in addr or (addr.startswith("[") and addr.endswith("]")))
                        ipaddress.ip_address(addr.removeprefix("[").removesuffix("]"))
                except ValueError:
                    raise ControlError("invalid", key=key) from None
            edits[key] = ",".join(items)
        if "relay-server-port" in edits:
            port = edits["relay-server-port"]
            require(type(port) in (int, str))
            if port != "":
                require(re.fullmatch("[0-9]{1,5}", str(port)) and int(port) <= 65535)
                edits["relay-server-port"] = str(int(port))
        if edits.get("exit-node") == "" and current.get("exit-node-allow-lan-access"):
            edits.setdefault("exit-node-allow-lan-access", False)
        updated = current | edits
        require(not (updated.get("exit-node") and updated.get("advertise-exit-node")), "conflict")
        require(not updated.get("exit-node-allow-lan-access") or updated.get("exit-node"))
        options = []
        for key, value in edits.items():
            require(type(value) in (str, bool, int) and type(current[key]) is type(value) and "\0" not in str(value))
            if value == current[key]:
                continue
            options.append("--" + key + "=" + (str(value).lower() if isinstance(value, bool) else str(value)))
        if not options:
            return current
        require(device() == original, "conflict")
        invoke("set", *options)
        actual = tailscale_settings(context)
        for key, value in edits.items():
            # Legacy clients resolve a selected exit node's address to a stable node ID.
            if key == "exit-node" and value and actual.get(key) != value:
                peers = decode(invoke("status", "--json")).get("Peer", {})
                require(any(peer.get("ID") == actual.get(key) and value in peer.get("TailscaleIPs", [])
                            for peer in peers.values()), "save")
            else:
                require(same_json(actual.get(key), value), "save", key=key)
        return actual
    if action == "ip":
        return {"addresses": invoke("ip").splitlines()}
    if action == "connection":
        return {"result": invoke(args["operation"])}
    if action == "switch":
        require(re.fullmatch(r"[\w@.][\w@.+-]*", args["account"]))
        return {"result": invoke("switch", args["account"])}
    if action == "receive":
        return {"result": invoke("file", "get", args["destination"])}
    host = args["host"]
    require(re.fullmatch(r"[\w:][\w.:-]*", host))
    if action == "send":
        return {"result": invoke("file", "cp", args["path"], host + ":")}
    return {"result": invoke("ping", "--c=3", host)}
