pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell
import qs.Commons
import "ResourceStats.js" as Stats
import "../k1/qml/Tokens.js" as K1

Item {
    id: table
    required property var monitor
    readonly property bool full: monitor.inspecting
    readonly property bool inspecting: full && !!selection
    readonly property bool side: width >= Style.space(700)
    readonly property bool detailOnly: inspecting && !side && height < Style.space(410)
    readonly property int rowHeight: Style.space(full ? K1.navHeight : K1.buttonHeight)
    readonly property int gap: Style.space(K1.gap)
    property string column: "cpu"
    property string scope: "allUsers"
    property bool descending: true
    property string selection: ""
    readonly property bool grouped: full && group.checked
    readonly property bool filtered: full && (scope !== "allUsers" || search.text.trim().length > 0)
    readonly property var rows: visible ? Stats.processRows(monitor.processes, full ? search.text : "",
        grouped, column, descending, full ? scope : "allUsers") : []
    readonly property int matchedCount: grouped ? rows.reduce((count, row) => count + row.count, 0) : rows.length
    readonly property var match: Stats.processSelection(rows, selection)
    readonly property int selectedIndex: match.index
    readonly property var selected: match.row
    readonly property real rowWidth: area.width - 2 - (scrollbar.visible ? scrollbar.width : 0)
    readonly property var columns: Stats.processColumns(Math.floor(rowWidth * 100 / Style.space(100)),
        monitor.page === "disk", grouped, column)
    implicitHeight: tools.height + headings.height + 4 * rowHeight + 2
    onFullChanged: if (!full) {
        selection = ""
        group.checked = false
        scope = "allUsers"
        search.clear()
    }
    onSelectedIndexChanged: if (selection && selectedIndex < 0) Qt.callLater(clearExpired)
    onSelectionChanged: if (selection) Qt.callLater(clearExpired)
    function clearExpired() {
        if (selection && !selected) back()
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
        scope = "allUsers"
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
        if (key === "seconds") return Stats.duration(row.seconds)
        if (key === "read" || key === "write") return monitor.value(key, row)
        if (key === "threads" || key === "count") return I18n.formatNumber(row[key])
        return String(row[key])
    }

    function columnName(key) {
        switch (key) {
        case "cpu": case "pid": return key.toUpperCase()
        case "read": return monitor.t("readColumn")
        case "write": return monitor.t("writeColumn")
        case "seconds": return monitor.t("cpuTime")
        default: return monitor.t(key)
        }
    }

    function columnWidth(key) {
        if (key !== "name") return Style.space(Stats.processWidths[key])
        return Math.max(0, rowWidth - columns.slice(1).reduce((sum, id) => sum + Style.space(Stats.processWidths[id]), 0))
    }

    Item {
        id: tools
        visible: !table.detailOnly
        width: parent.width
        height: Style.space(table.full ? K1.row : K1.navHeight)
        ResourceLabel {
            visible: !table.full
            width: Math.max(0, showAll.x - table.gap)
            height: parent.height
            font.bold: true
            font.pixelSize: Style.font.subtitle
            color: K1.ink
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
                color: K1.link
                font.underline: showAll.hovered || showAll.visualFocus
            }
            onClicked: table.monitor.navigate("processes")
        }
        LunaSearchField {
            id: search
            visible: table.full
            strings: table.monitor.strings
            width: Math.min(Style.space(335), Math.max(1, filter.x - table.gap))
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
        InputPicker {
            id: filter
            visible: table.full
            anchors { right: group.left; rightMargin: table.gap; verticalCenter: search.verticalCenter }
            width: Math.min(Style.space(150), parent.width * 0.31)
            selection: table.scope
            options: ["allUsers", "mine", "others", "active"].map(id => ({value: id, label: table.monitor.t(id)}))
            Accessible.name: table.monitor.t("scope")
            onChanged: value => {
                table.selection = ""
                table.scope = value
                list.positionViewAtBeginning()
            }
        }
        LunaCheck {
            id: group
            visible: table.full
            anchors { right: parent.right; verticalCenter: search.verticalCenter }
            text: table.monitor.t("group")
            width: Math.min(Style.space(135), parent.width * 0.33)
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
        border.color: K1.railBorder
        color: K1.paper
        Row {
            id: headings
            x: 1
            y: 1
            height: Style.space(K1.buttonHeight)
            Repeater {
                model: table.columns
                delegate: AbstractButton {
                    id: heading
                    required property string modelData
                    readonly property bool sorted: table.column === modelData
                    width: table.columnWidth(modelData)
                    height: headings.height
                    hoverEnabled: true
                    text: table.columnName(modelData)
                    Accessible.role: Accessible.ColumnHeader
                    Accessible.name: text
                    Accessible.selected: sorted
                    Accessible.description: !sorted ? "" : table.descending ? table.monitor.strings.t("descending") : "▲"
                    Accessible.onPressAction: if (visible && enabled) click()
                    ToolTip.visible: (hovered || visualFocus) && contentItem.truncated
                    ToolTip.text: text
                    ToolTip.delay: 500
                    onClicked: {
                        table.descending = sorted ? !table.descending : !["name", "user", "pid"].includes(modelData)
                        table.column = modelData
                        list.positionViewAtBeginning()
                    }
                    background: BorderImage {
                        source: heading.down ? "../k1/controls/column-down.png" : heading.hovered || heading.visualFocus
                            ? "../k1/controls/column-hot.png" : "../k1/controls/column.png"
                        border { left: 3; right: 3; top: 3; bottom: 4 }
                    }
                    contentItem: ResourceLabel {
                        text: heading.text + (heading.sorted ? (table.descending ? " ▼" : " ▲") : "")
                        leftPadding: Style.space(K1.gap)
                        rightPadding: Style.space(K1.tight)
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: Style.font.bodySmall
                        horizontalAlignment: ["name", "user"].includes(heading.modelData) ? Text.AlignLeft : Text.AlignRight
                        color: K1.text
                    }
                }
            }
        }
        ListView {
            id: list
            Accessible.role: Accessible.List
            Accessible.name: table.monitor.t(table.full ? "processes" : "top")
            Accessible.description: count ? "" : emptyLabel.text
            Accessible.onScrollUpAction: if (visible && enabled && interactive) scrollbar.decrease()
            Accessible.onScrollDownAction: if (visible && enabled && interactive) scrollbar.increase()
            anchors { top: headings.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1; topMargin: 0 }
            clip: true
            model: table.full ? table.rows.length : Math.min(table.rows.length, Math.floor(height / table.rowHeight))
            interactive: table.full
            activeFocusOnTab: true
            keyNavigationEnabled: false
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: LunaScrollBar {
                id: scrollbar
                Accessible.name: list.Accessible.name
                lineHeight: table.rowHeight
            }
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
                Accessible.role: Accessible.ListItem
                Accessible.id: entry ? "resource.process." + Stats.processId(entry) : ""
                Accessible.name: !entry ? "" : text + (entry.members ? " · " + entry.user : " · PID " + entry.pid)
                Accessible.selectable: true
                Accessible.selected: selected
                Accessible.focused: selected && list.activeFocus
                Accessible.description: table.columns.slice(1)
                    .filter(key => key !== "pid" && !(entry?.members && key === "user"))
                    .map(key => table.columnName(key) + " " + table.cell(entry, key)).join(", ")
                Accessible.onPressAction: if (visible && enabled) table.inspect(entry)
                Accessible.onShowOnScreenAction: if (visible && index >= 0) list.positionViewAtIndex(index, ListView.Contain)
                onPressed: pressedEntry = entry
                onClicked: table.inspect(pressedEntry ?? entry)
                background: LunaSelection {
                    selected: line.selected
                    hovered: line.hovered
                    pressed: line.down
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.rule }
                    LunaFocus { anchors.fill: parent; visible: line.selected && list.activeFocus; ink: K1.focus }
                }
                contentItem: Row {
                    Repeater {
                        model: table.columns
                        delegate: Rectangle {
                            id: cell
                            required property string modelData
                            readonly property string alert: table.monitor.processColor(modelData, line.entry)
                            width: table.columnWidth(modelData)
                            height: line.height
                            color: line.selected || !alert ? "transparent" : alert === Stats.red ? K1.alertFill : K1.warningFill
                            ResourceLabel {
                                id: label
                                anchors.fill: parent
                                text: table.cell(line.entry, cell.modelData)
                                leftPadding: Style.space(cell.modelData === "name" ? K1.pad + K1.tight : K1.gap)
                                rightPadding: Style.space(K1.gap)
                                font.bold: !!cell.alert
                                readonly property bool numeric: !["name", "user"].includes(cell.modelData)
                                font.family: numeric ? K1.mono : Style.font.family
                                font.pixelSize: numeric ? Style.font.caption : Style.font.body
                                color: cell.alert || (line.selected || cell.modelData === table.column ? K1.selectedText : K1.text)
                                horizontalAlignment: ["name", "user"].includes(cell.modelData) ? Text.AlignLeft : Text.AlignRight
                            }
                            Loader {
                                anchors.fill: parent
                                active: label.truncated && line.hovered
                                sourceComponent: Item {
                                    HoverHandler { id: hover }
                                    LunaTip { visible: hover.hovered; text: label.text }
                                }
                            }
                            Loader {
                                active: parent.modelData === "name"
                                anchors.verticalCenter: parent.verticalCenter
                                x: Style.space(K1.tight)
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
                id: emptyLabel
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
        width: table.side ? Math.min(Style.space(330), Math.max(Style.space(285), table.width * 0.38)) : table.width
        height: table.detailOnly ? table.height : table.side ? area.height
            : Math.min(Style.space(320), (table.height - tools.height) * 0.57)
        anchors { right: parent.right; bottom: parent.bottom }
        onInspect: row => table.related(row)
        onDismiss: table.back()
        Keys.onDownPressed: table.move(1)
        Keys.onUpPressed: table.move(-1)
    }
}
