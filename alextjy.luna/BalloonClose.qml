import QtQuick
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Rectangle {
    Accessible.ignored: true
    required property bool hot
    required property bool down
    width: Style.space(16)
    height: width
    radius: Style.space(3)
    color: down ? K1.dialog : hot ? K1.paper : K1.notePaper
    border.color: hot ? K1.blue : K1.warmEdge
    Image {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: down ? 1 : 0
        width: Style.space(11)
        height: width
        source: "../k1/controls/menu.png"
        sourceClipRect: Qt.rect(0, 0, 13, 13)
        opacity: hot ? 1 : 0.75
    }
}
