import QtQuick
import "Tokens.js" as K1

Item {
    id: face
    property QtObject metrics: Theme
    property bool hot: false
    property bool down: false
    property bool focused: false
    required property real centerX
    readonly property int thumbWidth: metrics.space(11)

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        x: Math.floor(face.thumbWidth / 2)
        width: Math.max(0, face.width - 2 * x)
        height: face.metrics.space(K1.tight)
        color: K1.railStart
        border.color: K1.field
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.paper }
    }
    Image {
        anchors.verticalCenter: parent.verticalCenter
        width: face.thumbWidth
        height: face.metrics.space(21)
        x: Math.round(face.centerX - width / 2)
        source: "../controls/thumb.png"
        readonly property int frame: !enabled ? 4 : face.down ? 2 : face.hot ? 1 : face.focused ? 3 : 0
        sourceClipRect: Qt.rect(0, frame * 21, 11, 21)
        smooth: false
    }
}
