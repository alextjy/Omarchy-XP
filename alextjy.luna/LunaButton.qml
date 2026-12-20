import QtQuick
import QtQuick.Controls
import qs.Commons

AbstractButton {
    id: button
    property bool primary: false
    property bool acceptsReturn: true
    implicitWidth: Math.max(Style.space(75), contentItem.implicitWidth + Style.space(20))
    implicitHeight: Style.space(23)
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Keys.onPressed: event => {
        if (!acceptsReturn || (event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter)) return
        event.accepted = true
        if (!event.isAutoRepeat) click()
    }
    contentItem: Text {
        text: button.text
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: button.enabled ? "black" : "#a1a192"
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        transform: Translate {
            x: button.down ? 1 : 0
            y: button.down ? 1 : 0
        }
        elide: Text.ElideRight
    }
    background: ButtonFace {
        available: button.enabled
        primary: button.primary || button.visualFocus
        hot: button.hovered
        down: button.down
        LunaFocus {
            anchors.fill: parent
            anchors.margins: 4
            visible: button.visualFocus
        }
    }
}
