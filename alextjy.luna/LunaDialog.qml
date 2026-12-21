import QtQuick
import qs.Commons

LunaFrame {
    id: title
    required property string text
    required property var strings
    required property int workHeight
    Accessible.role: Accessible.Dialog
    Accessible.name: text
    property point offset: Qt.point(0, 0)
    readonly property int travelX: Math.max(0, Math.floor((Window.width - width) / 2))
    readonly property int travelY: Math.max(0, Math.floor((workHeight - height) / 2))
    transform: Translate {
        id: titleMotion
        readonly property int centerOffset: Math.round((title.workHeight - title.Window.height) / 2)
        x: Math.max(-title.travelX, Math.min(title.travelX, title.offset.x))
        y: centerOffset + Math.max(-title.travelY, Math.min(title.travelY, title.offset.y))
    }
    Keys.onPressed: event => {
        if (event.key === Qt.Key_F4 && (event.modifiers & Qt.AltModifier)) {
            event.accepted = true
            dismiss()
        }
    }
    signal dismiss()
    readonly property alias caption: header

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }
    Item {
        id: header
        width: parent.width
        height: 29
        MouseArea {
            anchors.fill: parent
            property point grab
            onPressed: event => grab = Qt.point(event.x, event.y)
            onPositionChanged: event => {
                if (!pressed) return
                const x = Math.round(event.x - grab.x + titleMotion.x)
                const y = Math.round(event.y - grab.y + titleMotion.y - titleMotion.centerOffset)
                title.offset = Qt.point(Math.max(-title.travelX, Math.min(title.travelX, x)),
                                        Math.max(-title.travelY, Math.min(title.travelY, y)))
            }
        }
        Text {
            Accessible.ignored: true
            anchors.verticalCenter: parent.verticalCenter
            x: Style.space(10)
            width: Math.max(0, closeButton.x - x - Style.space(6))
            elide: Text.ElideRight
            color: title.captionColor
            text: title.text
            textFormat: Text.PlainText
            font.family: Style.font.family
            font.pixelSize: Style.font.title
            font.bold: true
            style: title.captionStyle
            styleColor: "#0a1883"
        }
        Image {
            id: closeButton
            anchors.right: parent.right
            anchors.rightMargin: Style.space(5)
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(parent.height - 6, Style.space(21))
            height: width
            source: "frame/buttons.png"
            readonly property int row: (title.captionActive ? 0 : 4) + (close.containsPress ? 2 : close.containsMouse ? 1 : 0)
            sourceClipRect: Qt.rect(0, row * 21, 21, 21)
            LunaTip {
                text: title.strings.t("close")
                visible: close.containsMouse && !close.pressed
            }
            MouseArea {
                id: close
                hoverEnabled: true
                Accessible.role: Accessible.Button
                Accessible.name: title.strings.t("close")
                Accessible.description: title.text
                Accessible.onPressAction: if (visible && enabled) title.dismiss()
                anchors.fill: parent
                onClicked: title.dismiss()
            }
        }
    }
}
