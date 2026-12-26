pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell
import qs.Commons
import "ResourceStats.js" as Stats
import "../k1/qml/Tokens.js" as K1

Rectangle {
    id: inspector
    required property var monitor
    required property var entry
    signal inspect(var row)
    signal dismiss()
    Accessible.role: Accessible.Grouping
    Accessible.name: title.text + "  " + identity.text
    Keys.onPressed: event => {
        const end = Math.max(0, scroll.contentHeight - scroll.height)
        switch (event.key) {
        case Qt.Key_Home: scroll.contentY = 0; break
        case Qt.Key_End: scroll.contentY = end; break
        case Qt.Key_PageUp: scroll.contentY = Math.max(0, scroll.contentY - scroll.height); break
        case Qt.Key_PageDown: scroll.contentY = Math.min(end, scroll.contentY + scroll.height); break
        default: return
        }
        event.accepted = true
    }
    property var trace: []
    Connections {
        target: inspector.monitor
        function onIntervalChanged() { inspector.trace = [] }
        // A reused row still contributes a new point to the trace.
        function onReadingChanged() { if (inspector.entry) Qt.callLater(inspector.record) }
    }
    readonly property int pad: Style.space(K1.inset)
    readonly property bool wide: width > Style.space(410)
    readonly property var elapsed: monitor.details.ticksPerSecond && entry?.start != null
        ? Math.max(0, monitor.details.uptime - entry.start / monitor.details.ticksPerSecond) : null
    readonly property var relatives: {
        if (!entry) return []
        if (entry.members) return entry.members
        const parent = monitor.processes.find(row => row.pid === entry.parent)
        const children = monitor.processes.filter(row => row.parent === entry.pid)
        return parent ? [parent, ...children] : children
    }
    onEntryChanged: Qt.callLater(record)
    function record() {
        const key = entry ? Stats.processId(entry) : ""
        const previous = trace[trace.length - 1]
        if (previous?.key !== key) {
            trace = []
            scroll.contentY = 0
            copied.stop()
        }
        if (!entry || (previous?.key === key && previous.time === monitor.reading.time)) return
        const point = {key, time: monitor.reading.time, cpu: entry.cpu, memoryUsed: entry.memory}
        trace = trace.filter(sample => point.time - sample.time <= 900000).concat(point)
    }

    color: K1.railStart
    border.color: K1.line
    AppIcon {
        id: icon
        x: inspector.pad
        width: Style.space(30)
        anchors.verticalCenter: title.verticalCenter
        appLibrary: inspector.monitor.appLibrary
        appId: /^[a-zA-Z0-9_.-]+$/.test(title.text) ? title.text : ""
        entry: inspector.entry ? DesktopEntries.heuristicLookup(title.text) : null
    }
    ResourceLabel {
        id: title
        height: Style.space(49)
        x: icon.x + icon.width + inspector.pad
        width: Math.max(0, close.x - x)
        bottomPadding: Style.space(K1.group)
        font.bold: true
        font.pixelSize: Style.font.title
        color: K1.activeText
        text: inspector.entry?.name ?? inspector.monitor.t("exited")
        HoverHandler { id: nameHover }
        LunaTip { visible: nameHover.hovered && title.truncated; text: title.text }
    }
    ResourceLabel {
        id: identity
        x: title.x
        y: Style.space(24)
        width: title.width
        color: K1.muted
        text: !inspector.entry ? "" : (inspector.entry.members ? inspector.monitor.countText("members", inspector.entry.count)
            : "PID " + inspector.entry.pid) + "   ·   " + inspector.entry.user
    }
    AbstractButton {
        id: close
        anchors { right: parent.right; verticalCenter: title.verticalCenter }
        width: Style.space(32)
        height: width
        hoverEnabled: true
        Accessible.name: inspector.monitor.strings.t("close")
        contentItem: ResourceLabel {
            text: "×"
            font.pixelSize: Style.space(K1.heading)
            color: close.hovered || close.visualFocus ? K1.danger : K1.activeText
            horizontalAlignment: Text.AlignHCenter
        }
        onClicked: inspector.dismiss()
    }

    component ValueRow: Item {
        required property string caption
        required property string value
        property string alert: ""
        property bool strong: false
        Accessible.role: Accessible.StaticText
        Accessible.name: caption + "  " + value
        width: parent?.width ?? 0
        height: Style.space(24)
        ResourceLabel {
            width: Math.max(0, parent.width - field.width - Style.space(K1.gap))
            height: parent.height
            text: parent.caption
            color: K1.muted
        }
        ResourceLabel {
            id: field
            anchors.right: parent.right
            width: Math.min(implicitWidth, parent.width * 0.64)
            height: parent.height
            text: parent.value
            horizontalAlignment: Text.AlignRight
            color: parent.alert || K1.text
            font.bold: parent.strong || !!parent.alert
        }
    }
    Timer { id: copied; interval: 1800 }
    Connections {
        target: inspector.Window.window
        function onActiveFocusItemChanged() {
            const item = inspector.Window.activeFocusItem
            for (let owner = item?.parent; owner; owner = owner.parent) {
                if (owner === fields) return inspector.monitor.reveal(scroll, item)
            }
        }
    }
    Flickable {
        id: scroll
        visible: !!inspector.entry
        anchors { top: title.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
        contentHeight: fields.height + Style.space(8)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: LunaScrollBar {
            id: bar
            Accessible.name: title.text
        }
        Column {
            id: fields
            x: inspector.pad
            width: scroll.width - 2 * x - (bar.visible ? bar.width : 0)
            readonly property var row: inspector.entry ?? {}
            readonly property var host: inspector.monitor
            ResourceProcessActions {
                id: actions
                width: fields.width
                monitor: fields.host
                entry: inspector.entry
            }
            Grid {
                id: charts
                columns: inspector.wide ? 2 : 1
                width: fields.width
                columnSpacing: inspector.pad
                topPadding: Style.space(K1.tight)
                bottomPadding: Style.space(K1.gap)
                Repeater {
                    model: inspector.visible ? ["cpu", "memory"] : []
                    delegate: Column {
                        id: series
                        required property string modelData
                        width: Math.floor((charts.width + charts.columnSpacing) / charts.columns - charts.columnSpacing)
                        ValueRow {
                            caption: fields.host.metricName(series.modelData)
                            value: series.modelData === "cpu" ? fields.host.value("cpu", fields.row)
                                : Stats.size(fields.row.memory, I18n)
                            strong: true
                            alert: fields.host.processColor(series.modelData, fields.row)
                        }
                        ResourceChart {
                            width: parent.width
                            height: Style.space(53)
                            viewer: fields.host
                            samples: inspector.trace.filter(sample => fields.host.reading.time - sample.time <= span)
                            metric: series.modelData === "cpu" ? "cpu" : "memoryUsed"
                            ink: fields.host.inks[series.modelData]
                        }
                    }
                }
            }
            Rectangle { width: fields.width; height: 1; color: K1.railBorder }
            ValueRow {
                visible: !fields.row.members
                caption: fields.host.t("state")
                value: fields.host.t(({R: "running", S: "sleeping", I: "sleeping", D: "waitingIO",
                    T: "stopped", t: "stopped", Z: "zombie"})[fields.row.state] ?? "unknown")
            }
            ValueRow { caption: fields.host.t("threads"); value: fields.row.threads == null ? "--" : I18n.formatNumber(fields.row.threads) }
            ValueRow {
                visible: !fields.row.members
                caption: fields.host.t("elapsed")
                value: Stats.duration(inspector.elapsed)
            }
            ValueRow { caption: fields.host.t("cpuTime"); value: Stats.duration(fields.row.seconds) }
            ValueRow { caption: fields.host.t("virtual"); value: Stats.size(fields.row.virtual, I18n) }
            Repeater {
                model: ["read", "write"]
                delegate: ValueRow {
                    required property string modelData
                    caption: fields.host.t(modelData) + " / " + fields.host.t("total")
                    alert: fields.host.processColor(modelData, fields.row)
                    value: fields.host.value(modelData, fields.row) + " / " + Stats.size(fields.row[modelData + "Bytes"], I18n)
                }
            }
            Column {
                visible: !!actions.commandLine
                topPadding: Style.space(K1.gap)
                width: fields.width
                Item {
                    width: fields.width
                    height: Style.space(29)
                    ResourceLabel {
                        width: copy.x
                        height: parent.height
                        text: fields.host.t("command")
                        font.bold: true
                        color: K1.activeText
                    }
                    LunaButton {
                        id: copy
                        anchors.right: parent.right
                        visible: !actions.truncated
                        text: copied.running ? fields.host.t("copied") : fields.host.strings.t("copy")
                        Accessible.description: fields.host.t("command")
                        onClicked: {
                            Quickshell.clipboardText = actions.commandLine
                            copied.restart()
                        }
                    }
                }
                Rectangle {
                    color: K1.paper
                    border.color: K1.railBorder
                    width: fields.width
                    height: command.implicitHeight + Style.space(12)
                    ResourceLabel {
                        id: command
                        Accessible.role: Accessible.StaticText
                        Accessible.name: fields.host.t("command") + "  " + text
                        anchors.centerIn: parent
                        width: parent.width - Style.space(12)
                        text: actions.commandLine + (actions.truncated ? "…" : "")
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                        font.family: K1.mono
                        font.pixelSize: Style.font.bodySmall
                    }
                }
            }
            ResourceLabel {
                visible: inspector.relatives.length > 0
                height: Style.space(30)
                font.bold: true
                color: K1.activeText
                text: fields.host.t(fields.row.members ? "processes" : "related")
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Repeater {
                model: inspector.relatives.length
                delegate: AbstractButton {
                    id: relation
                    required property int index
                    readonly property var row: inspector.relatives[index]
                    property var pressedRow: null
                    width: fields.width
                    height: Style.space(24)
                    hoverEnabled: true
                    text: (fields.row.members ? "" : fields.host.t(row?.pid === fields.row.parent ? "parent" : "child")
                        + "   ") + (row?.name ?? "")
                    Accessible.name: text + " · " + pid.text
                    Accessible.onShowOnScreenAction: if (visible) fields.host.reveal(scroll, relation)
                    contentItem: Item {
                        ResourceLabel {
                            width: parent.width - pid.width - Style.space(K1.tight)
                            height: parent.height
                            text: relation.text
                            color: K1.link
                            font.underline: relation.hovered || relation.visualFocus
                        }
                        ResourceLabel {
                            id: pid
                            anchors.right: parent.right
                            height: parent.height
                            text: "PID " + (relation.row?.pid ?? "")
                            color: K1.muted
                        }
                    }
                    onPressed: pressedRow = row
                    onClicked: if (pressedRow ?? row) inspector.inspect(pressedRow ?? row)
                }
            }
        }
    }
}
