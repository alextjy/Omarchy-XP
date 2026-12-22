"""Exercise Bluetooth changes on a disposable Android 15 emulator with no bonds."""
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from pathlib import Path

PACKAGE = "io.github.alextjy.luna.nearby"
APK = Path(__file__).resolve().parents[1] / "build/luna-nearby.apk"


def adb(*args):
    return subprocess.check_output(["adb", "-s", sys.argv[1], *args], text=True, timeout=30).strip()


def check_status(expected):
    for _ in range(3):
        text = adb("exec-out", "uiautomator", "dump", "/dev/tty")
        root = ET.fromstring(text[:text.rindex("</hierarchy>") + len("</hierarchy>")])
        status = root.find(f".//node[@resource-id='{PACKAGE}:id/status']")
        if status is not None and status.get("text") == expected:
            return
        time.sleep(.5)
    raise AssertionError(f"Expected {expected}, got {status.get('text') if status is not None else 'no status'}")


if __name__ == "__main__":
    if len(sys.argv) != 2 or not sys.argv[1].startswith("emulator-") or adb("shell", "getprop", "ro.kernel.qemu") != "1":
        raise SystemExit("Pass the serial of a disposable English Android 15 emulator")
    adb("install", "-r", str(APK))
    adb("shell", "pm", "grant", PACKAGE, "android.permission.BLUETOOTH_CONNECT")
    adb("shell", "am", "start", "-W", "-S", "-n", PACKAGE + "/.MainActivity")
    for action, expected in [("enable", "Pair your computer first."), ("disable", "Turn on Bluetooth."),
                             ("enable", "Pair your computer first.")]:
        adb("shell", "svc", "bluetooth", action)
        check_status(expected)
    print("Bluetooth state changes passed")
