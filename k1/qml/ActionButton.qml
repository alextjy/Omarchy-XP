import QtQuick
import QtQuick.Controls
import "Tokens.js" as K1

AbstractButton {
    id: button
    property QtObject metrics: Theme
    property bool primary: false
    property bool acceptsReturn: true
    implicitWidth: Math.max(button.metrics.space(76), contentItem.implicitWidth + button.metrics.space(K1.pad))
    implicitHeight: button.metrics.space(K1.buttonHeight)
    width: parent instanceof ActionRow && parent.stacked ? parent.availableWidth : implicitWidth
    hoverEnabled: true
    Accessible.name: text
    focusPolicy: Qt.StrongFocus
    Keys.onPressed: event => {
        if (!acceptsReturn || (event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter)) return
        event.accepted = true
        if (!event.isAutoRepeat) click()
    }
    contentItem: Text {
        text: button.text
        textFormat: Text.PlainText
        font.family: button.metrics.font.family
        font.pixelSize: button.metrics.font.body
        color: button.enabled ? K1.text : K1.disabled
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        transform: Translate {
            x: button.down ? 1 : 0
            y: button.down ? 1 : 0
        }
        elide: Text.ElideRight
        Tip {
            metrics: button.metrics
            visible: button.hovered && !button.down && parent.truncated
            text: button.text
        }
    }
    background: ButtonFace {
        available: button.enabled
        primary: button.primary || button.visualFocus
        hot: button.hovered
        down: button.down
        FocusRing {
            anchors.fill: parent
            anchors.margins: button.metrics.space(K1.tight)
            visible: button.visualFocus
        }
    }
}
