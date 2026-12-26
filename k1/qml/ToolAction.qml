import QtQuick
import QtQuick.Controls
import "Tokens.js" as K1

AbstractButton {
    id: tool
    property QtObject metrics: Theme
    property url artwork
    property string glyph: ""
    property color ink: K1.railText
    property bool selected: false
    property int iconSize: tool.metrics.space(18)
    property real angle: 0
    property bool showLabel: false
    implicitWidth: showLabel ? contentItem.implicitWidth + tool.metrics.space(K1.group) : tool.metrics.space(28)
    implicitHeight: tool.metrics.space(28)
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    Accessible.name: text
    Accessible.onPressAction: if (visible && enabled) click()
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()
    opacity: enabled ? 1 : 0.45
    background: Rectangle {
        radius: tool.metrics.space(3)
        border.color: tool.visualFocus ? K1.focus : tool.down || tool.selected ? K1.field
            : tool.hovered ? K1.warmFocus : "transparent"
        color: tool.down || tool.selected ? K1.active : tool.hovered || tool.visualFocus ? K1.warmHover : "transparent"
    }
    contentItem: Item {
        implicitWidth: tool.iconSize + (label.visible ? label.implicitWidth + tool.metrics.space(K1.gap) : 0)
        implicitHeight: tool.iconSize
        Image {
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: tool.down ? 1 : 0
            x: Math.round((parent.width - parent.implicitWidth) / 2)
            width: tool.iconSize
            height: width
            source: tool.artwork
            rotation: tool.angle
            mipmap: true
            fillMode: Image.PreserveAspectFit
        }
        Text {
            id: label
            Accessible.ignored: true
            visible: tool.showLabel
            anchors.verticalCenter: parent.verticalCenter
            x: Math.round((parent.width - parent.implicitWidth) / 2) + tool.iconSize + tool.metrics.space(K1.gap)
            text: tool.text
            textFormat: Text.PlainText
            font.family: tool.metrics.font.family
            font.pixelSize: tool.metrics.space(K1.caption)
            color: tool.ink
        }
        Text {
            Accessible.ignored: true
            anchors.centerIn: parent
            anchors.verticalCenterOffset: tool.down ? 1 : 0
            text: tool.glyph
            textFormat: Text.PlainText
            font.family: tool.metrics.font.family
            font.pixelSize: tool.metrics.space(K1.glyphSize)
            font.weight: Font.DemiBold
            color: tool.ink
        }
    }
    Tip { metrics: tool.metrics; visible: tool.hovered && !tool.down; text: tool.text }
}
