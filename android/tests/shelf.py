"""Check the app, XP CLI and stdio MCP on a disposable English Android 15 emulator."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

from bluetooth import adb, APK, PACKAGE


ROOT = APK.parents[2]


def tap(*, name=None, text=None, widget=None):
    for _ in range(3):
        xml = adb("exec-out", "uiautomator", "dump", "/dev/tty")
        root = ET.fromstring(xml[:xml.rindex("</hierarchy>") + len("</hierarchy>")])
        for node in root.iter("node"):
            if widget and node.get("class") != widget:
                continue
            if (name and node.get("resource-id") == f"{PACKAGE}:id/{name}") or (text and node.get("text") == text):
                left, top, right, bottom = map(int, re.findall(r"\d+", node.get("bounds")))
                adb("shell", "input", "tap", str((left + right) // 2), str((top + bottom) // 2))
                return
    raise AssertionError((name, text, [node.get("text") for node in root.iter("node")]))


def cli(action, **args):
    result = subprocess.run([ROOT / "luna", "phoneShelf", action, "-"], input=json.dumps(args),
                            text=True, capture_output=True, timeout=60)
    reply = json.loads(result.stdout)
    assert result.returncode == int("error" in reply), (result, reply)
    return reply


def mcp(action, **args):
    command = [ROOT / "luna", "mcp", "--allow", "files", "--allow", "devices", "--allow", "transfer"]
    call = {"action": f"phoneShelf.{action}", "arguments": args}
    requests = [
        {"id": 0, "method": "initialize", "params": {"protocolVersion": "2025-11-25"}},
        {"id": 1, "method": "tools/call", "params": {"name": "run_action", "arguments": call}},
    ]
    data = "".join(json.dumps({"jsonrpc": "2.0", **request}) + "\n" for request in requests)
    replies = subprocess.check_output(command, text=True, input=data, timeout=60)
    return json.loads(replies.splitlines()[-1])["result"]["structuredContent"]


def key(item):
    return {field: item[field] for field in ("kind", "name", "version")}


def check_documents(scratch):
    desktop = ROOT / "alextjy.luna/shelf.py"
    request = dict(root=str(scratch), kind="notes", action="save", title="笔记", body="## Test\nHello")
    data = subprocess.check_output([sys.executable, "-B", desktop], input=json.dumps(request), text=True)
    original = scratch / "Notes" / json.loads(data)["name"]
    item = cli("import", kind="notes", path=str(original))
    assert mcp("read", **key(item))["body"] == request["body"]
    edited = mcp("save", **key(item), title="更新", body="Edit 😃")
    assert cli("delete", **key(item), confirm=True)["error"]["code"] == "conflict"
    path = scratch / "Notes" / item["name"]
    assert cli("export", **key(edited), path=str(path))["size"] == path.stat().st_size
    assert mcp("export", **key(edited), path=str(path))["error"]["code"] == "conflict"
    request.update(action="load", name=path.name)
    data = subprocess.check_output([sys.executable, "-B", desktop], input=json.dumps(request), text=True)
    doc = json.loads(data)["document"]
    assert (doc["title"], doc["body"]) == ("更新", "Edit 😃")
    assert mcp("delete", **key(edited), confirm=True)["deleted"]
    print("Desktop Markdown round trip and stale edits passed", flush=True)


def check_files(scratch):
    file = scratch / "Luna test.bin"
    file.write_bytes(bytes(range(256)) * 8193)
    item = mcp("import", kind="files", path=str(file))
    output = scratch / "export.bin"
    assert cli("export", **key(item), path=str(output))["size"] == file.stat().st_size
    assert file.read_bytes() == output.read_bytes()
    assert mcp("share", **key(item))["started"]
    assert "ChooserActivity" in adb("shell", "dumpsys", "activity", "activities")
    adb("shell", "input", "keyevent", "BACK")
    tap(text="Files")
    assert cli("delete", **key(item), confirm=True)["deleted"]
    print("Binary round trip and Android sharesheet passed", flush=True)


def check_clips():
    item = cli("save", kind="clipboard", body=" \r\nEntry 二\n")
    assert mcp("copy", **key(item))["started"]
    pinned = mcp("favorite", **key(item), enabled=True)
    assert pinned["kind"] == "favorites"
    assert pinned in cli("list", kind="favorites", search="entry")["items"]
    assert mcp("read", **key(pinned))["body"] == " \r\nEntry 二\n"
    unpinned = cli("favorite", **key(pinned), enabled=False)
    assert mcp("delete", **key(unpinned), confirm=True)["deleted"]
    print("Explicit copy, favorites and search passed", flush=True)


def check_tasks():
    sample = "ShelfTest" + os.urandom(4).hex()
    adb("shell", "am", "start", "-W", "-a", "android.intent.action.SEND", "-t", "text/plain",
        "--es", "android.intent.extra.TEXT", sample, "-n", PACKAGE + "/.ShelfActivity")
    tap(text="Tasks")
    tap(name="title")
    adb("shell", "input", "text", sample)
    tap(text=sample, widget="android.widget.CheckedTextView")
    tap(name="save")
    item, = mcp("list", kind="tasks", search=sample)["items"]
    assert cli("read", **key(item))["body"] == f"- [x] {sample}\n"
    assert cli("delete", **key(item), confirm=True)["deleted"]
    print("Share target and interactive task editing passed", flush=True)


if __name__ == "__main__":
    if len(sys.argv) != 2 or not sys.argv[1].startswith("emulator-") or adb("shell", "getprop", "ro.kernel.qemu") != "1":
        raise SystemExit("Pass the serial of a disposable English Android 15 emulator")
    os.environ["ANDROID_SERIAL"] = sys.argv[1]
    adb("install", "-r", str(APK))
    adb("shell", "am", "start", "-W", "-S", "-n", PACKAGE + "/.MainActivity")
    assert cli("list", kind="notes")["error"]["code"] == "permission"
    tap(name="shelf")
    assert "items" in cli("list", kind="notes")
    with tempfile.TemporaryDirectory() as folder:
        check_documents(Path(folder))
        check_files(Path(folder))
    check_clips()
    check_tasks()
