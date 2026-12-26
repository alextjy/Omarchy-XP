pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "ShelfOptions.js" as Shelf
import "../k1/qml/Tokens.js" as K1

FocusScope {
    id: checklist
    required property var strings
    required property int rowHeight
    required property int textSize
    required property color rule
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

    ShelfField {
        id: entry
        anchors { left: parent.left; right: add.left; top: parent.top; rightMargin: Style.space(K1.tight) }
        placeholderText: checklist.strings.t("shelf.addTask")
        font.pixelSize: checklist.textSize
        onTextEdited: checklist.changed()
        onAccepted: if (add.enabled) add.click()
    }
    LunaButton {
        id: add
        anchors { right: parent.right; verticalCenter: entry.verticalCenter }
        width: Style.space(K1.buttonHeight)
        height: entry.height
        text: "+"
        Accessible.name: entry.placeholderText
        enabled: !!entry.text.trim()
        onClicked: {
            checklist.appendText("")
            checklist.focusInput()
        }
        LunaTip { visible: add.hovered; text: add.Accessible.name }
    }

    ListModel { id: rows }
    ListView {
        id: list
        Accessible.role: Accessible.List
        Accessible.name: checklist.strings.t("shelf.tasks")
        anchors { top: entry.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; topMargin: Style.space(K1.gap) }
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
            height: checklist.rowHeight
            color: field.activeFocus || check.visualFocus ? K1.mark : "transparent"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: checklist.rule }
            LunaCheck {
                id: check
                anchors { left: parent.left; leftMargin: Style.space(K1.tight); verticalCenter: parent.verticalCenter }
                width: Style.space(20)
                height: parent.height
                checked: task.done
                Accessible.name: task.label.trim() || task.taskName
                onPicked: value => {
                    checklist.lines[task.line].done = value
                    rows.setProperty(task.index, "done", value)
                    checklist.changed()
                }
            }
            ShelfField {
                id: field
                anchors { left: check.right; right: remove.left; verticalCenter: parent.verticalCenter }
                text: task.label
                inlineEdit: true
                font.pixelSize: checklist.textSize
                font.strikeout: task.done
                color: task.done ? K1.muted : K1.text
                Accessible.name: task.taskName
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
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                glyph: "×"
                ink: hovered ? K1.danger : K1.muted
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
}
