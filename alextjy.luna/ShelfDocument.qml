pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons

ShelfPane {
    id: editor
    readonly property bool tasks: kind === "tasks"
    property var documents: []
    property string fileName: ""
    property string version: ""
    property bool loading: true
    property bool dirty: false
    property bool browsing: false
    property bool confirming: false
    property string incoming: ""
    property var next: null
    pending: io.busy || dirty || !!incoming || !!next
    editing: title.activeFocus || note.activeFocus || checklist.editing || search.activeFocus
    detail: tasks && checklist.count ? "   " + I18n.formatNumber(checklist.completed) + " / " + I18n.formatNumber(checklist.count) : ""
    Component.onCompleted: run({action: "load"})

    function displayTitle() {
        const first = tasks ? checklist.first : note.text.split("\n", 1)[0]
        return title.text.trim() || Array.from(first.trim()).slice(0, 64).join("") || strings.t("shelf.untitled")
    }

    function reset(doc) {
        loading = true
        fileName = doc?.name ?? ""
        version = doc?.version ?? ""
        title.text = doc?.title ?? ""
        if (tasks) checklist.load(doc?.body ?? "")
        else {
            note.text = doc?.body ?? ""
            note.cursorPosition = 0
            paper.contentY = 0
        }
        dirty = false
        confirming = false
        browsing = false
        loading = false
    }

    function change() {
        if (loading) return
        dirty = true
        confirming = false
        autosave.restart()
    }

    function receive(text) {
        incoming = incoming ? incoming + "\n" + text : text
        advance()
    }

    // Finish the current edit before changing the file identity. A save
    // acknowledgement updates the revision, never the text under the cursor.
    function advance() {
        if (io.busy) return
        if (dirty) {
            autosave.stop()
            dirty = false
            run({action: "save", name: fileName, version, title: displayTitle(),
                body: tasks ? checklist.markdown() : note.text})
        } else if (next) {
            const action = next
            next = null
            if (action.action === "new") {
                reset(null)
                title.forceActiveFocus()
            } else run(action)
        } else if (incoming && !loading) {
            const text = incoming
            incoming = ""
            browsing = false
            if (tasks) checklist.appendText(text)
            else note.insert(note.length, (note.length && !note.text.endsWith("\n") ? "\n" : "") + text)
            change()
            advance()
        }
    }

    function afterSave(action) {
        next = action
        advance()
    }

    function browse() {
        if (browsing) {
            browsing = false
            return
        }
        afterSave({action: "load", indexOnly: true})
    }

    Timer { id: autosave; interval: 220; onTriggered: editor.advance() }
    Connections {
        target: editor.view
        function onOpenedChanged() {
            if (!editor.view.opened) {
                editor.confirming = false
                editor.advance()
            }
        }
    }
    onRetry: {
        if (dirty) advance()
        else run({action: "load", name: fileName})
    }
    onReceived: (query, reply) => {
        if (!reply) {
            if (query.action === "save") dirty = true
            if (query.action === "load") loading = false
            next = null
            return
        }
        if (query.action === "save") {
            fileName = reply.name
            version = reply.version
            if (reply.conflict) message = "shelf.conflict"
        } else if (query.indexOnly) {
            documents = reply.items
            search.clear()
            browsing = true
            search.forceActiveFocus()
        } else reset(reply.document)
        advance()
    }
    Keys.onPressed: event => {
        if (!(event.modifiers & Qt.ControlModifier)) return
        if (event.key === Qt.Key_N) afterSave({action: "new"})
        else if (event.key === Qt.Key_S) advance()
        else if (event.key === Qt.Key_F) browse()
        else return
        event.accepted = true
    }

    tools: [
        ShelfButton {
            image: "art/search.png"
            text: editor.strings.t("touchFind")
            selected: editor.browsing
            Accessible.expandable: true
            Accessible.expanded: selected
            enabled: !editor.loading
            onClicked: editor.browse()
        },
        ShelfButton {
            glyph: "+"
            text: editor.strings.t(editor.tasks ? "shelf.newList" : "shelf.newNote")
            enabled: !editor.loading
            onClicked: editor.afterSave({action: "new"})
        },
        ShelfButton {
            image: "files/art/trash-sm.png"
            text: editor.strings.t("shelf.trash")
            enabled: !!editor.fileName && !editor.io.busy && !editor.browsing && !editor.dirty
            selected: editor.confirming
            Accessible.expandable: true
            Accessible.expanded: selected
            Accessible.description: editor.fileName
            onClicked: editor.confirming = !editor.confirming
        }
    ]

    Item {
        anchors.fill: editor.area
        visible: !editor.browsing
        enabled: !editor.loading && !editor.next && (!editor.io.busy || editor.io.request?.action === "save")
        ShelfField {
            id: title
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: Style.space(6) }
            placeholderText: editor.strings.t(editor.tasks ? "shelf.listTitle" : "shelf.noteTitle")
            font.bold: true
            onTextEdited: editor.change()
            onAccepted: {
                if (editor.tasks) checklist.focusInput()
                else note.forceActiveFocus()
            }
        }
        Rectangle {
            id: confirmation
            anchors { top: title.bottom; left: parent.left; right: parent.right }
            height: visible ? Style.space(32) : Style.space(6)
            visible: editor.confirming
            Accessible.role: Accessible.Grouping
            Accessible.name: editor.strings.t("shelf.trash") + " " + editor.fileName
            color: "#fff4cf"
            Row {
                anchors.centerIn: parent
                spacing: Style.space(5)
                LunaButton {
                    text: editor.strings.t("shelf.trash")
                    width: Math.min(implicitWidth, confirmation.width * 0.61)
                    onClicked: {
                        editor.confirming = false
                        editor.run({action: "trash", name: editor.fileName, version: editor.version})
                    }
                }
                LunaButton {
                    text: editor.strings.t("cancel")
                    width: Math.min(implicitWidth, confirmation.width * 0.34)
                    onClicked: editor.confirming = false
                }
            }
        }
        ShelfTasks {
            id: checklist
            anchors { top: confirmation.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
            visible: editor.tasks
            strings: editor.strings
            onChanged: editor.change()
        }
        Flickable {
            id: paper
            anchors.fill: checklist
            visible: !editor.tasks
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.vertical: LunaScrollBar {
                id: noteBar
                Accessible.name: note.Accessible.name
            }
            TextArea.flickable: TextArea {
                id: note
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
                padding: Style.space(10)
                rightPadding: padding + (noteBar.visible ? noteBar.width : 0)
                selectByMouse: true
                font.family: Style.font.family
                font.pixelSize: Style.font.body
                color: "#192d4c"
                selectionColor: "#316ac5"
                selectedTextColor: "white"
                placeholderTextColor: "#727457"
                placeholderText: editor.strings.t("shelf.write")
                Accessible.name: placeholderText
                Accessible.role: Accessible.EditableText
                Accessible.editable: !readOnly
                Accessible.multiLine: true
                background: Rectangle {
                    color: "#fffef0"
                    Rectangle { width: parent.width; height: 1; color: "#e4dec1" }
                }
                onTextChanged: editor.change()
            }
        }
    }

    Item {
        anchors.fill: editor.area
        visible: editor.browsing
        LunaSearchField {
            id: search
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: Style.space(5) }
            strings: editor.strings
            placeholderText: editor.strings.t("touchFind")
            onClearRequested: clear()
            onAccepted: list.currentItem?.click()
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onUpPressed: list.decrementCurrentIndex()
            Keys.onEscapePressed: editor.browsing = false
        }
        ListView {
            id: list
            Accessible.role: Accessible.List
            Accessible.name: editor.strings.t("shelf." + editor.kind)
            anchors { top: search.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; margins: Style.space(4) }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: LunaScrollBar {
                id: bar
                Accessible.name: list.Accessible.name
            }
            model: editor.documents.filter(doc => doc.title.toLowerCase().includes(search.text.trim().toLowerCase()))
            delegate: LunaButton {
                required property var modelData
                width: list.width - (bar.visible ? bar.width : 0)
                height: Style.space(29)
                text: modelData.title
                primary: ListView.isCurrentItem
                Accessible.role: Accessible.ListItem
                Accessible.description: modelData.name
                Accessible.selectable: true
                Accessible.selected: primary
                Accessible.onPressAction: if (visible && enabled) click()
                enabled: !editor.io.busy
                onClicked: editor.afterSave({action: "load", name: modelData.name})
                LunaTip { text: parent.modelData.name; visible: parent.hovered }
            }
        }
    }
}
