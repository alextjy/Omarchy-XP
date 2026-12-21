pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "ResourceStats.js" as Stats

Item {
    id: editor
    required property var preferences
    required property var strings
    readonly property var options: preferences.resourceOptions
    implicitHeight: Style.space(24) * 6 + 2

    function reveal(metric) {
        const index = options.order.indexOf(metric)
        if (index < 0) return false
        list.currentIndex = index
        list.positionViewAtIndex(index, ListView.Contain)
        if (enabled) list.forceActiveFocus(Qt.TabFocusReason)
        return true
    }

    function move(step) {
        const next = options.order.slice()
        const from = list.currentIndex
        const to = from + step
        if (from < 0 || to < 0 || to >= next.length) return
        next.splice(to, 0, next.splice(from, 1)[0])
        if (preferences.setResourceOptions({order: next})) list.currentIndex = to
    }

    Rectangle {
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom; right: buttons.left; rightMargin: Style.space(9) }
        border.color: "#7f9db9"
        color: "white"
        ListView {
            id: list
            anchors.fill: parent
            anchors.margins: 1
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            activeFocusOnTab: true
            Accessible.role: Accessible.List
            Accessible.name: editor.strings.t("resource.items")
            Accessible.onScrollUpAction: if (visible && enabled) bar.decrease()
            Accessible.onScrollDownAction: if (visible && enabled) bar.increase()
            model: editor.options.order.length
            Keys.onSpacePressed: if (currentItem) editor.preferences.toggleResource(currentItem.key)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Home) currentIndex = 0
                else if (event.key === Qt.Key_End) currentIndex = count - 1
                else return
                event.accepted = true
            }
            ScrollBar.vertical: LunaScrollBar {
                id: bar
                Accessible.name: list.Accessible.name
            }
            delegate: Rectangle {
                id: row
                required property int index
                readonly property string key: editor.options.order[index]
                readonly property bool selected: ListView.isCurrentItem
                Accessible.role: Accessible.ListItem
                Accessible.id: "resource.item." + key
                Accessible.name: title.text
                Accessible.description: value.text
                Accessible.selectable: true
                Accessible.selected: selected
                Accessible.focused: selected && list.activeFocus
                Accessible.checkable: check.enabled
                Accessible.checked: check.checked
                Accessible.onPressAction: if (visible && enabled) select()
                Accessible.onToggleAction: if (visible && check.enabled) check.click()
                Accessible.onShowOnScreenAction: if (visible && index >= 0) list.positionViewAtIndex(index, ListView.Contain)
                width: list.width - (bar.visible ? bar.width : 0)
                height: Style.space(24)
                color: selected ? "#316ac5" : hover.hovered ? "#e0edff" : "white"
                function select() {
                    list.currentIndex = index
                    list.forceActiveFocus(Qt.MouseFocusReason)
                }
                HoverHandler { id: hover }
                MouseArea {
                    anchors.fill: parent
                    onClicked: row.select()
                    onDoubleClicked: editor.preferences.toggleResource(row.key)
                }
                LunaCheck {
                    id: check
                    x: Style.space(5)
                    width: Style.space(17)
                    focusPolicy: Qt.NoFocus
                    Accessible.ignored: true
                    checked: editor.options.items.includes(row.key)
                    enabled: !checked || editor.options.items.length > 1
                    onPicked: {
                        row.select()
                        editor.preferences.toggleResource(row.key)
                    }
                }
                Text {
                    id: title
                    anchors { left: parent.left; right: value.left; leftMargin: Style.space(25); verticalCenter: parent.verticalCenter }
                    text: editor.strings.t("resource." + row.key)
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.family: Style.font.family
                    font.pixelSize: Style.font.body
                    color: row.selected ? "white" : "black"
                    LunaTip { visible: hover.hovered && title.truncated; text: title.text }
                }
                Text {
                    id: value
                    anchors { right: parent.right; rightMargin: Style.space(7); verticalCenter: parent.verticalCenter }
                    textFormat: Text.PlainText
                    text: Stats.format(row.key, editor.preferences.resourceData, editor.options, I18n)
                    font: title.font
                    color: row.selected ? "white" : "#464638"
                }
                LunaFocus { visible: row.selected && list.activeFocus; anchors.fill: parent; ink: "white" }
            }
        }
    }

    Column {
        id: buttons
        anchors.right: parent.right
        width: Math.max(up.implicitWidth, down.implicitWidth, reset.implicitWidth)
        spacing: Style.space(6)
        LunaButton {
            id: up
            width: buttons.width
            enabled: list.currentIndex > 0
            text: editor.strings.t("resource.moveUp")
            onClicked: editor.move(-1)
        }
        LunaButton {
            id: down
            width: buttons.width
            enabled: list.currentIndex < list.count - 1
            text: editor.strings.t("resource.moveDown")
            onClicked: editor.move(1)
        }
        LunaButton {
            id: reset
            width: buttons.width
            text: editor.strings.t("resource.reset")
            onClicked: {
                editor.preferences.setResourceOptions({order: Stats.metrics, items: Stats.metrics.slice(0, 4)})
                list.currentIndex = 0
            }
        }
    }
}
