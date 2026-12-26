pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "../k1/qml" as Kit
import "../k1/qml/Tokens.js" as K1

Rectangle {
    id: panel
    required property var host
    required property var session
    readonly property bool opened: host.opened && host.panel === panel
    readonly property var strings: host.strings
    readonly property var items: session.items
    readonly property bool compact: paneStrip.compact
    readonly property bool narrow: width <= Style.space(490)
    readonly property bool shallow: height <= Style.space(210)
    property string current: items[0]
    readonly property string filter: search.text.trim().toLowerCase()
    readonly property bool pending: paneStrip.cells.some(child => child.item?.pending)
    readonly property bool editing: search.activeFocus || paneStrip.cells.some(child => child.item?.editing)
    Accessible.role: Accessible.Pane
    Accessible.name: heading.text
    color: K1.dialog

    function clearFilter() { search.clear() }

    function kindAt(x, y) { return paneStrip.keyAt(panel, x, y) }

    function deliver(kind, data) {
        const index = items.indexOf(kind)
        if (index < 0) return
        clearFilter()
        current = kind
        paneStrip.itemAt(index).item.receive(data)
    }

    function dropFailed() {
        if (items.includes("files")) current = "files"
        paneStrip.itemAt(items.indexOf(current)).item.message = "shelf.dropError"
    }

    Connections {
        target: panel.host
        function onTargetChanged() {
            if (panel.opened && panel.host.target && panel.compact) panel.current = panel.host.target
        }
    }

    Keys.onPressed: event => {
        if (event.matches(StandardKey.Find)) {
            search.forceActiveFocus(Qt.ShortcutFocusReason)
            search.selectAll()
            event.accepted = true
        } else if (event.key === Qt.Key_Escape && search.text) {
            clearFilter()
            event.accepted = true
        }
    }

    Item {
        id: banner
        width: parent.width
        height: Style.space(panel.shallow ? K1.navHeight : K1.row)
        readonly property int inset: Style.space(panel.narrow ? K1.tight : K1.inset)
        Image {
            id: logo
            anchors.left: parent.left
            anchors.leftMargin: banner.inset
            anchors.verticalCenter: parent.verticalCenter
            width: Style.space(20)
            height: width
            source: "art/shelf.png"
            mipmap: true
        }
        Text {
            id: heading
            Accessible.ignored: true
            anchors { left: logo.right; right: search.left; margins: Style.space(K1.gap); verticalCenter: parent.verticalCenter }
            text: panel.strings.t("shelfTab")
            textFormat: Text.PlainText
            font.family: Style.font.family
            font.pixelSize: panel.narrow ? Style.space(K1.caption) : Style.font.body
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            color: K1.railText
        }
        LunaSearchField {
            id: search
            strings: panel.strings
            anchors { right: actions.left; rightMargin: Style.space(panel.narrow ? K1.tight : K1.inset); verticalCenter: parent.verticalCenter }
            width: Math.min(Style.space(210), Math.round(panel.width * 0.34))
            height: Style.space(panel.shallow ? 28 : K1.buttonHeight)
            placeholderText: panel.strings.t("touchFind")
            Accessible.name: panel.strings.t("shelfTab") + " " + placeholderText
            font.pixelSize: Style.space(K1.caption)
            onClearRequested: clear()
            onAccepted: {
                if (!panel.filter) return
                for (let i = 0; i < paneStrip.count; ++i) {
                    const cell = paneStrip.itemAt(i)
                    if (cell.visible && cell.item?.acceptMatch()) return
                }
            }
        }
        Row {
            id: actions
            anchors { right: parent.right; rightMargin: banner.inset; verticalCenter: parent.verticalCenter }
            spacing: Style.space(panel.narrow ? K1.tight : K1.gap)
            ShelfButton {
                image: "art/settings.png"
                text: panel.strings.t("themeSettings")
                width: Style.space(28)
                height: Style.space(K1.buttonHeight)
                onClicked: {
                    panel.host.dismiss()
                    panel.host.settings()
                }
            }
            ShelfButton {
                image: "art/pin.png"
                text: panel.strings.t("shelf.keep")
                iconSize: Style.space(21)
                angle: selected ? 0 : 32
                showLabel: !panel.narrow
                height: Style.space(K1.buttonHeight)
                checkable: true
                checked: panel.host.pinned
                selected: checked
                onClicked: panel.host.pinned = checked
            }
            ShelfButton {
                text: panel.strings.t("close")
                width: Style.space(28)
                height: Style.space(K1.buttonHeight)
                glyph: "×"
                ink: K1.danger
                onClicked: panel.host.dismiss()
            }
        }
        Rectangle { width: parent.width; height: 1; anchors.bottom: parent.bottom; color: K1.warmRule }
    }
    Rectangle { width: parent.width; height: 1; anchors.top: banner.bottom; color: K1.paper }

    Kit.PaneStrip {
        id: paneStrip
        anchors {
            top: banner.bottom
            topMargin: 1
            bottom: parent.bottom
            bottomMargin: Style.space(K1.tight)
            left: parent.left
            right: parent.right
        }
        metrics: Style
        Accessible.name: panel.strings.t("shelf.items")
        model: panel.items
        labels: panel.items.map(kind => panel.strings.t("shelf." + kind))
        current: panel.current
        dropTarget: panel.host.target
        onPicked: key => panel.current = key
        delegate: Kit.PaneCell {
            id: cell
            strip: paneStrip
            readonly property string kind: modelData
            sourceComponent: kind === "notes" || kind === "tasks" ? documents : entries
            Component { id: documents; ShelfDocument { view: panel; kind: cell.kind } }
            Component { id: entries; ShelfEntries { view: panel; kind: cell.kind } }
        }
    }

    Rectangle {
        width: parent.width
        height: Style.space(2)
        anchors.bottom: parent.bottom
        color: K1.link
    }
}
