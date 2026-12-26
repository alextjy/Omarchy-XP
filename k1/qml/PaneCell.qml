import QtQuick
import "Tokens.js" as K1

// Rounding boundaries instead of individual widths uses every logical pixel.
Loader {
    id: cell
    required property PaneStrip strip
    required property int index
    required property string modelData
    readonly property real span: strip.width / Math.max(1, strip.count)
    visible: !strip.compact || strip.current === modelData
    x: strip.compact ? 0 : Math.round(index * span)
    width: strip.compact ? strip.width : Math.round((index + 1) * span) - x
    height: parent.height

    Rectangle {
        visible: !cell.strip.compact && cell.index > 0
        height: parent.height
        width: 1
        color: K1.warmRule
        Rectangle { x: 1; width: 1; height: parent.height; color: K1.notePaper }
    }
    Rectangle {
        visible: cell.strip.dropTarget === cell.modelData
        anchors.fill: parent
        border.width: cell.strip.metrics.space(2)
        border.color: K1.hot
        color: Qt.alpha(K1.bright, 0.16)
        z: 5
    }
}
