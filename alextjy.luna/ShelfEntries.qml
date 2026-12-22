pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell
import Quickshell.Io
import qs.Commons
import "ResourceStats.js" as Stats
import "Artwork.js" as Artwork

ShelfPane {
    id: shelf
    readonly property bool files: kind === "files"
    property var saved: []
    property var queue: []
    property bool dragging: false
    property bool favorites: false
    readonly property var phone: files ? null : host.clipboard?.phone
    onPhonePhaseChanged: {
        if (phonePhase === "failed") message = "shelf.syncFailed"
        else if (message === "shelf.syncFailed") message = ""
    }
    readonly property string phonePhase: phone?.phase ?? "off"
    readonly property string filter: search.text.trim().toLowerCase()
    readonly property var entries: {
        if (files || favorites || !view.opened || !host.clipboard) return saved
        const history = host.clipboard.history ?? (Quickshell.clipboardText ? [{text: Quickshell.clipboardText}] : [])
        const pins = new Set()
        const origins = new Set()
        for (const item of saved) {
            if (!item.text) continue
            pins.add(item.text)
            const origin = host.clipboard.originFor(item)
            if (origin) origins.add(origin.token)
        }
        // A later copy of saved text from another app has its own source.
        return saved.concat(history.filter(item => {
            if (item.type === "image") return true
            if (item.origin) return !origins.has(item.origin.token)
            return item.text && !pins.has(item.text)
        }))
    }
    readonly property var results: filter ? entries.filter(item => label(item).toLowerCase().includes(filter)) : entries
    pending: io.busy || copying.running || copyImage.running || dragging || queue.length > 0
    editing: search.activeFocus
    Component.onCompleted: run({action: "load"})

    function label(item) {
        if (files) return item.name
        return item.type === "image" ? strings.t("shelf.image") : item.text
    }

    function activate(item) {
        if (files) {
            host.locations.open(item.path)
            if (!host.pinned) host.dismiss()
        } else if (item.type === "image") {
            if (copyImage.running) return
            host.clipboard?.reusing(item)
            copyImage.command = ["env", "omarchy-clipboard-paste-file", "--copy-only", item.mime, item.path]
            copyImage.running = true
        } else {
            host.clipboard?.reusing(item)
            Quickshell.clipboardText = item.text
            copied()
        }
    }

    function copied() {
        message = "shelf.copied"
        clearMessage.restart()
    }

    function receive(data) {
        search.clear()
        queue = queue.concat([data])
        advance()
    }

    function advance() {
        if (!queue.length || io.busy || copying.running || failed) return
        const data = queue[0]
        if (files && Array.isArray(data)) {
            copying.command = ["env", host.locations.explorer, "--desktop-action", "shelf-copy", "--", folder].concat(data)
            copying.running = true
        } else {
            if (files) run({action: "text", text: data})
            else if (data.type === "image") run({action: "pin", image: data.path})
            else run({action: "pin", text: data.text ?? data})
        }
    }

    Process {
        id: copying
        onExited: (code, status) => {
            shelf.queue = shelf.queue.slice(1)
            shelf.run({action: "load", copyError: !!status || (code !== 0 && code !== 2)})
        }
    }
    Process {
        id: copyImage
        onExited: (code, status) => {
            if (code || status) shelf.message = "shelf.dropError"
            else shelf.copied()
        }
    }
    Timer {
        id: clearMessage
        interval: 1400
        onTriggered: if (shelf.message === "shelf.copied") shelf.message = ""
    }
    onReceived: (query, reply) => {
        if (reply?.pinnedVersion) host.clipboard?.rememberPin(reply.pinnedVersion, queue[0]?.origin)
        // A history image can expire while its save is queued. A subsequent
        // retry should refresh the list instead of replaying a missing path.
        if (query.image) queue = queue.slice(1)
        if (!reply) return
        saved = reply.items
        if (query.text) queue = queue.slice(1)
        if (query.copyError) failed = true
        Qt.callLater(shelf.advance)
    }
    onRetry: run({action: "load"})
    Keys.onPressed: event => {
        if (event.key === Qt.Key_F && (event.modifiers & Qt.ControlModifier)) {
            search.forceActiveFocus()
            search.selectAll()
            event.accepted = true
        }
    }

    tools: [
        ShelfButton {
            visible: !!shelf.phone
            glyph: ["starting", "pairing"].includes(shelf.phonePhase) ? "…" : "⇄"
            text: shelf.strings.t(shelf.phone?.active ? "shelf.stopSync" : "shelf.syncPhone")
            selected: !!shelf.phone?.active
            Accessible.checkable: true
            Accessible.checked: selected
            onClicked: shelf.phone.run("syncClipboard", !selected)
        },
        ShelfButton {
            visible: !shelf.files
            image: "files/art/favorite-sm.png"
            text: shelf.strings.t("shelf.favorites")
            selected: shelf.favorites
            checkable: true
            checked: selected
            onClicked: shelf.favorites = checked
        },
        ShelfButton {
            glyph: "↻"
            text: shelf.strings.t("refresh")
            enabled: !shelf.pending
            onClicked: shelf.run({action: "load"})
        }
    ]

    Item {
        anchors.fill: shelf.area
        Text {
            id: pairing
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: Style.space(6) }
            visible: shelf.phonePhase === "pairing" || shelf.phonePhase === "connected"
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            textFormat: Text.PlainText
            color: "#12468d"
            wrapMode: Text.Wrap
            text: shelf.phone?.pairing ? shelf.strings.t("shelf.pairPhone")
                .arg(shelf.phone.pairing.address).arg(shelf.phone.pairing.code)
                : shelf.phonePhase === "connected" ? shelf.strings.t("shelf.syncConnected") : ""
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
        LunaSearchField {
            id: search
            anchors { left: parent.left; right: parent.right; top: pairing.visible ? pairing.bottom : parent.top; margins: Style.space(6) }
            strings: shelf.strings
            placeholderText: shelf.strings.t("touchFind")
            onClearRequested: clear()
            onAccepted: if (list.currentItem) shelf.activate(list.currentItem.modelData)
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onUpPressed: list.decrementCurrentIndex()
            Keys.onEscapePressed: event => {
                event.accepted = !!text
                clear()
            }
        }
        ListView {
            id: list
            Accessible.role: Accessible.List
            Accessible.name: shelf.strings.t("shelf." + shelf.kind)
            anchors { top: search.bottom; topMargin: Style.space(5); bottom: parent.bottom; left: parent.left; right: parent.right }
            model: shelf.results
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: LunaScrollBar {
                id: bar
                Accessible.name: shelf.strings.t("shelf." + shelf.kind)
            }
            delegate: Rectangle {
                id: row
                required property int index
                required property var modelData
                readonly property bool imageClip: modelData.type === "image"
                readonly property bool stored: !!modelData.version
                readonly property string label: shelf.label(modelData)
                readonly property var origin: shelf.files ? null : shelf.host.clipboard?.originFor(modelData)
                readonly property string sourceLabel: shelf.files ? "" : origin
                    ? shelf.strings.t("shelf.inferredSource").arg(origin.app)
                    : shelf.strings.t("shelf.unknownSource")
                readonly property string entryName: imageClip ? label + " " + I18n.formatNumber(index + 1) : label
                readonly property bool selected: hit.hovered || hit.visualFocus || (search.activeFocus && ListView.isCurrentItem)
                width: list.width - (bar.visible ? bar.width : 0)
                height: Math.max(Style.space(43), caption.implicitHeight + Style.space(6))
                color: selected ? "#dcecff" : index % 2 ? "#f3f7fe" : "white"
                AbstractButton {
                    id: hit
                    anchors { left: parent.left; right: action.left; top: parent.top; bottom: parent.bottom }
                    hoverEnabled: true
                    Accessible.name: row.entryName
                    Accessible.role: Accessible.ListItem
                    Accessible.description: detail.visible ? detail.text : ""
                    Accessible.selectable: true
                    Accessible.selected: activeFocus || (search.activeFocus && row.ListView.isCurrentItem)
                    Accessible.onPressAction: if (visible && enabled) click()
                    focusPolicy: Qt.StrongFocus
                    onClicked: shelf.activate(row.modelData)
                    Keys.onReturnPressed: click()
                    contentItem: Item {
                        Image {
                            id: icon
                            x: Style.space(7)
                            anchors.verticalCenter: parent.verticalCenter
                            width: Style.space(24)
                            height: width
                            asynchronous: true
                            sourceSize: Qt.size(48, 48)
                            fillMode: Image.PreserveAspectFit
                            mipmap: true
                            source: {
                                if (row.imageClip) return Util.fileUrl(row.modelData.path)
                                if (shelf.files) return Artwork.source(Artwork.fileArt(row.modelData.name,
                                    row.modelData.directory, shelf.host.locations.fileTypes))
                                return row.stored ? "files/art/favorite.png" : "art/text.png"
                            }
                        }
                        Column {
                            id: caption
                            anchors { left: icon.right; leftMargin: Style.space(7); right: parent.right; verticalCenter: parent.verticalCenter }
                            Text {
                                id: title
                                Accessible.ignored: true
                                width: parent.width
                                text: row.label.trim().replace(/\s+/g, " ")
                                textFormat: Text.PlainText
                                elide: shelf.files ? Text.ElideMiddle : Text.ElideRight
                                color: "#132f54"
                                font.family: Style.font.family
                                font.pixelSize: Style.font.body
                                wrapMode: shelf.files ? Text.NoWrap : Text.Wrap
                                maximumLineCount: shelf.files ? 1 : 2
                            }
                            Text {
                                id: detail
                                Accessible.ignored: true
                                visible: !shelf.files || !row.modelData.directory
                                width: parent.width
                                text: shelf.files ? Stats.size(row.modelData.size, I18n) : row.sourceLabel
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: "#536781"
                                font.family: Style.font.family
                                font.pixelSize: Style.font.caption
                            }
                        }
                    }
                    LunaTip {
                        visible: hit.hovered && !hit.down && (title.truncated || detail.truncated)
                        text: row.label.slice(0, 500) + (row.sourceLabel ? "\n" + row.sourceLabel : "")
                    }
                    DragHandler { id: drag; target: null; acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad }
                    Drag.active: drag.active
                    Drag.dragType: Drag.Automatic
                    Drag.supportedActions: Qt.CopyAction
                    Drag.proposedAction: Qt.CopyAction
                    Drag.mimeData: shelf.files || row.imageClip
                        ? {"text/uri-list": Util.fileUrl(row.modelData.path) + "\r\n"} : {"text/plain": row.label}
                    Drag.onDragStarted: shelf.dragging = true
                    Drag.onDragFinished: shelf.dragging = false
                }
                ShelfButton {
                    id: action
                    anchors { right: parent.right; rightMargin: Style.space(4); verticalCenter: parent.verticalCenter }
                    image: row.stored ? "files/art/trash-sm.png" : "files/art/favorite-sm.png"
                    text: shelf.strings.t(row.stored ? "shelf.trash" : "shelf.pin")
                    Accessible.name: text + " " + (row.imageClip || shelf.files ? row.entryName : title.text.slice(0, 120))
                    enabled: !shelf.pending
                    onClicked: {
                        const item = row.modelData
                        if (row.stored) shelf.run({action: "trash", name: item.name, version: item.version})
                        else shelf.receive(item)
                    }
                }
            }
            Text {
                visible: !list.count && !shelf.io.busy && !shelf.failed
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                anchors.centerIn: parent
                width: list.width * 0.8
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                color: "#526985"
                textFormat: Text.PlainText
                font.family: Style.font.family
                font.pixelSize: Style.font.body
                text: shelf.strings.t(shelf.filter ? "emptyMenu" : shelf.files ? "shelf.dropFiles" : "shelf.dropClip")
            }
        }
    }
}
