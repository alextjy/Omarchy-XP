import QtQuick
import "Tokens.js" as K1

// Keep the same button instances and tab order when the labels outgrow a row.
Grid {
    property QtObject metrics: Theme
    required property int availableWidth
    readonly property var visibleButtons: visibleChildren.filter(item => item.implicitWidth > 0)
    readonly property bool stacked: {
        let occupied = -spacing
        for (const button of visibleButtons) occupied += button.implicitWidth + spacing
        return occupied > availableWidth
    }
    columns: stacked ? 1 : Math.max(1, visibleButtons.length)
    spacing: metrics.space(K1.gap)
}
