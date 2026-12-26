import QtQuick

Image {
    id: arrow
    property QtObject metrics: Theme
    property bool hot: false
    property bool down: false
    readonly property int frame: !enabled ? 3 : down ? 2 : hot ? 1 : 0

    width: metrics.space(17)
    source: Qt.resolvedUrl("../controls/combo.png")
    sourceClipRect: Qt.rect(0, frame * 16, 15, 16)
    Image {
        anchors.centerIn: parent
        source: Qt.resolvedUrl("../controls/combo-arrow.png")
        sourceClipRect: Qt.rect(0, arrow.frame * 7, 10, 7)
        width: arrow.metrics.space(10)
        height: arrow.metrics.space(7)
        smooth: false
    }
}
