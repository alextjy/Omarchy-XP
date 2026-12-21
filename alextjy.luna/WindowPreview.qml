pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons

// Both the taskbar and the overview show the original client inside a Luna frame.
Item {
    id: card
    required property var task
    readonly property var window: task?.window
    required property var entry
    required property var appLibrary
    required property int limitWidth
    required property int limitHeight
    property bool selected: false
    property bool hot: false
    property bool minimized: !!task?.minimized
    property bool captionActive: !minimized && !!window?.activated
    readonly property string title: window?.title || entry?.name || window?.appId || ""
    readonly property int rim: Style.space(4)
    readonly property int caption: Math.max(29, Style.font.body + Style.space(10))
    readonly property real aspect: feed.hasContent && feed.sourceSize.height > 0
        ? feed.sourceSize.width / feed.sourceSize.height : 1.6
    readonly property int imageHeight: Math.max(1, Math.min(limitHeight - caption - rim,
        Math.round((limitWidth - 2 * rim) / aspect)))
    implicitWidth: Math.max(1, Math.min(limitWidth, Math.max(Style.space(112), Math.round(imageHeight * aspect) + 2 * rim)))
    implicitHeight: imageHeight + caption + rim

    Rectangle {
        x: Style.space(3)
        y: Style.space(5)
        width: parent.width
        height: parent.height
        radius: Style.space(8)
        color: "#59001749"
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: -Style.space(4)
        radius: Style.space(9)
        visible: card.selected || card.hot
        color: card.selected ? "#ffb42c" : "#94caff"
        border.width: Style.space(2)
        border.color: card.selected ? "#fff3a2" : "#edf8ff"
    }
    LunaFrame {
        id: frame
        anchors.fill: parent
        captionActive: card.captionActive
    }
    AppIcon {
        id: icon
        x: Style.space(7)
        y: Math.round((card.caption - height) / 2)
        width: Style.space(16)
        entry: card.entry
        appId: card.window?.appId || ""
        appLibrary: card.appLibrary
    }
    Text {
        Accessible.ignored: true
        x: icon.x + icon.width + Style.space(5)
        width: Math.max(0, card.width - x - Style.space(card.minimized ? 28 : 8))
        height: card.caption
        verticalAlignment: Text.AlignVCenter
        text: card.title
        textFormat: Text.PlainText
        elide: Text.ElideRight
        maximumLineCount: 1
        color: frame.captionColor
        style: frame.captionStyle
        styleColor: "#0a1883"
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        font.bold: true
    }
    Rectangle {
        visible: card.minimized
        x: parent.width - Style.space(21)
        y: Math.round(card.caption * 0.62)
        width: Style.space(11)
        height: Style.space(3)
        color: frame.captionColor
    }
    Rectangle {
        x: card.rim
        y: card.caption
        width: Math.max(1, card.width - 2 * card.rim)
        height: card.imageHeight
        color: "#e2edfa"

        AppIcon {
            visible: !feed.hasContent
            anchors.centerIn: parent
            width: Math.min(Style.space(48), parent.width, parent.height)
            entry: card.entry
            appId: card.window?.appId || ""
            appLibrary: card.appLibrary
        }
        WindowFeed {
            id: feed
            anchors.centerIn: parent
            width: Math.min(parent.width, Math.round(height * card.aspect))
            height: parent.height
            client: card.task?.client ?? null
        }
    }
}
