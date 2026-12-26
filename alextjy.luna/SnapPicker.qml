pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Rectangle {
    id: picker
    required property var rows
    required property string caption
    required property bool showShortcuts
    property int current: -1
    readonly property bool hovered: hover.hovered
    signal picked(string action)

    color: K1.paper
    border.color: K1.railBorder
    Accessible.role: Accessible.PopupMenu
    Accessible.name: caption

    function choose(index) {
        const row = rows[index]
        if (row && !row.disabled) picked(row.id)
    }

    function handleKey(event) {
        const key = event.key
        const digit = rows.findIndex(row => row.accelerator === event.text)
        if (digit >= 0) choose(digit)
        else if ([Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space].includes(key)) choose(current)
        else if (key === Qt.Key_Home) current = 0
        else if (key === Qt.Key_End) current = rows.length - 1
        else {
            const step = ({
                [Qt.Key_Left]: -1, [Qt.Key_Right]: 1, [Qt.Key_Up]: -3, [Qt.Key_Down]: 3,
                [Qt.Key_Tab]: 1, [Qt.Key_Backtab]: -1
            })[key]
            if (!step) return false
            current = current < 0 ? (step > 0 ? 0 : rows.length - 1) : (current + step + rows.length) % rows.length
        }
        return true
    }

    HoverHandler { id: hover; blocking: false }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }
    Grid {
        id: cells
        x: Style.space(4)
        y: x
        columns: 3
        Repeater {
            model: picker.rows
            delegate: Rectangle {
                id: cell
                required property int index
                required property var modelData
                readonly property bool active: picker.current === index
                width: Math.floor((picker.width - 2 * cells.x) / 3)
                height: Math.floor((picker.height - 2 * cells.y - label.height) / 3)
                color: button.pressed ? K1.active : active ? K1.mark : K1.paper
                enabled: !modelData.disabled
                Accessible.role: Accessible.MenuItem
                Accessible.id: "snap." + modelData.id
                Accessible.name: modelData.label
                Accessible.description: hint.text
                Accessible.selectable: true
                Accessible.selected: active
                Accessible.focused: picker.showShortcuts && active
                Accessible.onPressAction: picker.choose(index)
                Row {
                    anchors.centerIn: parent
                    spacing: Style.space(K1.tight)
                    Image {
                        source: "../k1/controls/gesture-buttons.png"
                        sourceClipRect: Qt.rect(cell.modelData.snapIcon * 21, 0, 21, 21)
                        width: Math.max(1, Math.min(Style.space(21), cell.height - 2, cell.width - hint.width - parent.spacing))
                        height: width
                    }
                    Text {
                        id: hint
                        Accessible.ignored: true
                        anchors.verticalCenter: parent.verticalCenter
                        color: cell.active ? K1.selectedText : K1.muted
                        text: picker.showShortcuts ? cell.modelData.hint : ""
                        font.family: Style.font.family
                        font.pixelSize: Style.font.body
                    }
                }
                MouseArea {
                    id: button
                    anchors.fill: parent
                    hoverEnabled: true
                    onEntered: picker.current = cell.index
                    onPositionChanged: if (containsMouse) picker.current = cell.index
                    onExited: if (cell.active) picker.current = -1
                    onClicked: picker.choose(cell.index)
                }
            }
        }
    }
    Text {
        id: label
        Accessible.ignored: true
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: cells.x }
        height: Style.space(23)
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: picker.rows[picker.current]?.label ?? picker.caption
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        elide: Text.ElideRight
        color: K1.text
    }
}
