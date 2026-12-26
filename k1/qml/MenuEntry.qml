import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Tokens.js" as K1

AbstractButton {
    id: entry
    property QtObject metrics: Theme
    property bool selected: visualFocus || down
    property bool hot: selected || hovered
    property bool primary: false
    property bool accented: false
    property bool footer: false
    property bool compact: false
    property bool iconOnly: false
    property bool wrapLabel: false
    property bool branch: false
    property bool rightToLeft: mirrored
    property string detail
    property string hint: detail || text
    property bool hintsEnabled: true
    property int labelSize: compact ? metrics.space(K1.caption) : metrics.font.body
    property int iconWidth: metrics.space(footer ? 22 : compact ? 20 : 28)
    property url artwork
    property alias customIcon: iconSlot.data
    readonly property alias origin: iconSlot

    implicitHeight: metrics.space(footer ? K1.buttonHeight : K1.menuRow)
    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    horizontalPadding: metrics.space(compact ? K1.tight : K1.gap)
    verticalPadding: 0
    Accessible.role: footer ? Accessible.Button : Accessible.MenuItem
    Accessible.name: text
    Accessible.description: hint !== text ? hint : ""
    Accessible.expandable: branch
    Accessible.onPressAction: if (visible && enabled) click()
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        color: !entry.hot ? "transparent" : entry.footer ? Qt.alpha(K1.paper, 0.26)
            : entry.selected ? K1.mark : K1.hover
        Rectangle {
            visible: entry.selected && !entry.footer
            width: entry.metrics.space(K1.stripe)
            height: parent.height
            color: K1.accent
        }
    }

    contentItem: RowLayout {
        spacing: entry.metrics.space(entry.compact || entry.footer ? K1.tight : K1.gap)
        Item {
            Layout.preferredWidth: entry.iconWidth
            Layout.preferredHeight: Layout.preferredWidth
            Image {
                anchors.fill: parent
                source: entry.artwork
                fillMode: Image.PreserveAspectFit
                mipmap: true
            }
            Item { id: iconSlot; anchors.fill: parent }
        }
        Column {
            visible: !entry.iconOnly
            Layout.fillWidth: !entry.footer
            Layout.minimumWidth: 0
            Layout.preferredWidth: label.implicitWidth
            spacing: entry.metrics.space(K1.tight)
            Text {
                id: label
                Accessible.ignored: true
                width: parent.width
                text: entry.text
                textFormat: Text.PlainText
                color: entry.footer ? K1.paper : entry.hot ? K1.selectedText : entry.accented ? K1.railText : K1.text
                font.family: entry.metrics.font.family
                font.pixelSize: entry.footer ? entry.metrics.space(K1.caption) : entry.labelSize
                font.weight: entry.primary ? Font.DemiBold : Font.Normal
                maximumLineCount: entry.wrapLabel && !entry.detail ? 2 : 1
                wrapMode: maximumLineCount > 1 ? Text.Wrap : Text.NoWrap
                elide: Text.ElideRight
            }
            Text {
                Accessible.ignored: true
                visible: !!entry.detail
                width: parent.width
                text: entry.detail
                textFormat: Text.PlainText
                color: K1.muted
                font.family: K1.mono
                font.pixelSize: entry.metrics.space(K1.caption)
                elide: Text.ElideMiddle
            }
        }
        Image {
            visible: entry.branch && !entry.footer
            Layout.preferredWidth: entry.metrics.space(6)
            Layout.preferredHeight: entry.metrics.space(9)
            source: "../controls/more.png"
            mipmap: true
            mirror: entry.rightToLeft
        }
    }
    Tip {
        metrics: entry.metrics
        visible: entry.enabled && entry.hintsEnabled && entry.hovered
            && (!label.visible || label.truncated || entry.hint !== entry.text)
        text: entry.hint
    }
}
