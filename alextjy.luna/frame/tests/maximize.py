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
    def matches(rows):
        return all(title in rows and rows[title]["fullscreen"] == rows[title]["fullscreenClient"] == mode
                   for title, mode in (("First", first), ("Second", second)))

    return wait_for(matches)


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

    def control(address, action):
        return f'hl.plugin.luna.control("{address[2:]}", "{action}")'

    def move(workspace):
        return f'hl.dispatch(hl.dsp.window.move({{workspace="{workspace}", window="address:{b}"}}))'

    def switch(address):
        dispatch(control(address, "focus"))
        rows = modes(1, 1)
        assert query("activewindow")["address"] == address
        return rows

    def native_maximize(address):
        dispatch(control(address, "focus"),
                 f'hl.dispatch(hl.dsp.window.fullscreen({{mode="maximized", window="address:{address}"}}))')

    # Layout-aware shortcuts keep the off-screen scrolling column maximized.
    native_maximize(a)
    modes(1, 0)
    native_maximize(b)
    for address, title in ((a, "First"), (b, "Second")):
        row = switch(address)[title]
        assert not row["floating"]
        assert abs(row["at"][0] - monitors[0]["x"]) < row["size"][0] / 2

    dispatch(control(a, "restore"))
    modes(0, 1)
    dispatch(control(b, "restore"))
    modes(0, 0)
    dispatch(control(a, "focus"), control(a, "toggleFloat"), control(b, "focus"), control(b, "toggleFloat"))
    original = wait_for(lambda rows: all(row["floating"] for row in rows.values()))
    dispatch(control(a, "maximize"), control(b, "maximize"))
    both = modes(1, 1)
    for address in (a, b, a):
        rows = switch(address)
        for title, row in rows.items():
            assert (row["at"], row["size"]) == (both[title]["at"], both[title]["size"])

    dispatch(control(a, "restore"))
    first_box = modes(0, 1)["First"]
    assert (first_box["at"], first_box["size"]) == (original["First"]["at"], original["First"]["size"])
    assert query("activewindow")["address"] == a
    native_maximize(a)
    modes(1, 1)
    dispatch(move(2))
    modes(1, 1)
    # Moving on before the idle callback must cancel the previous arrival.
    dispatch(move(1), move(3))
    assert modes(1, 1)["Second"]["workspace"]["name"] == "3"
    dispatch(move(1), control(b, "maximize"))
    switch(b)
    dispatch(control(b, "minimize"))
    wait_for(lambda rows: rows["Second"]["workspace"]["name"] == "special:minimized")
    wait_for(lambda rows: rows["First"]["fullscreen"] == 1 and query("activewindow").get("address") == a)
    switch(b)
    switch(a)
    dispatch(control(b, "fullscreen"))
    modes(1, 2)
    assert query("activewindow")["address"] == b
    second.close()
    wait_for(lambda rows: "Second" not in rows and rows["First"]["fullscreen"] == 1)

    # A maximized tile moved into another maximized workspace keeps its
    # mode. Its restored floating geometry must fit on the destination.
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
    modes(1, 1)
    switch(a)
    switch(b)
    dispatch(control(b, "restore"))
    assert_fits(modes(1, 0)["Second"])
    app.closeAllWindows()


if __name__ == "__main__":
    main()
