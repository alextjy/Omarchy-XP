import QtQuick
import "Artwork.js" as Artwork
import Quickshell
import Quickshell.Wayland
import qs.Commons
import "../k1/qml/Tokens.js" as K1

// XP leaves the chosen command at the mouse position while the rest of
// the menu closes. A small input-transparent surface lets the action run
// immediately, even when a new window takes focus.
PanelWindow {
    id: effect
    required property bool locked
    property var appLibrary: null
    property var row: ({})
    property bool large: false
    readonly property bool snap: row.snapIcon !== undefined

    function play(item, bounds, big = false) {
        if (!locked) Quickshell.execDetached(["omarchy-shell", "-q", "alextjy.luna", "sound", "menu-click"])
        if (locked || Style.reduceMotion || !item?.label || bounds.width <= 0) return
        row = item
        large = big
        margins.left = Math.max(0, Math.round(bounds.x))
        margins.top = Math.max(0, Math.round(bounds.y))
        implicitWidth = Math.round(bounds.width)
        implicitHeight = Math.round(bounds.height)
        fade.restart()
    }

    visible: fade.running && !locked
    anchors { left: true; top: true }
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.namespace: "luna-selection"
    WlrLayershell.layer: WlrLayer.Overlay
    color: "transparent"
    mask: Region {}
    onLockedChanged: if (locked) fade.stop()

    LunaSelection {
        anchors.fill: parent
        selected: true
        NumberAnimation on opacity {
            id: fade
            running: false
            from: 0.65
            to: 0
            duration: Style.duration(K1.localMs)
        }
        Image {
            visible: !!effect.row.art || effect.row.glyph !== undefined
            x: Style.space(effect.row.glyph !== undefined ? 1 : 4)
            anchors.verticalCenter: parent.verticalCenter
            width: Style.space(effect.large ? 28 : effect.row.art ? 16 : 13)
            height: width
            fillMode: Image.PreserveAspectFit
            mipmap: true
            source: effect.row.art ? Artwork.source(effect.row.art)
                : effect.row.glyph !== undefined ? "../k1/controls/menu.png" : ""
            sourceClipRect: effect.row.glyph !== undefined
                ? Qt.rect(effect.row.glyph * 13, 0, 13, 13) : Qt.rect(0, 0, 0, 0)
        }
        Image {
            visible: effect.snap
            x: Style.space(4)
            anchors.verticalCenter: parent.verticalCenter
            width: Style.space(15)
            height: width
            source: visible ? "../k1/controls/gesture-buttons.png" : ""
            sourceClipRect: Qt.rect((effect.row.snapIcon ?? 0) * 21, 0, 21, 21)
        }
        AppIcon {
            appLibrary: effect.appLibrary
            visible: !!effect.row.app
            x: Style.space(4)
            width: Style.space(effect.large ? 28 : 16)
            anchors.verticalCenter: parent.verticalCenter
            entry: effect.row.app ?? null
        }
        Text {
            x: effect.row.gutter ?? Style.space(effect.large ? 39 : 17)
            width: Math.max(0, parent.width - x - hint.width - Style.space(effect.large ? 5 : 20))
            anchors.verticalCenter: parent.verticalCenter
            text: effect.row.label ?? ""
            textFormat: Text.PlainText
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            font.bold: !!effect.row.bold
            elide: Text.ElideRight
            color: K1.selectedText
        }
        Text {
            id: hint
            anchors.right: parent.right
            anchors.rightMargin: Style.space(K1.group)
            anchors.verticalCenter: parent.verticalCenter
            text: effect.row.hint ?? ""
            width: Math.min(implicitWidth, parent.width * 0.4)
            elide: Text.ElideRight
            font.bold: !!effect.row.bold
            textFormat: Text.PlainText
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            color: K1.selectedText
        }
    }
}
