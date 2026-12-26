import QtQuick
import QtQuick.Effects
import "Tokens.js" as K1

// The host owns selection, arrangement, thumbnails and drag gestures. Both
// pointer hit testing and the window transition use the actual painted items.
Item {
    id: tile
    property QtObject metrics: Theme
    required property string text
    property url artwork
    property url thumbnail
    property url badge
    property bool cut: false
    property bool highlighted: false
    property bool active: false
    property bool focused: false
    property bool expanded: false
    property var expansion: null
    property int iconSize: metrics.space(K1.section)
    property alias customIcon: custom.data
    readonly property alias origin: image
    readonly property alias caption: label
    readonly property alias truncated: name.truncated
    readonly property int textPadding: metrics.space(K1.gap)
    readonly property bool needsExpansion: expanded && line.advanceWidth(text) > 2 * (width - textPadding)

    implicitWidth: iconSize + metrics.space(K1.item)
    implicitHeight: iconSize + Math.ceil(2 * line.height / metrics.space(K1.tight)) * metrics.space(K1.tight) + metrics.space(K1.group)
    Accessible.role: Accessible.ListItem
    Accessible.name: text

    FontMetrics {
        id: line
        font.family: tile.metrics.font.family
        font.pixelSize: tile.metrics.font.body
        font.hintingPreference: Font.PreferVerticalHinting
    }

    Item {
        id: image
        x: Math.round((parent.width - width) / 2)
        y: tile.metrics.space(K1.tight)
        width: tile.iconSize
        height: width
        opacity: tile.cut ? 0.5 : 1
        layer.enabled: tile.highlighted && tile.active && GraphicsInfo.api !== GraphicsInfo.Software
        layer.effect: MultiEffect {
            colorization: 0.26
            colorizationColor: K1.accent
        }
        Item { id: custom; anchors.fill: parent }
        Image {
            anchors.fill: parent
            visible: preview.status !== Image.Ready
            source: tile.artwork
            fillMode: Image.PreserveAspectFit
            mipmap: true
        }
        Rectangle {
            anchors.centerIn: parent
            visible: preview.status === Image.Ready
            width: preview.paintedWidth + 4
            height: preview.paintedHeight + 4
            color: K1.paper
            border.color: K1.disabled
        }
        Image {
            id: preview
            anchors.fill: parent
            anchors.margins: 2
            source: tile.thumbnail
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            mipmap: true
        }
        Image {
            anchors.bottom: parent.bottom
            width: tile.metrics.space(K1.inset)
            height: width
            mipmap: true
            source: tile.badge
        }
    }

    Rectangle {
        id: label
        readonly property int availableWidth: tile.expansion?.width ?? tile.width
        readonly property int availableHeight: (tile.expansion?.height ?? tile.height) - y - 2
        y: image.y + image.height + tile.metrics.space(K1.tight)
        x: (tile.expansion?.x ?? 0) + Math.round((availableWidth - width) / 2)
        width: Math.min(name.width, Math.ceil(name.paintedWidth)) + 4
        height: name.height + 2
        color: !tile.highlighted ? "transparent" : tile.active ? K1.mark : K1.dialog

        Text {
            id: name
            Accessible.ignored: true
            y: 1
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.max(1, label.availableWidth - tile.textPadding)
            text: tile.text
            textFormat: Text.PlainText
            color: tile.highlighted ? K1.selectedText : K1.paper
            font: line.font
            renderType: Text.NativeRendering
            style: tile.highlighted ? Text.Normal : Text.Outline
            styleColor: Qt.alpha(K1.text, 0.8)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: Math.max(1, Math.min(Math.floor(label.availableHeight / line.height), tile.expanded ? 4 : 2))
            elide: Text.ElideRight
        }
        FocusRing {
            anchors.fill: parent
            visible: tile.focused
            ink: tile.highlighted ? K1.focus : K1.paper
        }
    }
}
