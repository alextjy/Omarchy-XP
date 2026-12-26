pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import "Tokens.js" as K1

// Keep all loaded panes alive when moving between columns and tabs. The
// host keeps the active key so keyboard and drag targets can share it.
Item {
    id: strip
    property QtObject metrics: Theme
    required property var model
    property var labels: model
    property string current: model[0] ?? ""
    property string dropTarget
    property int minimumPaneWidth: metrics.space(224)
    required property Component delegate
    readonly property bool compact: count > 1 && width < minimumPaneWidth * count
    readonly property alias count: columns.count
    readonly property alias cells: panes.children
    signal picked(string key)

    function itemAt(index) { return columns.itemAt(index) }
    function keyAt(origin, x, y) {
        for (const list of [tabs, columns]) {
            for (let i = 0; i < list.count; ++i) {
                const part = list.itemAt(i)
                if (part?.visible && part.contains(part.mapFromItem(origin, x, y))) return model[i]
            }
        }
        return ""
    }

    Row {
        id: tabRow
        Accessible.role: Accessible.PageTabList
        Accessible.name: strip.Accessible.name
        visible: strip.compact
        y: 0
        height: visible ? strip.metrics.space(K1.buttonHeight) : 0
        width: parent.width
        Repeater {
            id: tabs
            model: strip.compact ? strip.model : []
            delegate: AbstractButton {
                id: tab
                required property string modelData
                required property int index
                readonly property string kind: modelData
                readonly property bool selected: strip.current === kind
                width: Math.round((index + 1) * tabRow.width / tabs.count) - Math.round(index * tabRow.width / tabs.count)
                height: tabRow.height
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.PageTab
                Accessible.selectable: true
                Accessible.selected: selected
                Accessible.onPressAction: if (visible && enabled) click()
                text: strip.labels[index] ?? kind
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                onClicked: strip.picked(kind)
                background: Rectangle {
                    color: tab.selected ? K1.active : tab.hovered ? K1.hover : "transparent"
                    border.color: tab.visualFocus ? K1.focus : "transparent"
                    Rectangle {
                        width: parent.width
                        height: tab.selected ? strip.metrics.space(K1.stripe) : 1
                        anchors.bottom: parent.bottom
                        color: tab.selected ? K1.accent : K1.warmRule
                    }
                }
                contentItem: Text {
                    Accessible.ignored: true
                    text: tab.text
                    textFormat: Text.PlainText
                    font.family: strip.metrics.font.family
                    font.pixelSize: strip.metrics.space(K1.caption)
                    font.weight: tab.selected ? Font.DemiBold : Font.Normal
                    color: tab.selected ? K1.selectedText : K1.railText
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    Tip { metrics: strip.metrics; visible: tab.hovered && parent.truncated; text: tab.text }
                }
            }
        }
    }

    Item {
        id: panes
        anchors { top: tabRow.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }
        Repeater {
            id: columns
            model: strip.model
            delegate: strip.delegate
        }
    }
}
