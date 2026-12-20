import QtQuick
import QtQuick.Controls
import qs.Commons

ToolTip {
    id: tip
    delay: 500
    timeout: 5000
    padding: Style.space(4)
    margins: Style.space(2)
    width: Math.min(implicitWidth, Style.space(400), Math.max(1, (parent?.Window.width ?? 404) - 2 * margins))
    contentItem: Text {
        text: tip.text
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: "black"
        font.family: Style.font.family
        font.pixelSize: Style.font.body
    }
    background: Rectangle {
        color: "#ffffe1"
        border.color: "black"
    }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Style.duration(200) }
    }
    exit: Transition {}
}
