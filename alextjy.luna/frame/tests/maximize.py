"""Run with PySide6 on an empty, disposable nested Hyprland with luna-frame loaded."""
import json
import os
import subprocess
import time

from PySide6.QtWidgets import QApplication, QWidget


def query(*args):
    return json.loads(subprocess.check_output(["hyprctl", "-j", *args], timeout=3))


def dispatch(*commands):
    body = "function() " + " ".join(commands) + " end"
    response = subprocess.check_output(["hyprctl", "dispatch", body], timeout=3).strip()
    assert response == b"ok", response


def windows():
    return {row["title"]: row for row in query("clients") if row["mapped"] and row["pid"] == os.getpid()}


def wait_for(predicate):
    deadline = time.monotonic() + 3
    while time.monotonic() < deadline:
        QApplication.processEvents()
        rows = windows()
        if predicate(rows):
            return rows
        time.sleep(0.02)
    raise AssertionError(windows())


def modes(first, second):
    return wait_for(lambda rows: all(rows.get(title, {}).get("fullscreen") == mode
                                     for title, mode in (("First", first), ("Second", second))))


def assert_fits(incoming):
    assert incoming["floating"]
    output = query("monitors")[0]
    reserved = output["reserved"]
    for axis, span in enumerate(("width", "height")):
        start = incoming["at"][axis] - output[("x", "y")[axis]]
        end = start + incoming["size"][axis]
        assert start >= reserved[axis] and end <= output[span] / output["scale"] - reserved[axis + 2], incoming


def main():
    monitors = query("monitors")
    if len(monitors) != 1 or not monitors[0]["name"].startswith("WAYLAND-") or query("clients"):
        raise SystemExit("Use a disposable nested Hyprland with one empty Wayland output.")
    if not any(plugin["name"] == "luna-frame" for plugin in query("plugin", "list")):
        raise SystemExit("Load luna-frame in the nested Hyprland first.")
    app = QApplication([])
    dispatch('hl.config({general={layout="scrolling"}, animations={enabled=false}})',
             'hl.dispatch(hl.dsp.focus({workspace="1"}))')
    first, second = QWidget(), QWidget()
    for widget, title in ((first, "First"), (second, "Second")):
        widget.setWindowTitle(title)
        widget.resize(480, 320)
        widget.show()
        wait_for(lambda rows: title in rows)
    rows = modes(0, 0)
    assert not any(row["floating"] for row in rows.values())
    a, b = rows["First"]["address"], rows["Second"]["address"]

    # Layout-aware dispatch allows an off-screen column to stay maximized.
    for address in (a, b):
        dispatch(f'hl.dispatch(hl.dsp.window.fullscreen({{mode="maximized", window="address:{address}"}}))')
    rows = modes(0, 1)
    assert abs(rows["Second"]["at"][0] - monitors[0]["x"]) < rows["Second"]["size"][0] / 2

    def control(address, action):
        return f'hl.plugin.luna.control("{address[2:]}", "{action}")'

    def move(workspace):
        return f'hl.dispatch(hl.dsp.window.move({{workspace="{workspace}", window="address:{b}"}}))'

    dispatch(move(2), control(a, "maximize"))
    modes(1, 1)
    dispatch(move(1))
    assert_fits(modes(1, 0)["Second"])

    dispatch(control(a, "restore"), control(a, "toggleFloat"))
    rows = modes(0, 0)
    original = rows["First"]
    assert original["floating"] and rows["Second"]["floating"]
    dispatch(control(a, "maximize"), control(b, "maximize"))
    restored = modes(0, 1)["First"]
    assert (restored["at"], restored["size"]) == (original["at"], original["size"])
    dispatch(move(2), control(a, "maximize"))
    modes(1, 1)
    dispatch(move(1))
    modes(1, 0)
    dispatch(move(2), control(b, "maximize"))
    modes(1, 1)
    # A workspace passed through on the way to another keeps its resident.
    dispatch(move(1), move(3), control(b, "maximize"))
    modes(1, 1)
    # An explicit maximize in the same dispatch supersedes the move.
    dispatch(move(1), control(b, "maximize"))
    modes(0, 1)
    dispatch(control(b, "minimize"), control(a, "maximize"), control(b, "maximize"))
    modes(0, 1)
    dispatch(control(b, "fullscreen"))
    modes(0, 2)
    second.close()
    wait_for(lambda rows: "Second" not in rows)
    dispatch(control(a, "maximize"))
    wait_for(lambda rows: rows["First"]["fullscreen"] == 1)

    # Dwindle can decline the incoming maximization itself. The new float
    # must still fit even when the source tile touched two screen edges.
    dispatch(control(a, "restore"), 'hl.config({general={layout="dwindle"}})')
    wait_for(lambda rows: rows["First"]["fullscreen"] == 0)
    dispatch(control(a, "toggleFloat"), control(a, "maximize"))
    wait_for(lambda rows: not rows["First"]["floating"] and rows["First"]["fullscreen"] == 1)
    dispatch('hl.dispatch(hl.dsp.focus({workspace="2"}))')
    neighbor = QWidget()
    neighbor.setWindowTitle("Neighbor")
    neighbor.show()
    wait_for(lambda rows: "Neighbor" in rows)
    second.showNormal()
    rows = modes(1, 0)
    assert not any(row["floating"] for row in rows.values())
    b = rows["Second"]["address"]
    dispatch(control(b, "maximize"))
    modes(1, 1)
    dispatch(move(1))
    assert_fits(modes(1, 0)["Second"])
    app.closeAllWindows()


if __name__ == "__main__":
    main()
