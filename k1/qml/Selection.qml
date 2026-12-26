import QtQuick
import "Tokens.js" as K1

// Decoration only. The owning control keeps focus, accessibility and input.
Rectangle {
    id: highlight
    property QtObject metrics: Theme
    property bool selected: false
    property bool hovered: false
    property bool pressed: false
    property bool navigation: false
    color: pressed ? K1.active : selected ? (navigation ? K1.active : K1.mark)
        : hovered ? K1.hover : "transparent"

    Rectangle {
        visible: highlight.selected
        width: highlight.metrics.space(K1.stripe)
        height: parent.height
        color: K1.accent
    }
}
