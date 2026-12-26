import QtQuick
import QtQuick.Controls
import "Tokens.js" as K1

ToolTip {
    id: tip
    property QtObject metrics: Theme
    delay: 500
    timeout: 5000
    padding: tip.metrics.space(K1.gap)
    margins: tip.metrics.space(K1.tight)
    width: Math.min(implicitWidth, tip.metrics.space(400), Math.max(1, (parent?.Window.width ?? 404) - 2 * margins))
    contentItem: Text {
        text: tip.text
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: K1.text
        font.family: tip.metrics.font.family
        font.pixelSize: tip.metrics.font.body
    }
    background: Rectangle {
        color: K1.tooltip
        border.color: K1.muted
    }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: tip.metrics.duration(K1.localMs) }
    }
    exit: Transition {}
}
