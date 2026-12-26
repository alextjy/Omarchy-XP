import QtQuick

Image {
    id: mark
    property QtObject metrics: Theme
    property bool checked: false
    property bool hot: false
    property bool down: false
    readonly property int frame: (checked ? 4 : 0) + (!enabled ? 3 : down ? 2 : hot ? 1 : 0)

    width: metrics.space(13)
    height: width
    source: Qt.resolvedUrl("../controls/checkbox.png")
    sourceClipRect: Qt.rect(0, frame * 13, 13, 13)
    smooth: false
}
