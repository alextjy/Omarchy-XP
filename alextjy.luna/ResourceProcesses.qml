pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell
import qs.Commons
import "ResourceStats.js" as Stats

Item {
    id: table
    required property var monitor
    readonly property bool full: monitor.inspecting
    readonly property bool inspecting: full && !!selection
    readonly property bool side: width >= Style.space(710)
    readonly property bool detailOnly: inspecting && !side && height < Style.space(240)
    readonly property int rowHeight: Style.space(25)
    readonly property int gap: Style.space(9)
    property string column: "cpu"
    property bool descending: true
    property string selection: ""
    readonly property bool grouped: full && group.checked
    readonly property var rows: visible ? Stats.processRows(monitor.processes, full ? search.text : "",
        grouped, column, descending) : []
    readonly property int selectedIndex: selection ? rows.findIndex(row => Stats.processId(row) === selection) : -1
    readonly property var selected: rows[selectedIndex] ?? null
    readonly property var columns: {
        const width = area.width
        const disk = monitor.page === "disk"
        const keys = ["name", grouped ? "count" : "pid"]
        if (!disk || width >= Style.space(565)) keys.push("cpu", "memory")
        if (disk) keys.push("read", "write")
        if (disk && width < Style.space(705)) return keys
        if (width >= Style.space(465)) keys.push("threads")
        if (width >= Style.space(570)) keys.push("user")
        if (!disk && width >= Style.space(705)) keys.push("read", "write")
        return keys
    }
    implicitHeight: tools.height + headings.height + 5 * rowHeight + 2
    onFullChanged: if (!full) {
        selection = ""
        group.checked = false
        search.clear()
    }
    Connections {
        target: table.monitor
        function onPageChanged() {
            if (table.full) return
            table.column = ({memory: "memory", disk: "read"})[table.monitor.page] ?? "cpu"
            table.descending = true
        }
    }

    function find() {
        if (detailOnly) selection = ""
        search.forceActiveFocus(Qt.ShortcutFocusReason)
        search.selectAll()
    }

    function back() {
        if (selection) {
            const index = selectedIndex
            selection = ""
            list.forceActiveFocus()
            if (index >= 0) list.positionViewAtIndex(index, ListView.Contain)
        } else if (search.text) search.clear()
        else return false
        return true
    }

    function inspect(row) {
        if (!row) return
        const key = Stats.processId(row)
        monitor.navigate("processes")
        selection = key
        if (detailOnly) inspector.forceActiveFocus(Qt.MouseFocusReason)
        else {
            list.forceActiveFocus(Qt.MouseFocusReason)
            Qt.callLater(reveal)
        }
    }

    function reveal() {
        if (selectedIndex >= 0) list.positionViewAtIndex(selectedIndex, ListView.Contain)
    }

    function related(row) {
        search.clear()
        group.checked = false
        inspect(row)
    }

    function move(step) {
        const next = selectedIndex < 0 ? 0 : Math.min(rows.length - 1, Math.max(0, selectedIndex + step))
        inspect(rows[next])
    }

    function cell(row, key) {
        if (row?.[key] == null) return "--"
        if (key === "cpu") return I18n.formatNumber(row.cpu, 1) + "%"
        if (key === "memory") return Stats.size(row.memory, I18n)
        if (key === "read" || key === "write") return monitor.value(key, row)
        if (key === "threads" || key === "count") return I18n.formatNumber(row[key])
        return String(row[key])
    }

    function columnWidth(key) {
        const widths = {pid: 65, count: 65, cpu: 70, memory: 87, threads: 69, user: 90, read: 87, write: 87}
        if (key !== "name") return Style.space(widths[key])
        return Math.max(0, area.width - 2 - (scrollbar.visible ? scrollbar.width : 0)
            - columns.slice(1).reduce((sum, id) => sum + Style.space(widths[id]), 0))
    }

    Item {
        id: tools
        visible: !table.detailOnly
        width: parent.width
        height: Style.space(table.full ? 37 : 32)
        ResourceLabel {
            visible: !table.full
            height: parent.height
            font.bold: true
            font.pixelSize: Style.font.subtitle
            color: "#16499e"
            text: table.monitor.t("top")
        }
        AbstractButton {
            id: showAll
            visible: !table.full
            height: parent.height
            anchors.right: parent.right
            hoverEnabled: true
            text: table.monitor.t("all")
            contentItem: ResourceLabel {
                text: showAll.text + "  ›"
                color: "#154da5"
                font.underline: showAll.hovered || showAll.visualFocus
            }
            onClicked: table.monitor.navigate("processes")
        }
        LunaSearchField {
            id: search
            visible: table.full
            strings: table.monitor.strings
            width: Math.min(Style.space(335), group.x - table.gap)
            placeholderText: table.monitor.t("search")
            onClearRequested: {
                clear()
                forceActiveFocus()
            }
            onTextChanged: {
                table.selection = ""
                list.positionViewAtBeginning()
            }
            onAccepted: table.inspect(table.rows[0])
            Keys.onDownPressed: table.move(1)
        }
        LunaCheck {
            id: group
            visible: table.full
            anchors { right: parent.right; verticalCenter: search.verticalCenter }
            text: table.monitor.t("group")
            onPicked: next => checked = next
            onCheckedChanged: {
                table.selection = ""
                if (["count", "pid"].includes(table.column)) table.column = checked ? "count" : "pid"
                list.positionViewAtBeginning()
            }
        }
    }
    Rectangle {
        id: area
        visible: !table.detailOnly
        y: tools.height
        width: table.width - (table.inspecting && table.side ? inspector.width + table.gap : 0)
        height: table.height - y - (table.inspecting && !table.side && !table.detailOnly ? inspector.height + table.gap : 0)
        border.color: "#7f9db9"
        color: "white"
        Row {
            id: headings
            x: 1
            y: 1
            height: Style.space(24)
            Repeater {
                model: table.columns
                delegate: AbstractButton {
                    id: heading
                    required property string modelData
                    readonly property bool sorted: table.column === modelData
                    width: table.columnWidth(modelData)
                    height: headings.height
                    hoverEnabled: true
                    text: modelData === "cpu" || modelData === "pid" ? modelData.toUpperCase() : table.monitor.t(modelData)
                    onClicked: {
                        table.descending = sorted ? !table.descending : !["name", "user", "pid"].includes(modelData)
                        table.column = modelData
                        list.positionViewAtBeginning()
                    }
                    background: BorderImage {
                        source: heading.down ? "files/art/column-down.png" : heading.hovered || heading.visualFocus
                            ? "files/art/column-hot.png" : "files/art/column.png"
                        border { left: 3; right: 3; top: 3; bottom: 4 }
                    }
                    contentItem: ResourceLabel {
                        text: heading.text + (heading.sorted ? (table.descending ? " ▼" : " ▲") : "")
                        leftPadding: Style.space(6)
                        rightPadding: Style.space(5)
                        horizontalAlignment: ["name", "user"].includes(heading.modelData) ? Text.AlignLeft : Text.AlignRight
                        color: "#1c2631"
                    }
                }
            }
        }
        ListView {
            id: list
            anchors { top: headings.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
            clip: true
            model: table.full ? table.rows.length : Math.min(table.rows.length, Math.floor(height / table.rowHeight))
            interactive: table.full
            activeFocusOnTab: true
            keyNavigationEnabled: false
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: LunaScrollBar { id: scrollbar; lineHeight: table.rowHeight }
            Keys.onDownPressed: table.move(1)
            Keys.onUpPressed: table.move(-1)
            Keys.onPressed: event => {
                const page = Math.max(1, Math.floor(height / table.rowHeight) - 1)
                switch (event.key) {
                case Qt.Key_Home: table.inspect(table.rows[0]); break
                case Qt.Key_End: table.inspect(table.rows[table.rows.length - 1]); break
                case Qt.Key_PageDown: table.move(page); break
                case Qt.Key_PageUp: table.move(-page); break
                default: return
                }
                event.accepted = true
            }
            Keys.onReturnPressed: table.inspect(table.selected ?? table.rows[0])
            Keys.onEnterPressed: table.inspect(table.selected ?? table.rows[0])
            delegate: AbstractButton {
                id: line
                required property int index
                readonly property var entry: table.rows[index]
                property var pressedEntry: null
                readonly property bool selected: table.selectedIndex === index
                width: list.width - (scrollbar.visible ? scrollbar.width : 0)
                height: table.rowHeight
                focusPolicy: Qt.NoFocus
                hoverEnabled: true
                text: entry?.name ?? ""
                Accessible.selected: selected
                onPressed: pressedEntry = entry
                onClicked: table.inspect(pressedEntry ?? entry)
                background: Rectangle {
                    color: line.selected ? "#316ac5" : line.hovered ? "#e0edff" : line.index % 2 ? "#f5f8fc" : "white"
                }
                contentItem: Row {
                    Repeater {
                        model: table.columns
                        delegate: ResourceLabel {
                            required property string modelData
                            width: table.columnWidth(modelData)
                            height: line.height
                            text: table.cell(line.entry, modelData)
                            leftPadding: Style.space(modelData === "name" ? 29 : 6)
                            rightPadding: Style.space(6)
                            color: line.selected ? "white" : modelData === table.column ? "#134a96" : "#14263c"
                            horizontalAlignment: ["name", "user"].includes(modelData) ? Text.AlignLeft : Text.AlignRight
                            Loader {
                                active: parent.modelData === "name"
                                anchors.verticalCenter: parent.verticalCenter
                                x: Style.space(6)
                                sourceComponent: AppIcon {
                                    width: Style.space(16)
                                    appLibrary: table.monitor.appLibrary
                                    appId: /^[a-zA-Z0-9_.-]+$/.test(line.text) ? line.text : ""
                                    entry: DesktopEntries.heuristicLookup(line.text)
                                }
                            }
                        }
                    }
                }
            }
            ResourceLabel {
                anchors.centerIn: parent
                visible: !list.count
                text: table.monitor.t(table.monitor.reading.details ? "empty" : "waiting")
            }
        }
    }
    ResourceInspector {
        id: inspector
        visible: table.inspecting
        monitor: table.monitor
        entry: table.selected
        width: table.side ? Style.space(240) : table.width
        height: table.detailOnly ? table.height : table.side ? area.height
            : Math.min(Style.space(226), (table.height - tools.height) * 0.48)
        anchors { right: parent.right; bottom: parent.bottom }
        onInspect: row => table.related(row)
        onDismiss: table.back()
        Keys.onDownPressed: table.move(1)
        Keys.onUpPressed: table.move(-1)
    }
}
