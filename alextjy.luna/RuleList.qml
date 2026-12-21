pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons

Column {
    id: table
    required property RuleEditor editor
    required property int tableHeight
    required property var headings
    required property var fields
    readonly property int rowHeight: Style.space(25)
    readonly property int inset: Style.space(26)
    width: editor.width
    spacing: editor.spacing

    component Cell: Text {
        height: parent.height
        Accessible.ignored: !parent.header
        Accessible.role: Accessible.ColumnHeader
        Accessible.name: text
        color: parent.ink
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        textFormat: Text.PlainText
        rightPadding: Style.space(5)
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    component Cells: Row {
        id: cells
        required property var labels
        property bool header: false
        property color ink: "black"
        readonly property bool truncated: first.truncated || second.truncated || third.truncated
        Cell { id: first; text: cells.labels[0]; width: cells.width * (table.editor.touch ? 0.47 : 0.24) }
        Cell { id: second; text: cells.labels[1]; width: cells.width * (table.editor.touch ? 0.31 : 0.41) }
        Cell { id: third; text: cells.labels[2]; width: cells.width - first.width - second.width }
    }

    Rectangle {
        width: table.width
        height: table.tableHeight
        color: "white"
        border.color: "#7f9db9"
        Rectangle {
            id: header
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
            height: table.rowHeight
            color: "#ece9d8"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#aca899" }
            Cells {
                anchors { fill: parent; leftMargin: table.inset; rightMargin: bar.visible ? bar.width : 0 }
                labels: table.headings.map(key => table.editor.strings.t(key))
                header: true
            }
        }
        ListView {
            id: list
            readonly property RuleEditor page: table.editor
            anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; margins: 1 }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: page.rows
            currentIndex: page.selected
            activeFocusOnTab: true
            Accessible.role: Accessible.List
            Accessible.name: page.strings.t(page.touch ? "touchTab" : page.keyBinding ? "settingsKeys" : "inputRules")
            keyNavigationEnabled: false
            Connections {
                target: table.editor
                function onReveal(index) { list.positionViewAtIndex(index, ListView.Contain) }
            }
            Keys.onUpPressed: if (count) page.select(Math.max(0, page.selected - 1))
            Keys.onDownPressed: if (count) page.select(Math.min(count - 1, page.selected + 1))
            Keys.onSpacePressed: event => {
                const rule = page.rules[page.selected]
                if (!event.isAutoRepeat && rule) page.toggle(page.selected, !rule.enabled)
            }
            Keys.onPressed: event => {
                if (event.modifiers & Qt.ControlModifier && !event.matches(StandardKey.Undo)) return
                if (event.key === Qt.Key_Home && count) page.select(0)
                else if (event.key === Qt.Key_End && count) page.select(count - 1)
                else if (count && [Qt.Key_PageUp, Qt.Key_PageDown].includes(event.key)) {
                    const rows = Math.max(1, Math.floor(height / table.rowHeight))
                    const offset = event.key === Qt.Key_PageDown ? rows : -rows
                    page.select(Math.max(0, Math.min(count - 1, page.selected + offset)))
                } else if (event.key === Qt.Key_Insert && page.canAdd) page.select(-1)
                else if (event.key === Qt.Key_Delete) {
                    if (!event.isAutoRepeat) page.remove()
                } else if (event.matches(StandardKey.Undo)) page.undoRemove()
                else return
                event.accepted = true
            }
            ScrollBar.vertical: LunaScrollBar {
                id: bar
                lineHeight: table.rowHeight
                Accessible.name: list.Accessible.name
            }
            delegate: Rectangle {
                id: row
                required property int index
                required property var modelData
                readonly property bool selected: index === table.editor.selected
                readonly property bool blocked: !modelData.enabled && table.editor.blocked(modelData)
                readonly property var values: table.fields(modelData)
                Accessible.role: Accessible.ListItem
                Accessible.selectable: true
                Accessible.name: fields.labels.join(" · ")
                Accessible.selected: selected
                Accessible.description: blocked ? table.editor.strings.t(table.editor.touch ? "touchInputConflict" : "inputTouchConflict") : ""
                Accessible.onPressAction: activate()
                Accessible.onShowOnScreenAction: list.positionViewAtIndex(index, ListView.Contain)

                function activate() {
                    if (!enabled || !visible || index < 0) return
                    list.forceActiveFocus()
                    table.editor.select(index)
                }
                width: list.width - (bar.visible ? bar.width : 0)
                height: table.rowHeight
                color: selected ? "#316ac5" : hit.containsMouse ? "#e0ecfc" : "white"
                Cells {
                    id: fields
                    anchors { fill: parent; leftMargin: table.inset }
                    ink: row.selected ? "white" : row.modelData.enabled ? "black" : "#797970"
                    labels: table.editor.drafts[table.editor.keyFor(row.modelData)]
                        ? ["* " + row.values[0], row.values[1], row.values[2]] : row.values
                }
                LunaTip {
                    visible: hit.containsMouse && (row.blocked || fields.truncated)
                    text: row.blocked ? row.Accessible.description : row.Accessible.name
                }
                MouseArea {
                    id: hit
                    hoverEnabled: true
                    anchors.fill: parent
                    onClicked: row.activate()
                }
                LunaCheck {
                    x: Style.space(6)
                    width: Style.space(18)
                    anchors.verticalCenter: parent.verticalCenter
                    focusPolicy: Qt.NoFocus
                    Accessible.name: table.editor.strings.t("omarchy.enable") + " · " + row.Accessible.name
                    checked: row.modelData.enabled
                    enabled: row.index < table.editor.rules.length && !row.blocked
                    onPicked: next => table.editor.toggle(row.index, next)
                }
                LunaFocus { anchors.fill: parent; visible: row.selected && list.activeFocus; ink: "white" }
            }
        }
        Text {
            anchors.centerIn: list
            visible: !list.count
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            color: "#66665a"
            text: table.editor.strings.t(table.editor.touch ? "emptyTouch" : "inputNoRules")
        }
    }

    Flow {
        width: table.width
        spacing: Style.space(6)
        LunaButton {
            text: table.editor.strings.t("newTouch") + (table.editor.drafts.new ? " *" : "")
            enabled: table.editor.canAdd
            onClicked: table.editor.select(-1)
        }
        LunaButton {
            text: table.editor.strings.t("removeTouch")
            enabled: table.editor.canRemove
            onClicked: table.editor.remove()
        }
        LunaButton {
            visible: table.editor.canUndo
            text: table.editor.strings.t("undoRemoveTouch")
            onClicked: table.editor.undoRemove()
        }
    }
}
