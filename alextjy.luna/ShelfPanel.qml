pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons

Item {
    id: panel
    required property var host
    required property var session
    readonly property bool opened: host.opened && host.panel === panel
    readonly property var strings: host.strings
    readonly property var items: session.items
    readonly property bool compact: items.length > 1 && width < Style.space(280) * items.length
    property string current: items[0]
    readonly property int gap: Style.space(7)
    readonly property bool pending: panes.children.some(child => child.item?.pending)
    readonly property bool editing: panes.children.some(child => child.item?.editing)
    readonly property int headerHeight: Math.max(30, Style.space(32))
    Accessible.role: Accessible.Pane
    Accessible.name: heading.text

    function kindAt(x, y) {
        if (compact) {
            for (let i = 0; i < tabs.count; ++i) {
                const tab = tabs.itemAt(i)
                const point = tab.mapFromItem(panel, x, y)
                if (tab.contains(point)) return tab.kind
            }
        }
        for (let i = 0; i < columns.count; ++i) {
            const pane = columns.itemAt(i)
            if (pane.visible && pane.contains(pane.mapFromItem(panel, x, y))) return pane.kind
        }
        return ""
    }

    function deliver(kind, data) {
        const index = items.indexOf(kind)
        if (index < 0) return
        current = kind
        columns.itemAt(index).item.receive(data)
    }

    function dropFailed() {
        if (items.includes("files")) current = "files"
        columns.itemAt(items.indexOf(current)).item.message = "shelf.dropError"
    }

    Connections {
        target: panel.host
        function onTargetChanged() {
            if (panel.opened && panel.host.target && panel.compact) panel.current = panel.host.target
        }
    }

    // Keep the input region fixed while the sheet and its shadow travel together.
    Repeater {
        model: 5
        Rectangle {
            required property int index
            anchors.fill: frame
            anchors.margins: -index - 1
            color: "#10092354"
            radius: Style.space(7) + index
        }
    }
    Rectangle {
        id: frame
        anchors.fill: parent
        anchors.margins: panel.gap
        radius: Style.space(7)
        color: "#0456dd"
        border.color: "#073fa7"
        Rectangle {
            id: banner
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
            height: panel.headerHeight + panel.gap
            radius: frame.radius
            gradient: Gradient {
                GradientStop { position: 0; color: "#7dbaff" }
                GradientStop { position: 0.08; color: "#3183f0" }
                GradientStop { position: 0.42; color: "#0961e7" }
                GradientStop { position: 1; color: "#0649c3" }
            }
            Image {
                id: logo
                anchors.left: parent.left
                anchors.leftMargin: Style.space(9)
                y: Math.round((panel.headerHeight - height) / 2)
                width: Style.space(20)
                height: width
                source: "art/omarchy.png"
                mipmap: true
            }
            Text {
                id: heading
                Accessible.ignored: true
                anchors { left: logo.right; leftMargin: panel.gap; right: actions.left; rightMargin: panel.gap }
                height: panel.headerHeight
                text: panel.strings.t("shelfTab")
                textFormat: Text.PlainText
                font.family: Style.font.family
                font.pixelSize: Style.font.title
                font.bold: true
                verticalAlignment: Text.AlignVCenter
                style: Text.Raised
                styleColor: "#06328a"
                elide: Text.ElideRight
                color: "white"
            }
            Row {
                id: actions
                anchors.right: parent.right
                anchors.rightMargin: Style.space(5)
                y: Math.round((panel.headerHeight - height) / 2)
                spacing: Style.space(4)
                AbstractButton {
                    id: stay
                    height: Style.space(24)
                    width: Math.min(label.implicitWidth + Style.space(16), panel.width * 0.35)
                    text: panel.strings.t("shelf.keep")
                    hoverEnabled: true
                    Accessible.name: text
                    checkable: true
                    checked: panel.host.pinned
                    Keys.onReturnPressed: click()
                    onClicked: panel.host.pinned = checked
                    background: Rectangle {
                        radius: 3
                        border.color: stay.visualFocus || stay.hovered ? "#ffffff" : "#85baff"
                        color: panel.host.pinned || stay.down ? "#ffdb79" : stay.hovered ? "#428bf3" : "#115bcc"
                    }
                    contentItem: Text {
                        id: label
                        Accessible.ignored: true
                        text: stay.text
                        textFormat: Text.PlainText
                        font.family: Style.font.family
                        font.pixelSize: Style.font.body
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        color: panel.host.pinned || stay.down ? "#0d3460" : "white"
                    }
                }
                ShelfButton {
                    image: "art/settings.png"
                    text: panel.strings.t("themeSettings")
                    onClicked: {
                        panel.host.dismiss()
                        panel.host.settings()
                    }
                }
                ShelfButton {
                    id: close
                    text: panel.strings.t("close")
                    contentItem: Image {
                        source: "frame/buttons.png"
                        sourceClipRect: Qt.rect(0, (close.down ? 2 : close.hovered || close.visualFocus ? 1 : 0) * 21, 21, 21)
                        fillMode: Image.PreserveAspectFit
                    }
                    onClicked: panel.host.dismiss()
                }
            }
        }
        Rectangle {
            id: deck
            anchors { fill: parent; margins: Style.space(4); topMargin: panel.headerHeight + 1 }
            gradient: Gradient {
                GradientStop { position: 0; color: "#e6effd" }
                GradientStop { position: 1; color: "#acc7ee" }
            }
            Row {
                id: tabRow
                Accessible.role: Accessible.PageTabList
                Accessible.name: panel.strings.t("shelf.items")
                visible: panel.compact
                x: panel.gap
                y: panel.gap
                height: visible ? Style.space(31) : 0
                width: parent.width - 2 * x
                spacing: 2
                Repeater {
                    id: tabs
                    model: panel.compact ? panel.items : []
                    delegate: LunaButton {
                        required property string modelData
                        readonly property string kind: modelData
                        width: Math.floor((tabRow.width + tabRow.spacing) / tabs.count) - tabRow.spacing
                        height: tabRow.height
                        primary: panel.current === kind
                        Accessible.role: Accessible.PageTab
                        Accessible.selectable: true
                        Accessible.selected: primary
                        Accessible.onPressAction: if (visible && enabled) click()
                        text: panel.strings.t("shelf." + kind)
                        onClicked: panel.current = kind
                    }
                }
            }
            Item {
                id: panes
                anchors { fill: parent; margins: panel.gap; topMargin: panel.gap + tabRow.height + (panel.compact ? panel.gap : 0) }
                Repeater {
                    id: columns
                    model: panel.items
                    delegate: Loader {
                        id: cell
                        required property int index
                        required property string modelData
                        readonly property string kind: modelData
                        readonly property real span: (panes.width + panel.gap) / columns.count
                        visible: !panel.compact || panel.current === kind
                        x: panel.compact ? 0 : Math.round(index * span)
                        width: panel.compact ? panes.width : Math.round((index + 1) * span) - x - panel.gap
                        height: parent.height
                        sourceComponent: kind === "notes" || kind === "tasks" ? documents : entries
                        Component { id: documents; ShelfDocument { view: panel; kind: cell.kind } }
                        Component { id: entries; ShelfEntries { view: panel; kind: cell.kind } }
                        Rectangle {
                            visible: panel.host.target === cell.kind
                            anchors.fill: parent
                            border.width: Style.space(2)
                            border.color: "#e3991b"
                            color: "#28ffdb71"
                            z: 5
                        }
                    }
                }
            }
        }
    }
}
