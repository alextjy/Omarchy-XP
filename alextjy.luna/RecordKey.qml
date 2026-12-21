import QtQuick
import "TouchOptions.js" as Touch

LunaButton {
    required property var strings
    property bool recording: false
    readonly property bool canRecord: activeFocus && enabled && visible
    required property string contextLabel
    Accessible.name: contextLabel + " · " + text
    Accessible.pressed: recording || down
    acceptsReturn: !recording
    signal captured(string mods, string key)
    text: strings.t(recording ? "pressKey" : "recordKey")
    primary: recording
    onClicked: {
        forceActiveFocus()
        recording = canRecord && !recording
    }
    onCanRecordChanged: if (!canRecord) recording = false
    Keys.onPressed: event => {
        if (!recording) return
        event.accepted = true
        if (event.key === Qt.Key_Escape) {
            recording = false
            return
        }
        // Qt Wayland reports the XKB scan code (evdev code + 8).
        const key = Object.keys(Touch.codes).find(name => Touch.codes[name] === event.nativeScanCode - 8)
        if (!key || event.isAutoRepeat) return
        const mods = []
        if (event.modifiers & Qt.ControlModifier) mods.push("Ctrl")
        if (event.modifiers & Qt.AltModifier) mods.push("Alt")
        if (event.modifiers & Qt.ShiftModifier) mods.push("Shift")
        if (event.modifiers & Qt.MetaModifier) mods.push("Super")
        recording = false
        captured(mods.join("+"), key)
    }
}
