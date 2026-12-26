import QtQuick
import "Tokens.js" as K1

Item {
    id: header
    required property Item page
    property QtObject metrics: Theme
    property bool compact: false
    readonly property int padding: metrics.space(compact ? K1.gap : K1.inset)
    readonly property int gap: metrics.space(K1.gap)
    readonly property int innerWidth: Math.max(0, width - 2 * page.inset)
    anchors { top: page.top; left: page.left; right: page.right }
    implicitHeight: metrics.space(K1.buttonHeight) + 2 * padding + 1
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.line }
}
