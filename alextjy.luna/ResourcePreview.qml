pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.Commons
import "ResourceStats.js" as Stats
import "../k1/qml/Tokens.js" as K1

PanelWindow {
    id: preview
    required property Item sourceItem
    readonly property var bar: sourceItem.QsWindow.window
    readonly property bool topBar: !!bar?.anchors.top && !bar.anchors.bottom
    readonly property int offset: (bar?.height ?? 0) + Style.space(2)
    readonly property var reading: sourceItem.reading
    readonly property int gap: Style.space(K1.gap)
    // Size the columns from localized captions. Live samples must not move the panel.
    readonly property int usageWidth: Math.ceil(Math.max(memory.labelWidth,
        reading.swapTotal ? swap.labelWidth : 0) + Style.space(K1.inset))
    readonly property int transferWidth: Math.ceil(Math.max(download.labelWidth, upload.labelWidth) + gap)
    readonly property int diskWidth: Math.ceil(Math.max(reads.labelWidth, writes.labelWidth) + Style.space(96))
    readonly property int rateWidth: Style.space(92)
    readonly property int rateEdge: Math.min(body.width - Style.space(84),
        Math.max(body.width * 0.64, transferWidth + rateWidth))
    readonly property int rowHeight: Math.min(Style.space(K1.buttonHeight), Math.max(Style.font.body + 2,
        Math.floor(((screen?.height ?? 400) - offset - Style.space(24)) / 11)))
    readonly property real center: sourceItem.mapToItem(null, sourceItem.width / 2, 0).x
    screen: bar?.screen ?? null
    visible: !!bar && !!sourceItem.tooltip && !sourceItem.tooltip.locked
    anchors { left: true; top: preview.topBar; bottom: !preview.topBar }
    margins.left: Math.max(0, Math.min(Math.round(center - implicitWidth / 2),
        (screen?.width ?? 0) - implicitWidth - Style.space(4)))
    margins.top: topBar ? offset : 0
    margins.bottom: topBar ? 0 : offset
    implicitWidth: Math.min((screen?.width ?? 360) - Style.space(8), Style.space(480),
        Math.max(Style.space(352), usageWidth + Style.space(268), transferWidth + Style.space(192),
            diskWidth * 2 + 2, Math.ceil(hint.implicitWidth) + 2))
    implicitHeight: body.height + 2
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.namespace: "luna-window-tip"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
    mask: Region {}
    color: K1.blue

    function t(id) {
        return sourceItem.strings.t("resource." + id)
    }

    function value(id) {
        return Stats.format(id, reading, sourceItem.options, I18n)
    }

    component Heading: Rectangle {
        required property string caption
        property string detail: ""
        property string alert: ""
        width: body.width
        height: preview.rowHeight
        color: K1.active
        ResourceLabel {
            id: heading
            leftPadding: preview.gap
            width: Math.min(implicitWidth, parent.width * 0.56)
            height: parent.height
            font.bold: true
            color: K1.activeText
            text: parent.caption
        }
        ResourceLabel {
            anchors { left: heading.right; right: parent.right }
            rightPadding: preview.gap
            height: parent.height
            horizontalAlignment: Text.AlignRight
            color: parent.alert || K1.railText
            text: parent.detail
        }
    }

    component Usage: Item {
        id: usage
        required property string metric
        required property string caption
        property string secondaryMetric: ""
        readonly property real labelWidth: label.implicitWidth
        readonly property var percent: preview.reading[metric]
        readonly property string alert: Stats.loadColor(metric, percent)
        width: body.width
        height: preview.rowHeight
        ResourceLabel {
            id: label
            x: preview.gap
            width: track.x - x - Style.space(4)
            height: parent.height
            text: parent.caption
        }
        Rectangle {
            id: track
            x: Math.min(parent.width * 0.36, Math.max(Math.round(parent.width * 0.22), preview.usageWidth))
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(0, Math.min(Math.round(parent.width * 0.2), parent.width - x - Style.space(182)))
            height: Style.space(9)
            color: K1.mist
            Rectangle {
                width: Math.round(parent.width * Math.min(100, usage.percent ?? 0) / 100)
                height: parent.height
                color: usage.alert || K1.accent
            }
        }
        ResourceLabel {
            id: amount
            anchors.left: track.right
            width: Style.space(50)
            height: parent.height
            text: parent.percent == null ? "--" : I18n.formatNumber(parent.percent) + "%"
            horizontalAlignment: Text.AlignRight
            font.bold: true
            color: parent.alert || K1.text
        }
        ResourceLabel {
            anchors { left: amount.right; right: parent.right }
            leftPadding: Style.space(K1.tight)
            rightPadding: preview.gap
            height: parent.height
            horizontalAlignment: Text.AlignRight
            color: Stats.loadColor(parent.secondaryMetric, preview.reading[parent.secondaryMetric]) || K1.muted
            text: parent.secondaryMetric ? (preview.reading[parent.secondaryMetric] == null ? "" : preview.value(parent.secondaryMetric))
                : Stats.size(preview.reading[parent.metric + "Used"], I18n) + " / "
                    + Stats.size(preview.reading[parent.metric + "Total"], I18n)
        }
    }

    component Transfer: Item {
        required property string metric
        required property string total
        readonly property real labelWidth: label.implicitWidth
        width: body.width
        height: preview.rowHeight
        ResourceLabel {
            id: label
            leftPadding: preview.gap
            width: rate.x
            height: parent.height
            text: (parent.metric === "download" ? "↓  " : "↑  ") + preview.t(parent.metric)
        }
        ResourceLabel {
            id: rate
            x: preview.rateEdge - width
            width: preview.rateWidth
            height: parent.height
            font.bold: true
            horizontalAlignment: Text.AlignRight
            text: preview.value(parent.metric)
        }
        ResourceLabel {
            width: parent.width - preview.rateEdge
            height: parent.height
            anchors.right: parent.right
            rightPadding: preview.gap
            horizontalAlignment: Text.AlignRight
            color: K1.muted
            text: Stats.size(preview.reading[parent.total], I18n)
        }
    }

    component DiskRate: Item {
        id: rate
        required property string metric
        readonly property real labelWidth: label.implicitWidth
        width: body.width / 2
        height: preview.rowHeight
        ResourceLabel {
            id: label
            width: Math.min(implicitWidth, Math.max(0, rate.width - amount.width - preview.gap * 1.5))
            x: Math.round((rate.width - width - amount.width - preview.gap / 2) / 2)
            height: parent.height
            text: preview.t(rate.metric)
        }
        ResourceLabel {
            id: amount
            x: label.x + label.width + preview.gap / 2
            height: parent.height
            text: preview.value(rate.metric)
        }
    }

    Rectangle { anchors.fill: parent; anchors.margins: 1; color: K1.paper }
    Column {
        id: body
        Accessible.role: Accessible.ToolTip
        Accessible.name: preview.t("title")
        Accessible.description: preview.sourceItem.summary
        x: 1
        y: 1
        width: parent.width - 2
        Heading { caption: preview.t("activity") }
        Usage { metric: "cpu"; caption: "CPU"; secondaryMetric: "temperature" }
        Usage { id: memory; metric: "memory"; caption: preview.t("memory"); visible: !!preview.reading.memoryTotal }
        Usage { id: swap; metric: "swap"; caption: preview.t("swap"); visible: !!preview.reading.swapTotal }
        Usage {
            metric: "gpu"
            caption: "GPU"
            secondaryMetric: preview.reading.gpuTemperature != null ? "gpuTemperature" : "frequency"
            visible: preview.reading.gpu != null || preview.reading[secondaryMetric] != null
        }
        Heading { caption: preview.t("network"); detail: preview.sourceItem.linkName }
        Item {
            width: body.width
            height: Style.space(19)
            visible: preview.reading.sent != null
            ResourceLabel {
                width: preview.rateEdge
                height: parent.height
                horizontalAlignment: Text.AlignRight
                color: K1.muted
                text: preview.t("now")
            }
            ResourceLabel {
                anchors.right: parent.right
                rightPadding: preview.gap
                height: parent.height
                color: K1.muted
                text: preview.t("total")
            }
        }
        Transfer { id: download; metric: "download"; total: "received"; visible: preview.reading.sent != null }
        Transfer { id: upload; metric: "upload"; total: "sent"; visible: preview.reading.sent != null }
        Heading {
            visible: preview.reading.disk != null
            caption: preview.t("drives")
            detail: preview.t("disk") + "   " + preview.value("disk")
            alert: Stats.loadColor("disk", preview.reading.disk)
        }
        Row {
            visible: preview.reading.disk != null
            width: body.width
            DiskRate { id: reads; metric: "read" }
            DiskRate { id: writes; metric: "write" }
        }
        Rectangle {
            width: body.width
            visible: !!preview.sourceItem.openHint
            height: preview.rowHeight + Style.space(2)
            color: K1.tooltip
            ResourceLabel {
                id: hint
                anchors.fill: parent
                leftPadding: preview.gap
                rightPadding: preview.gap
                text: preview.sourceItem.openHint
                color: K1.railText
            }
        }
    }
}
