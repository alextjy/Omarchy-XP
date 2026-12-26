pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import "Tokens.js" as K1

AbstractButton {
    id: entry
    property QtObject metrics: Theme
    property url artwork
    property bool selected: false
    property bool iconOnly: false
    property bool focusCue: visualFocus
    property string detail: ""
    property color detailInk: ink
    property bool emphasizeDetail: false
    property bool compact: width < metrics.space(152)
    readonly property int inset: metrics.space(compact ? K1.gap : K1.inset)
    readonly property color ink: !enabled ? K1.disabled : selected || down ? K1.activeText : K1.railText

    implicitWidth: metrics.space(K1.rail)
    implicitHeight: iconOnly ? metrics.space(K1.touch) : Math.max(metrics.space(K1.navHeight), label.implicitHeight + metrics.space(K1.gap))
    padding: 0
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.PageTab
    Accessible.name: text
    Accessible.description: detail
    Accessible.selectable: true
    Accessible.selected: selected
    Accessible.onPressAction: if (visible && enabled) click()

    Tip { metrics: entry.metrics; visible: entry.iconOnly && entry.hovered; text: entry.text }
    background: Selection {
        metrics: entry.metrics
        navigation: true
        selected: entry.selected
        pressed: entry.down
        hovered: entry.hovered
        FocusRing {
            anchors.fill: parent
            anchors.margins: 2
            visible: entry.focusCue
            ink: K1.focus
        }
    }
    contentItem: Item {
        Image {
            id: image
            x: entry.iconOnly ? Math.round((parent.width - width) / 2) : entry.inset
            width: source.toString() ? entry.metrics.space(20) : 0
            height: width
            anchors.verticalCenter: parent.verticalCenter
            source: entry.artwork
            mipmap: true
            Accessible.ignored: true
        }
        Text {
            id: label
            visible: !entry.iconOnly
            x: image.x + image.width + (image.width ? entry.metrics.space(K1.gap) : 0)
            width: Math.max(0, value.x - x - entry.metrics.space(K1.tight))
            anchors.verticalCenter: parent.verticalCenter
            text: entry.text
            textFormat: Text.PlainText
            font.family: entry.metrics.font.family
            font.pixelSize: entry.compact ? entry.metrics.space(K1.small) : entry.metrics.font.body
            font.weight: entry.selected ? Font.DemiBold : Font.Normal
            wrapMode: Text.Wrap
            color: entry.ink
            Accessible.ignored: true
        }
        Text {
            id: value
            visible: !entry.iconOnly && !!entry.detail
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.right
            anchors.rightMargin: entry.metrics.space(K1.gap)
            width: visible ? Math.min(implicitWidth, parent.width * 0.43) : 0
            color: entry.detailInk
            font.family: K1.mono
            font.pixelSize: entry.metrics.space(K1.caption)
            font.bold: entry.emphasizeDetail
            horizontalAlignment: Text.AlignRight
            textFormat: Text.PlainText
            text: entry.detail
            elide: Text.ElideRight
            Accessible.ignored: true
        }
    }
}
