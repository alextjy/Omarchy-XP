pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "ResourceStats.js" as Stats
import "../k1/qml/Tokens.js" as K1

Item {
    id: editor
    required property var preferences
    required property var strings
    readonly property var options: preferences.resourceOptions
    implicitHeight: Style.space(K1.buttonHeight) * 6 + 2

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
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom; right: buttons.left; rightMargin: Style.space(K1.gap) }
        border.color: K1.railBorder
        color: K1.paper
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
                height: Style.space(K1.buttonHeight)
                LunaSelection { anchors.fill: parent; selected: row.selected; hovered: hover.hovered }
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
                    x: Style.space(K1.gap)
                    width: Style.space(K1.group)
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
                    anchors { left: check.right; right: value.left; leftMargin: Style.space(K1.gap); rightMargin: Style.space(K1.gap); verticalCenter: parent.verticalCenter }
                    text: editor.strings.t("resource." + row.key)
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.family: Style.font.family
                    font.pixelSize: Style.font.body
                    color: row.selected ? K1.selectedText : K1.text
                    LunaTip { visible: hover.hovered && title.truncated; text: title.text }
                }
                Text {
                    id: value
                    anchors { right: parent.right; rightMargin: Style.space(K1.gap); verticalCenter: parent.verticalCenter }
                    textFormat: Text.PlainText
                    text: Stats.format(row.key, editor.preferences.resourceData, editor.options, I18n)
                    font.family: K1.mono
                    font.pixelSize: Style.font.caption
                    color: row.selected ? K1.selectedText : K1.muted
                }
                LunaFocus { visible: row.selected && list.activeFocus; anchors.fill: parent; ink: K1.focus }
            }
        }
    }

    Column {
        id: buttons
        anchors.right: parent.right
        width: Math.max(up.implicitWidth, down.implicitWidth, reset.implicitWidth)
        spacing: Style.space(K1.gap)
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
