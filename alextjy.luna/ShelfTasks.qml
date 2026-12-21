pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "ShelfOptions.js" as Shelf

FocusScope {
    id: checklist
    required property var strings
    signal changed()
    readonly property bool editing: activeFocus && Window.activeFocusItem instanceof TextField
    readonly property int count: rows.count + (entry.text.trim() ? 1 : 0)
    readonly property string first: rows.count ? rows.get(0).label : entry.text
    readonly property int completed: {
        let result = 0
        for (let i = 0; i < rows.count; ++i) {
            if (rows.get(i).done) ++result
        }
        return result
    }
    property var lines: []

    function load(body) {
        entry.clear()
        rows.clear()
        lines = Shelf.taskLines(body)
        for (let i = 0; i < lines.length; ++i) {
            const row = lines[i]
            if (row.prefix) rows.append({line: i, label: row.label, done: row.done})
        }
        list.positionViewAtBeginning()
    }

    function focusInput() { entry.forceActiveFocus() }

    function markdown() {
        const text = Shelf.markdown(lines.filter(line => !!line))
        const draft = entry.text.trim()
        if (!draft) return text
        return text + (text && !text.endsWith("\n") ? "\n" : "") + "- [ ] " + draft + "\n"
    }

    function appendText(text) {
        let body = markdown()
        for (const line of Shelf.taskLines(text)) {
            if (!line.label.trim()) continue
            if (body && !body.endsWith("\n")) body += "\n"
            body += (line.done ? "- [x] " : "- [ ] ") + line.label.trim() + "\n"
        }
        load(body)
        list.positionViewAtEnd()
        changed()
    }

    ListModel { id: rows }
    ListView {
        id: list
        Accessible.role: Accessible.List
        Accessible.name: checklist.strings.t("shelf.tasks")
        anchors { top: parent.top; left: parent.left; right: parent.right; bottom: entry.top; bottomMargin: Style.space(5) }
        model: rows
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: LunaScrollBar {
            id: bar
            Accessible.name: list.Accessible.name
        }
        delegate: Rectangle {
            id: task
            required property int index
            required property int line
            required property bool done
            required property string label
            readonly property string taskName: checklist.strings.t("shelf.tasks") + " " + I18n.formatNumber(index + 1)
            width: list.width - (bar.visible ? bar.width : 0)
            height: Style.space(32)
            color: index % 2 ? "#f5f8fe" : "white"
            LunaCheck {
                id: check
                anchors { left: parent.left; leftMargin: Style.space(8); verticalCenter: parent.verticalCenter }
                width: Style.space(18)
                checked: task.done
                Accessible.name: task.label.trim() || task.taskName
                onPicked: value => {
                    checklist.lines[task.line].done = value
                    rows.setProperty(task.index, "done", value)
                    checklist.changed()
                }
            }
            ShelfField {
                anchors { left: check.right; right: remove.left; verticalCenter: parent.verticalCenter }
                text: task.label
                font.strikeout: task.done
                color: task.done ? "#6b7a8c" : "#142744"
                Accessible.name: task.taskName
                background: Rectangle { color: "transparent"; border.color: parent.activeFocus ? "#6796c9" : "transparent" }
                onTextEdited: {
                    checklist.lines[task.line].label = text
                    rows.setProperty(task.index, "label", text)
                    checklist.changed()
                }
                onAccepted: checklist.focusInput()
                LunaTip { visible: parent.hovered && parent.contentWidth > parent.availableWidth; text: task.label }
            }
            ShelfButton {
                id: remove
                anchors { right: parent.right; rightMargin: Style.space(3); verticalCenter: parent.verticalCenter }
                image: "art/remove.png"
                text: checklist.strings.t("delete")
                Accessible.name: text + " " + (task.label.trim() || task.taskName)
                onClicked: {
                    checklist.lines[task.line] = null
                    rows.remove(task.index)
                    checklist.changed()
                }
            }
        }
    }
    ShelfField {
        id: entry
        anchors { left: parent.left; right: add.left; bottom: parent.bottom; margins: Style.space(6) }
        placeholderText: checklist.strings.t("shelf.addTask")
        onTextEdited: checklist.changed()
        onAccepted: if (add.enabled) add.click()
    }
    ShelfButton {
        id: add
        anchors { right: parent.right; rightMargin: Style.space(4); verticalCenter: entry.verticalCenter }
        glyph: "+"
        text: entry.placeholderText
        enabled: !!entry.text.trim()
        onClicked: {
            checklist.appendText("")
            checklist.focusInput()
        }
    }
}
