import QtQuick
import "Tokens.js" as K1

Text {
    id: label
    property QtObject metrics: Theme
    property bool compact: false
    Accessible.role: Accessible.Heading
    Accessible.name: text
    textFormat: Text.PlainText
    verticalAlignment: Text.AlignVCenter
    wrapMode: Text.Wrap
    maximumLineCount: 2
    font.family: metrics.font.family
    font.weight: Font.DemiBold
    font.pixelSize: metrics.space(compact ? K1.title : K1.heading)
    color: K1.ink
    elide: Text.ElideRight
    HoverHandler { id: hover }
    Tip { metrics: label.metrics; visible: label.truncated && hover.hovered; text: label.text }
}
