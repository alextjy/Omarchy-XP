pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "ResourceStats.js" as Stats

Rectangle {
    id: inspector
    required property var monitor
    required property var entry
    signal inspect(var row)
    signal dismiss()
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
    readonly property var relatives: {
        if (!entry) return []
        if (entry.members) return entry.members
        return monitor.processes.filter(row => row.pid === entry.parent || row.parent === entry.pid)
    }
    onEntryChanged: {
        const key = entry ? Stats.processId(entry) : ""
        const previous = trace[trace.length - 1]
        if (previous?.key !== key) {
            trace = []
            scroll.contentY = 0
        }
        if (!entry || (previous?.key === key && previous.time === monitor.reading.time)) return
        const point = {key, time: monitor.reading.time, cpu: entry.cpu, memoryUsed: entry.memory}
        trace = trace.filter(sample => point.time - sample.time <= 900000).concat(point)
    }

    color: "#f5f8ff"
    border.color: "#b3c6df"
    ResourceLabel {
        id: title
        height: Style.space(31)
        leftPadding: Style.space(9)
        width: close.x
        font.bold: true
        color: "#153f91"
        text: inspector.entry?.name ?? inspector.monitor.t("exited")
    }
    AbstractButton {
        id: close
        anchors { right: parent.right; verticalCenter: title.verticalCenter }
        width: title.height
        height: width
        hoverEnabled: true
        Accessible.name: inspector.monitor.strings.t("close")
        contentItem: ResourceLabel {
            text: "×"
            font.pixelSize: Style.space(18)
            color: close.hovered || close.visualFocus ? "#c43d16" : "#153f91"
            horizontalAlignment: Text.AlignHCenter
        }
        onClicked: inspector.dismiss()
    }

    component ValueRow: Item {
        required property string caption
        required property string value
        width: parent.width
        height: Style.space(23)
        ResourceLabel { width: parent.width * 0.48; height: parent.height; text: parent.caption; color: "#4c637d" }
        ResourceLabel {
            anchors.right: parent.right
            width: parent.width * 0.52
            height: parent.height
            text: parent.value
            horizontalAlignment: Text.AlignRight
        }
    }
    Flickable {
        id: scroll
        visible: !!inspector.entry
        anchors { top: title.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; margins: 1 }
        contentHeight: fields.height + Style.space(8)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: LunaScrollBar { id: bar }
        Column {
            id: fields
            x: Style.space(8)
            width: scroll.width - 2 * x - (bar.visible ? bar.width : 0)
            readonly property var row: inspector.entry ?? {}
            readonly property var host: inspector.monitor
            ResourceLabel {
                width: parent.width
                text: (fields.row.members ? fields.host.countText("members", fields.row.count)
                    : "PID " + fields.row.pid) + "   ·   " + fields.row.user
            }
            Repeater {
                model: ["cpu", "memoryUsed"]
                delegate: Column {
                    id: series
                    required property string modelData
                    width: fields.width
                    topPadding: Style.space(6)
                    bottomPadding: Style.space(4)
                    ValueRow {
                        caption: series.modelData === "cpu" ? "CPU" : fields.host.t("memory")
                        value: series.modelData === "cpu" ? fields.host.value("cpu", fields.row)
                            : Stats.size(fields.row.memory, I18n)
                    }
                    ResourceChart {
                        width: parent.width
                        height: Style.space(50)
                        viewer: fields.host
                        samples: inspector.trace.filter(sample => fields.host.reading.time - sample.time <= span)
                        metric: series.modelData
                        ink: metric === "cpu" ? fields.host.inks.cpu : fields.host.inks.memory
                        interactive: true
                    }
                }
            }
            ValueRow {
                visible: !fields.row.members
                caption: fields.host.t("state")
                value: fields.host.t(({R: "running", S: "sleeping", I: "sleeping", D: "waitingIO",
                    T: "stopped", t: "stopped", Z: "zombie"})[fields.row.state] ?? "unknown")
            }
            ValueRow { caption: fields.host.t("threads"); value: fields.row.threads == null ? "--" : I18n.formatNumber(fields.row.threads) }
            ValueRow {
                visible: !fields.row.members
                caption: fields.host.t("cpuTime")
                value: Stats.duration(fields.row.seconds)
            }
            ValueRow { caption: fields.host.t("read"); value: fields.host.value("read", fields.row) }
            ValueRow { caption: fields.host.t("write"); value: fields.host.value("write", fields.row) }
            ResourceLabel {
                visible: inspector.relatives.length > 0
                height: Style.space(30)
                font.bold: true
                color: "#153f91"
                text: fields.host.t(fields.row.members ? "processes" : "related")
            }
            Repeater {
                model: inspector.relatives.length
                delegate: AbstractButton {
                    id: relation
                    required property int index
                    readonly property var row: inspector.relatives[index]
                    width: fields.width
                    height: Style.space(24)
                    hoverEnabled: true
                    text: (fields.row.members ? "" : fields.host.t(row?.pid === fields.row.parent ? "parent" : "child")
                        + "   ") + (row?.pid ?? "") + "   " + (row?.name ?? "")
                    contentItem: ResourceLabel {
                        text: relation.text
                        color: "#154da5"
                        font.underline: relation.hovered || relation.visualFocus
                    }
                    onClicked: if (row) inspector.inspect(row)
                }
            }
        }
    }
}
