import QtQuick
import "Tokens.js" as K1

WindowFrame {
    id: title
    required property string text
    property QtObject metrics: Theme
    required property string closeLabel
    required property int workHeight
    property bool systemWindow: false
    property string minimizeLabel: ""
    signal minimize()
    Accessible.role: Accessible.Dialog
    Accessible.name: text
    property point offset: Qt.point(0, 0)
    readonly property point visualCenter: Qt.point(width / 2 + titleMotion.x, height / 2 + titleMotion.y)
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
        height: K1.frameHeight
        MouseArea {
            anchors.fill: parent
            property point grab
            onPressed: event => {
                grab = Qt.point(event.x, event.y)
                if (title.systemWindow) title.Window.window.startSystemMove()
            }
            onPositionChanged: event => {
                if (!pressed || title.systemWindow) return
                const x = Math.round(event.x - grab.x + titleMotion.x)
                const y = Math.round(event.y - grab.y + titleMotion.y - titleMotion.centerOffset)
                title.offset = Qt.point(Math.max(-title.travelX, Math.min(title.travelX, x)),
                                        Math.max(-title.travelY, Math.min(title.travelY, y)))
            }
        }
        Text {
            Accessible.ignored: true
            anchors.verticalCenter: parent.verticalCenter
            x: title.metrics.space(K1.inset)
            width: Math.max(0, actions.x - x - title.metrics.space(K1.gap))
            elide: Text.ElideRight
            color: title.captionColor
            text: title.text
            textFormat: Text.PlainText
            font.family: title.metrics.font.family
            font.pixelSize: title.metrics.font.title
            font.bold: true
            style: title.captionStyle
            styleColor: K1.captionShadow
        }
        component CaptionButton: Image {
            id: button
            required property int column
            required property string label
            signal activated()
            width: Math.min(header.height - 6, title.metrics.space(K1.frameButton))
            height: width
            source: "../controls/buttons.png"
            readonly property int row: (title.captionActive ? 0 : 4) + (input.containsPress ? 2 : input.containsMouse ? 1 : 0)
            sourceClipRect: Qt.rect(column * K1.frameButton, row * K1.frameButton, K1.frameButton, K1.frameButton)
            Tip {
                metrics: title.metrics
                text: button.label
                visible: input.containsMouse && !input.pressed
            }
            MouseArea {
                id: input
                hoverEnabled: true
                Accessible.role: Accessible.Button
                Accessible.name: button.label
                Accessible.description: title.text
                Accessible.onPressAction: if (visible && enabled) button.activated()
                anchors.fill: parent
                onClicked: button.activated()
            }
        }
        Row {
            id: actions
            anchors.right: parent.right
            anchors.rightMargin: title.metrics.space(K1.tight)
            anchors.verticalCenter: parent.verticalCenter
            spacing: title.metrics.space(K1.tight)
            CaptionButton {
                objectName: visible ? "minimizeWindow" : ""
                visible: !!title.minimizeLabel
                column: 3
                label: title.minimizeLabel
                onActivated: title.minimize()
            }
            CaptionButton {
                column: 0
                label: title.closeLabel
                onActivated: title.dismiss()
            }
        }
    }
}
