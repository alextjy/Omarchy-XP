import QtQuick
import "Tokens.js" as K1

Rectangle {
    id: rail
    property QtObject metrics: Theme
    implicitWidth: rail.metrics.space(K1.rail)
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0; color: K1.railStart }
        GradientStop { position: 1; color: K1.railEnd }
    }
    Rectangle {
        width: 1
        height: parent.height
        anchors.right: parent.right
        color: K1.railBorder
    }
}
