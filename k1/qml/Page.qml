import QtQuick
import "Tokens.js" as K1

// The navigation rail and this page share a parent. A narrow host can
// replace the rail with an overlaid browser without changing the content.
Rectangle {
    property QtObject metrics: Theme
    property Item navigation
    property bool overlay: false
    readonly property int inset: metrics.space(width < metrics.space(400) ? K1.inset
        : width < metrics.space(560) ? K1.group : K1.pad)
    color: K1.paper
    anchors {
        top: parent.top
        bottom: parent.bottom
        left: navigation && !overlay ? navigation.right : parent.left
        right: parent.right
    }
}
