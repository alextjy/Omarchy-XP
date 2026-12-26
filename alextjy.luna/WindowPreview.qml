pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "../k1/qml/Tokens.js" as K1

// Both the taskbar and the overview show the original client inside a Luna frame.
Item {
    id: card
    required property var task
    readonly property var window: task?.window
    required property var entry
    required property string iconId
    required property var appLibrary
    required property int limitWidth
    required property int limitHeight
    property bool selected: false
    property bool hot: false
    property bool minimized: !!task?.minimized
    property bool captionActive: !minimized && !!window?.activated
    readonly property string title: window?.title || entry?.name || window?.appId || ""
    readonly property int rim: Style.space(K1.frameEdge)
    readonly property int caption: Math.max(K1.frameHeight, Style.font.body + Style.space(10))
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
        color: Qt.alpha(K1.deepBlue, 0.35)
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: -Style.space(K1.tight)
        radius: Style.space(9)
        visible: card.selected || card.hot
        color: card.selected ? K1.hot : K1.railBorder
        border.width: Style.space(2)
        border.color: card.selected ? K1.bright : K1.mist
    }
    LunaFrame {
        id: frame
        anchors.fill: parent
        captionActive: card.captionActive
    }
    AppIcon {
        id: icon
        x: Style.space(K1.gap)
        y: Math.round((card.caption - height) / 2)
        width: Style.space(16)
        entry: card.entry
        appId: card.iconId
        appLibrary: card.appLibrary
    }
    Text {
        Accessible.ignored: true
        x: icon.x + icon.width + Style.space(K1.tight)
        width: Math.max(0, card.width - x - Style.space(card.minimized ? 28 : 8))
        height: card.caption
        verticalAlignment: Text.AlignVCenter
        text: card.title
        textFormat: Text.PlainText
        elide: Text.ElideRight
        maximumLineCount: 1
        color: frame.captionColor
        style: frame.captionStyle
        styleColor: K1.shadow
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        font.bold: true
    }
    Rectangle {
        visible: card.minimized
        x: parent.width - width - Style.space(K1.gap)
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
        color: K1.mist

        AppIcon {
            visible: !feed.hasContent
            anchors.centerIn: parent
            width: Math.min(Style.space(48), parent.width, parent.height)
            entry: card.entry
            appId: card.iconId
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
