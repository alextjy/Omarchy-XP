import QtQuick
import "Tokens.js" as K1

Rectangle {
    id: bar
    required property Item page
    property QtObject metrics: Theme
    property bool emphasized: false
    readonly property int margin: page.inset
    readonly property int gap: metrics.space(K1.gap)
    readonly property int available: Math.max(0, width - 2 * margin)
    anchors { left: page.left; right: page.right; bottom: page.bottom }
    implicitHeight: metrics.space(K1.buttonHeight) + 2 * gap
    color: emphasized ? K1.railEnd : K1.paper
    Rectangle { width: parent.width; height: 1; color: bar.emphasized ? K1.line : K1.rule }
}
