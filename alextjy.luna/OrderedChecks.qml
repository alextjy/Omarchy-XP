pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Column {
    id: panel
    required property var strings
    required property var kinds
    required property var items
    required property var label
    required property var save
    readonly property var order: items.concat(kinds.filter(key => !items.includes(key)))
    Repeater {
        id: orderRows
        model: panel.order.length
        delegate: Item {
            id: row
            required property int index
            readonly property string key: panel.order[index] ?? ""
            width: parent.width
            height: Math.max(Style.space(K1.row), check.implicitHeight + 2 * Style.space(K1.tight))
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.rule }
            function move(offset) {
                const next = panel.items.slice()
                const [moving] = next.splice(index, 1)
                next.splice(index + offset, 0, moving)
                if (panel.save(next))
                    orderRows.itemAt(index + offset).focusCheck()
            }
            function focusCheck() { check.forceActiveFocus(Qt.TabFocusReason) }
            LunaCheck {
                id: check
                x: Style.space(K1.tight)
                anchors.verticalCenter: parent.verticalCenter
                width: (controls.visible ? controls.x - Style.space(K1.gap) : parent.width) - x
                wrapLabel: true
                text: row.key ? panel.label(row.key) : ""
                checked: panel.items.includes(row.key)
                enabled: !checked || panel.items.length > 1
                onPicked: next => panel.save(next ? panel.items.concat(row.key)
                    : panel.items.filter(key => key !== row.key))
            }
            Row {
                id: controls
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                visible: check.checked
                spacing: Style.space(K1.gap)
                LunaButton {
                    width: Math.min(implicitWidth, row.width * 0.24)
                    enabled: row.index > 0
                    text: panel.strings.t("resource.moveUp")
                    Accessible.name: text + " " + check.text
                    onClicked: row.move(-1)
                }
                LunaButton {
                    width: Math.min(implicitWidth, row.width * 0.24)
                    enabled: row.index < panel.items.length - 1
                    text: panel.strings.t("resource.moveDown")
                    Accessible.name: text + " " + check.text
                    onClicked: row.move(1)
                }
            }
        }
    }
}
