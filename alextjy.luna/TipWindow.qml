import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.Commons
import "../k1/qml/Tokens.js" as K1

// Both the caption and the taskbar need a tooltip outside the owning surface.
PanelWindow {
    id: tip
    required property bool locked
    property var owner: null
    property point origin: Qt.point(0, 0)
    property bool above: false
    property bool live: false
    readonly property int inset: Style.space(K1.gap)

    function showAt(item, text, x, y, fromBar = false) {
        dismiss()
        if (locked || !text) return
        live = typeof text === "function"
        label.text = live ? Qt.binding(text) : text
        origin = Qt.point(Math.round(x), Math.round(y))
        above = fromBar
        delay.interval = warm.running ? 100 : 500
        delay.restart()
        owner = item
    }

    function showButton(item, text) {
        const bar = item.QsWindow.window
        if (bar) showAt(item, text, item.mapToItem(null, item.width / 2, 0).x,
                        bar.screen.height - bar.height - Style.space(2), true)
    }

    function showGesture(item, text, x, y) {
        dismiss()
        if (locked || !text) return
        live = false
        label.text = text
        above = y > implicitHeight + Style.space(12)
        origin = Qt.point(Math.round(x), Math.round(y + (above ? -Style.space(12) : Style.space(20))))
        owner = item
        timeout.restart()
    }

    function dismiss(item = null) {
        if (item && item !== owner) return
        if (visible && !locked) warm.restart()
        owner = null
        delay.stop()
        timeout.stop()
        if (live) label.text = ""
    }

    onLockedChanged: if (locked) dismiss()
    Timer { id: warm; interval: 500 }
    Timer { id: delay; interval: 500; onTriggered: if (tip.owner && !tip.live) timeout.restart() }
    Timer { id: timeout; interval: 5000 }

    visible: !!owner && !locked && (live ? !delay.running : timeout.running)
    anchors { left: true; top: true }
    margins.left: Math.max(0, Math.round(Math.min(origin.x - (above ? implicitWidth / 2 : 0),
                                                 (screen?.width ?? 0) - implicitWidth)))
    margins.top: Math.max(0, Math.min(origin.y - (above ? implicitHeight : 0), (screen?.height ?? 0) - implicitHeight))
    implicitWidth: Math.min(screen?.width ?? 0, Style.space(520), Math.ceil(label.implicitWidth) + 2 * inset)
    implicitHeight: Math.ceil(label.implicitHeight) + 2 * inset
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.namespace: "luna-window-tip"
    WlrLayershell.layer: WlrLayer.Overlay
    mask: Region {}
    color: "transparent"
    onVisibleChanged: if (visible) appear.restart()

    Rectangle {
        anchors.fill: parent
        color: K1.tooltip
        border.color: K1.muted
        NumberAnimation on opacity {
            id: appear
            running: false
            from: 0
            to: 1
            duration: Style.duration(K1.localMs)
        }
        Text {
            id: label
            anchors.centerIn: parent
            width: Math.max(0, parent.width - 2 * tip.inset)
            textFormat: Text.PlainText
            elide: Text.ElideRight
            wrapMode: Text.Wrap
            maximumLineCount: tip.live ? 14 : 4
            color: K1.text
            font.family: Style.font.family
            font.pixelSize: Style.font.body
        }
    }
}
