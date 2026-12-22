"""Exercise Bluetooth changes on a disposable Android 15 emulator with no bonds."""
import re
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from pathlib import Path

PACKAGE = "io.github.alextjy.luna.nearby"
APK = Path(__file__).resolve().parents[1] / "build/luna-nearby.apk"


def adb(*args):
    return subprocess.check_output(["adb", "-s", sys.argv[1], *args], text=True, timeout=30).strip()


def hierarchy():
    for _ in range(3):
        xml = adb("exec-out", "uiautomator", "dump", "/dev/tty")
        end = xml.find("</hierarchy>")
        if end >= 0:
            return ET.fromstring(xml[:end + len("</hierarchy>")])
        time.sleep(.3)
    raise AssertionError("Android UI unavailable")


def tap(*, name=None, text=None, widget=None):
    for _ in range(3):
        root = hierarchy()
        for node in root.iter("node"):
            if widget and node.get("class") != widget:
                continue
            if (name and node.get("resource-id") == f"{PACKAGE}:id/{name}") or (text and node.get("text") == text):
                left, top, right, bottom = map(int, re.findall(r"\d+", node.get("bounds")))
                adb("shell", "input", "tap", str((left + right) // 2), str((top + bottom) // 2))
                return
    raise AssertionError((name, text, [node.get("text") for node in root.iter("node")]))


def check_status(expected):
    for _ in range(3):
        root = hierarchy()
        status = root.find(f".//node[@resource-id='{PACKAGE}:id/status']")
        if status is not None and status.get("text") == expected:
            return
        time.sleep(.5)
    raise AssertionError(f"Expected {expected}, got {status.get('text') if status is not None else 'no status'}")


if __name__ == "__main__":
    if len(sys.argv) != 2 or not sys.argv[1].startswith("emulator-") or adb("shell", "getprop", "ro.kernel.qemu") != "1":
        raise SystemExit("Pass the serial of a disposable English Android 15 emulator")
    adb("install", "-r", str(APK))
    adb("shell", "pm", "revoke", PACKAGE, "android.permission.BLUETOOTH_CONNECT")
    adb("shell", "am", "start", "-W", "-S", "-n", PACKAGE + "/.MainActivity")
    tap(name="remote")
    tap(name="remote_connect")
    assert hierarchy().find(f".//node[@resource-id='{PACKAGE}:id/remote_status']").get("text")
    tap(name="remote_exit")
    tap(name="shelf")
    tap(name="back")
    adb("shell", "pm", "grant", PACKAGE, "android.permission.BLUETOOTH_CONNECT")
    tap(name="nearby")
    for action, expected in [("enable", "Pair your computer first."), ("disable", "Turn on Bluetooth."),
                             ("enable", "Pair your computer first.")]:
        adb("shell", "svc", "bluetooth", action)
        check_status(expected)
    print("Bluetooth state changes passed")
