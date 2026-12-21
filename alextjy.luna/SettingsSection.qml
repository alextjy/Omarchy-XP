pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons

GroupBox {
    id: group
    Accessible.role: Accessible.Grouping
    Accessible.name: title
    property string art: ""
    readonly property bool showArt: !!art && width >= Style.space(425)
    property bool dense: false
    width: parent.width
    leftPadding: Style.space(showArt ? 60 : 16)
    rightPadding: Style.space(16)
    topPadding: Style.space(dense ? 19 : 22)
    bottomPadding: Style.space(dense ? 7 : 12)
    background: BorderImage {
        y: Style.space(8)
        width: group.width
        height: group.height - y
        source: "files/art/groupbox.png"
        border { left: 6; right: 6; top: 6; bottom: 6 }
        smooth: false
        Image {
            visible: group.showArt
            x: Style.space(14)
            y: Style.space(17)
            width: Style.space(32)
            height: width
            mipmap: true
            source: !group.showArt ? "" : group.art === "usb" ? "files/art/usb.png" : "art/" + group.art + ".png"
        }
    }
    label: Item {
        x: Style.space(9)
        width: Math.min(group.width - 2 * x, heading.implicitWidth + Style.space(8))
        height: heading.implicitHeight
        clip: true
        Rectangle { anchors.fill: parent; color: "#fbfbfa" }
        Text {
            id: heading
            Accessible.ignored: true
            anchors.centerIn: parent
            width: parent.width - Style.space(8)
            elide: Text.ElideRight
            text: group.title
            textFormat: Text.PlainText
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            color: "#0046d5"
        }
    }
}
