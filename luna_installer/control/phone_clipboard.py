"""One opt-in, foreground clipboard session over Tailscale TCP."""
import asyncio
from collections import deque
import ipaddress
import json
import secrets
import socket
import sys
import time

from .common import ControlError, decode, require, run
from .network import filter_peers


PORT = 47652
PAIR_TIMEOUT = 120
TEXT_LIMIT = 128 * 1024
LINE_LIMIT = 800 * 1024
TAILNET = ipaddress.ip_network("100.64.0.0/10")


def status():
    data = decode(run(["tailscale", "status", "--json"], seconds=4))
    require(data.get("BackendState") == "Running" and data.get("Self", {}).get("Online"))
    return data


def endpoint(data):
    address = next((ip for ip in data["Self"]["TailscaleIPs"] if ipaddress.ip_address(ip) in TAILNET), None)
    require(address)
    # Userspace tailscaled forwards incoming TCP to the same port on loopback.
    return address, "127.0.0.1" if data.get("TUN") is False else address


def verify_peer(peer, address):
    # In userspace mode only tailscaled can map the loopback source port to
    # the remote node. A local TCP connection has no such identity.
    host, port = peer
    identity = decode(run(["tailscale", "whois", "--json", "--proto=tcp", f"{host}:{port}"], seconds=3))
    node_id = identity.get("Node", {}).get("StableID")
    data = status()
    require(endpoint(data)[0] == address and node_id)
    peers = filter_peers(data, {"state": "online"})["Peer"]
    require(any(item.get("ID") == node_id and item.get("OS") == "android"
                for item in peers.values()))


def valid_text(text):
    return (isinstance(text, str) and bool(text) and "\0" not in text
            and len(text.encode("utf-8")) <= TEXT_LIMIT)


async def pair(listener, address):
    deadline = asyncio.get_running_loop().time() + PAIR_TIMEOUT
    code = f"{secrets.randbelow(100_000_000):08d}"
    print(json.dumps({"address": address, "code": code}), flush=True)
    for _ in range(5):
        client, peer = await asyncio.get_running_loop().sock_accept(listener)
        reader, writer = await asyncio.open_connection(sock=client, limit=LINE_LIMIT)
        try:
            line = await asyncio.wait_for(reader.readline(), timeout=5)
            require(line.endswith(b"\n") and len(line) <= 128)
            request = decode(line.decode("utf-8"))
            require(isinstance(request, dict) and request.keys() == {"code"})
            given = request["code"]
            require(isinstance(given, str) and given.isascii() and secrets.compare_digest(given, code))
            verify_peer(peer, address)
            require(asyncio.get_running_loop().time() < deadline, "timeout")
            client.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
            client.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPIDLE, 30)
            client.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPINTVL, 10)
            client.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPCNT, 3)
            return reader, writer
        except (ControlError, OSError, ValueError):
            writer.close()
    raise ControlError("permission")


async def send_changes(source, writer, incoming):
    while line := await source.readline():
        text = decode(line.decode("utf-8"))
        now = time.monotonic()
        while incoming and incoming[0][0] < now:
            incoming.popleft()
        echo = next((entry for entry in incoming if entry[1] == text), None)
        if echo:
            incoming.remove(echo)
        elif valid_text(text):
            writer.write(json.dumps({"text": text}, ensure_ascii=False).encode() + b"\n")
            await asyncio.wait_for(writer.drain(), timeout=5)


async def copy_text(text):
    # A Wayland shell without keyboard focus cannot reliably own a Qt selection.
    process = await asyncio.create_subprocess_exec(
        "wl-copy", "--type", "text/plain;charset=utf-8", stdin=asyncio.subprocess.PIPE,
        stdout=asyncio.subprocess.DEVNULL, stderr=asyncio.subprocess.DEVNULL)
    try:
        await asyncio.wait_for(process.communicate(text.encode()), timeout=4)
        require(process.returncode == 0, "failed")
    finally:
        if process.returncode is None:
            process.kill()
            await process.wait()


async def receive_changes(reader, incoming):
    while line := await reader.readline():
        require(line.endswith(b"\n"))
        entry = decode(line.decode("utf-8"))
        require(isinstance(entry, dict) and entry.keys() == {"text"} and valid_text(entry["text"]))
        incoming.append((time.monotonic() + 2, entry["text"]))
        await copy_text(entry["text"])


async def main():
    address, host = endpoint(status())
    with socket.create_server((host, PORT), backlog=2) as listener:
        listener.setblocking(False)
        reader, writer = await asyncio.wait_for(pair(listener, address), timeout=PAIR_TIMEOUT)
    source = asyncio.StreamReader(limit=LINE_LIMIT)
    transport, _ = await asyncio.get_running_loop().connect_read_pipe(
        lambda: asyncio.StreamReaderProtocol(source), sys.stdin.buffer)
    tasks = []
    try:
        writer.write(b'{"ready":true}\n')
        await writer.drain()
        print('{"ready":true}', flush=True)
        incoming = deque(maxlen=8)
        tasks = [asyncio.create_task(send_changes(source, writer, incoming)),
                 asyncio.create_task(receive_changes(reader, incoming))]
        done, _ = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
        for task in done:
            task.result()
    finally:
        transport.close()
        writer.close()
        for task in tasks:
            task.cancel()
        await asyncio.gather(*tasks, return_exceptions=True)


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except (ControlError, OSError, ValueError):
        sys.exit(1)
