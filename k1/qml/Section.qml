pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import "Tokens.js" as K1

GroupBox {
    id: group
    property QtObject metrics: Theme
    Accessible.role: Accessible.Grouping
    Accessible.name: title
    property bool showHeading: true
    width: parent.width
    padding: 0
    topPadding: showHeading ? heading.implicitHeight + group.metrics.space(K1.tight) : 0
    background: null
    label: Text {
        id: heading
        visible: group.showHeading
        Accessible.ignored: true
        width: group.width
        topPadding: group.metrics.space(K1.tight)
        bottomPadding: topPadding
        leftPadding: group.metrics.space(K1.tight)
        rightPadding: leftPadding
        text: group.title
        textFormat: Text.PlainText
        font.family: group.metrics.font.family
        font.pixelSize: group.metrics.space(K1.small)
        font.weight: Font.DemiBold
        color: K1.link
        wrapMode: Text.Wrap
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.line }
    }
}
