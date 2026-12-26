import QtQuick
import QtQuick.Controls as C
import "Tokens.js" as K1

Flickable {
    id: column
    property QtObject metrics: Theme
    property int rowHeight: metrics.space(K1.menuRow)
    readonly property real usableWidth: Math.max(0, width - (scrollbar.visible ? scrollbar.width : 0))
    contentWidth: width
    clip: true
    pixelAligned: true
    boundsBehavior: Flickable.StopAtBounds
    function alignRows() {
        const nearest = Math.round(contentY / rowHeight) * rowHeight
        contentY = Math.max(0, Math.min(nearest, contentHeight - height))
    }
    C.ScrollBar.vertical: ScrollBar {
        id: scrollbar
        metrics: column.metrics
        Accessible.name: column.Accessible.name
        lineHeight: column.rowHeight
        onPressedChanged: if (!pressed) column.alignRows()
    }
    onMovementEnded: alignRows()
}
