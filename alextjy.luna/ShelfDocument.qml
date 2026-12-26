pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import "../k1/qml" as Kit
import qs.Commons
import "../k1/qml/Tokens.js" as K1

ShelfPane {
    id: editor
    readonly property bool tasks: kind === "tasks"
    property var documents: []
    property string fileName: ""
    property string version: ""
    property bool loading: true
    property bool dirty: false
    property bool browsing: false
    readonly property bool filtering: !!view.filter
    property bool indexPending: false
    readonly property bool listing: browsing || filtering
    property bool confirming: false
    property string incoming: ""
    property var next: null
    pending: io.busy || dirty || !!incoming || !!next
    editing: title.activeFocus || note.activeFocus || checklist.editing || search.activeFocus
    detail: tasks && checklist.count ? I18n.formatNumber(checklist.completed) + "/" + I18n.formatNumber(checklist.count) : ""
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
                view.clearFilter()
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
        } else if (indexPending) {
            indexPending = false
            run({action: "load", indexOnly: true, filterIndex: true})
        }
    }

    // One index request per search session, serialized behind any pending
    // save. Further keystrokes only filter the results already in memory.
    onFilteringChanged: {
        indexPending = filtering && !browsing
        if (indexPending && !failed) advance()
    }

    function acceptMatch() {
        if (!list.currentItem?.enabled) return false
        list.currentItem.click()
        return true
    }

    function afterSave(action) {
        next = action
        advance()
    }

    function browse() {
        view.clearFilter()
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
            if (!query.filterIndex) {
                search.clear()
                browsing = true
                if (!filtering && view.opened) search.forceActiveFocus()
            }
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
            selected: editor.listing
            Accessible.expandable: true
            Accessible.expanded: selected
            enabled: !editor.loading
            onClicked: editor.browse()
        },
        ShelfButton {
            image: "files/art/add.png"
            text: editor.strings.t(editor.tasks ? "shelf.newList" : "shelf.newNote")
            enabled: !editor.loading
            onClicked: editor.afterSave({action: "new"})
        },
        ShelfButton {
            image: "files/art/trash-sm.png"
            text: editor.strings.t("shelf.trash")
            enabled: !!editor.fileName && !editor.io.busy && !editor.listing && !editor.dirty
            selected: editor.confirming
            Accessible.expandable: true
            Accessible.expanded: selected
            Accessible.description: editor.fileName
            onClicked: editor.confirming = !editor.confirming
        }
    ]

    Item {
        anchors.fill: editor.area
        visible: !editor.listing
        clip: true
        enabled: !editor.loading && !editor.next && (!editor.io.busy || editor.io.request?.action === "save")
        ShelfField {
            id: title
            anchors { left: parent.left; right: parent.right; top: parent.top }
            placeholderText: editor.strings.t(editor.tasks ? "shelf.listTitle" : "shelf.noteTitle")
            inlineEdit: true
            leftPadding: Style.space(K1.tight)
            font.family: editor.tasks ? Style.font.family : K1.serif
            font.pixelSize: editor.textSize
            font.weight: Font.DemiBold
            LunaTip { visible: title.hovered && title.contentWidth > title.availableWidth; text: title.text }
            onTextEdited: editor.change()
            onAccepted: {
                if (editor.tasks) checklist.focusInput()
                else note.forceActiveFocus()
            }
        }
        Rectangle {
            id: confirmation
            anchors { top: title.bottom; left: parent.left; right: parent.right }
            height: visible ? Style.space(K1.buttonHeight + 4) : Style.space(3)
            visible: editor.confirming
            Accessible.role: Accessible.Grouping
            Accessible.name: editor.strings.t("shelf.trash") + " " + editor.fileName
            color: K1.warmSelect
            Row {
                anchors.centerIn: parent
                spacing: Style.space(K1.tight)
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
            rowHeight: editor.rowHeight
            textSize: editor.textSize
            rule: editor.rule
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
            TextArea.flickable: Kit.Editor {
                metrics: Style
                id: note
                rightPadding: padding + (noteBar.visible ? noteBar.width : 0)
                font.family: K1.serif
                font.pixelSize: editor.textSize
                placeholderText: editor.strings.t("shelf.write")
                Accessible.name: placeholderText
                Accessible.role: Accessible.EditableText
                Accessible.editable: !readOnly
                Accessible.multiLine: true
                background: Rectangle {
                    color: "transparent"
                    border.color: note.activeFocus ? K1.railBorder : "transparent"
                }
                onTextChanged: editor.change()
            }
        }
    }

    Item {
        anchors.fill: editor.area
        visible: editor.listing
        LunaSearchField {
            id: search
            visible: !editor.filtering
            anchors { left: parent.left; right: parent.right; top: parent.top }
            font.pixelSize: Style.space(K1.caption)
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
            anchors {
                top: search.visible ? search.bottom : parent.top
                topMargin: search.visible ? Style.space(K1.tight) : 0
                left: parent.left; right: parent.right; bottom: parent.bottom
            }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: LunaScrollBar {
                id: bar
                Accessible.name: list.Accessible.name
            }
            readonly property string query: editor.view.filter || search.text.trim().toLowerCase()
            model: editor.listing && !editor.indexPending && !editor.io.busy
                ? editor.documents.filter(doc => doc.title.toLowerCase().includes(query)) : []
            delegate: AbstractButton {
                id: result
                required property var modelData
                width: list.width - (bar.visible ? bar.width : 0)
                height: editor.rowHeight
                text: modelData.title
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.ListItem
                Accessible.description: modelData.name
                Accessible.selectable: true
                Accessible.selected: ListView.isCurrentItem
                Accessible.onPressAction: if (visible && enabled) click()
                enabled: !editor.io.busy
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                onClicked: {
                    const name = modelData.name
                    editor.view.clearFilter()
                    editor.afterSave({action: "load", name})
                }
                background: Rectangle {
                    color: result.visualFocus || result.ListView.isCurrentItem ? K1.mark : result.hovered ? K1.hover : "transparent"
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: editor.rule }
                    Rectangle {
                        visible: result.visualFocus || result.ListView.isCurrentItem
                        width: Style.space(K1.stripe)
                        height: parent.height
                        color: K1.accent
                    }
                }
                contentItem: Text {
                    Accessible.ignored: true
                    leftPadding: Style.space(K1.gap)
                    text: result.text
                    textFormat: Text.PlainText
                    verticalAlignment: Text.AlignVCenter
                    color: K1.text
                    font.family: editor.tasks ? Style.font.family : K1.serif
                    font.pixelSize: editor.textSize
                    elide: Text.ElideRight
                }
                LunaTip { text: result.modelData.name; visible: result.hovered }
            }
            Text {
                visible: !list.count && !editor.io.busy && !editor.failed
                anchors.centerIn: parent
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: K1.muted
                text: editor.strings.t("emptyMenu")
                font.family: Style.font.family
                font.pixelSize: editor.textSize
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
        }
    }
}
