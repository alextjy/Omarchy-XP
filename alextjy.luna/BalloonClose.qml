import QtQuick
import qs.Commons

Rectangle {
    Accessible.ignored: true
    required property bool hot
    required property bool down
    width: Style.space(16)
    height: width
    radius: Style.space(3)
    color: down ? "#e4e1cf" : hot ? "#ffffff" : "#fffef2"
    border.color: hot ? "#316ac5" : "#aca899"
    Image {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: down ? 1 : 0
        width: Style.space(11)
        height: width
        source: "frame/menu.png"
        sourceClipRect: Qt.rect(0, 0, 13, 13)
        opacity: hot ? 1 : 0.75
    }
}
