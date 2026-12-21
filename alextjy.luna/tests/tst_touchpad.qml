import QtTest
import "../TouchpadOptions.js" as Touchpad

TestCase {
    name: "TouchpadOptions"

    function test_inheritUntilEdited() {
        const status = {sensitivity: -0.1, scroll_factor: 0.7200000286, drag_3fg: 2, tap_to_click: true}
        const inherited = Touchpad.normalize(undefined, status)
        compare(inherited.sensitivity, 45)
        compare(inherited.scroll_factor, 72)
        compare(inherited.drag_3fg, 2)
        compare(Touchpad.luaTable(inherited), "{}")
        const edited = Touchpad.normalize({tap_to_click: false, drag_3fg: 0}, status)
        compare(Touchpad.luaTable(edited), "{tap_to_click=false,drag_3fg=0}")
        compare(edited.scroll_factor, 72)
    }

    function test_speedRanges() {
        const minimum = Touchpad.normalize({sensitivity: 0, scroll_factor: 5})
        const maximum = Touchpad.normalize({sensitivity: 100, scroll_factor: 300})
        compare(Touchpad.luaTable(minimum), "{sensitivity=-1,scroll_factor=0.05}")
        compare(Touchpad.luaTable(maximum), "{sensitivity=1,scroll_factor=3}")
    }

    function test_invalidPreferencesStayOutOfLua() {
        const invalid = Touchpad.normalize({
            sensitivity: "0}; other()", tap_to_click: 1, scroll_factor: 0, natural_scroll: "false",
            drag_3fg: 3, drag_lock: 1.5, unknown: true
        })
        compare(Touchpad.luaTable(invalid), "{}")
        verify(!invalid.dragSupported)
        compare(invalid.devices, -1)
    }

    function test_resetPreservesUnknownSettings() {
        const saved = {drag_3fg: 1, future: "keep"}
        const next = Touchpad.change(saved, "drag_3fg", 2)
        compare(saved.drag_3fg, 1)
        compare(Touchpad.luaTable(Touchpad.normalize(next)), "{drag_3fg=2}")
        compare(Touchpad.change(next, "reset", null), {future: "keep"})
    }
}
