pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons
import "ResourceStats.js" as Stats
import "ApplicationSearch.js" as Applications

Item {
    id: monitor
    required property var preferences
    required property var strings
    required property real availableWidth
    property TipWindow tooltip: null
    signal contextRequested(real position)
    signal activated()

    readonly property var options: preferences.resourceOptions
    readonly property var reading: preferences.resourceData
    readonly property string summary: details()
    readonly property int gap: Style.space(5)
    readonly property var columns: Stats.columns(options, availableWidth - gap * 2, gap,
        (text, arrow) => Math.ceil((arrow ? arrows : metrics).advanceWidth(text)), strings)
    implicitWidth: columns.length ? strip.implicitWidth + gap * 2 : 0
    implicitHeight: Style.bar.sizeHorizontal
    Accessible.role: Accessible.Button
    Accessible.name: strings.t("resource.title")
    Accessible.description: summary
    Accessible.onPressAction: activated()
    onVisibleChanged: if (!visible) tooltip?.dismiss(monitor)
    onOptionsChanged: if (!options.tooltip) tooltip?.dismiss(monitor)
    Component.onDestruction: tooltip?.dismiss(monitor)

    function details() {
        const lines = []
        const number = id => Stats.format(id, reading, options, I18n)
        const size = key => Stats.size(reading[key], I18n)
        const adapter = preferences.resourceAdapter
        const link = !adapter ? strings.t("resource.offline") : reading.links?.[adapter]
            ? adapter : strings.t("resource.unavailable").arg(adapter)
        lines.push(link + "    ↑ " + number("upload") + "    ↓ " + number("download"))
        if (reading.sent !== undefined)
            lines.push(strings.t("resource.totals").arg(size("sent")).arg(size("received")))
        const cpu = ["CPU  " + number("cpu")]
        if (reading.temperature != null) cpu.push(number("temperature"))
        lines.push(cpu.join("    "))
        for (const id of ["memory", "swap"]) {
            if (!reading[id + "Total"]) continue
            lines.push(strings.t("resource." + id) + "    " + size(id + "Used") + " / " + size(id + "Total")
                + "    " + I18n.formatNumber(reading[id]) + "%")
        }
        if (reading.disk != null)
            lines.push(strings.t("resource.io").arg(number("read")).arg(number("write")).arg(number("disk")))
        if (reading.gpu != null || reading.gpuTemperature != null)
            lines.push("GPU    " + number("gpu") + "    " + number("gpuTemperature"))
        if (options.app)
            lines.push(strings.t("resource.openHint").arg(options.app === "viewer" ? strings.t("resource.viewer")
                : options.app === "btop" ? "btop++"
                : Applications.displayName(DesktopEntries.byId(options.app.slice(4)), strings) ?? options.app.slice(4)))
        return lines.join("\n")
    }

    FontMetrics {
        id: metrics
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        font.features: { "tnum": 1 }
    }
    FontMetrics {
        id: arrows
        font.family: "DejaVu Sans"
        font.pixelSize: Style.space(14)
        font.bold: true
    }
    component Ink: Text {
        textFormat: Text.PlainText
        font: metrics.font
        color: "white"
        style: Text.Raised
        styleColor: "#173f95"
        verticalAlignment: Text.AlignVCenter
    }
    component Plot: Canvas {
        required property string metric
        readonly property var points: Stats.series(metric, monitor.reading.history ?? [],
            monitor.preferences.resourceAdapter, monitor.options.memory)
        onPointsChanged: requestPaint()
        onPaint: {
            const context = getContext("2d")
            context.reset()
            // Rates use the visible peak. Percentage and temperature scales start at 100.
            const rate = ["upload", "download", "read", "write"].includes(metric)
            const peak = Math.max(rate ? 1 : 100, ...points.filter(Number.isFinite))
            const step = width / Stats.historyLength
            context.strokeStyle = "#91e3ff"
            context.fillStyle = "#77003183"
            context.beginPath()
            let connected = false
            for (let i = 0; i < points.length; ++i) {
                if (!Number.isFinite(points[i])) {
                    connected = false
                    continue
                }
                const x = width - (points.length - i) * step
                const y = height - 1 - (height - 2) * points[i] / peak
                context.fillRect(Math.round(x), y, Math.round(x + step) - Math.round(x), height - y)
                if (connected) context.lineTo(x, y)
                else context.moveTo(x, y)
                connected = true
            }
            context.stroke()
        }
    }
    Rectangle {
        anchors.fill: parent
        anchors.topMargin: Style.space(3)
        anchors.bottomMargin: Style.space(1)
        color: mouse.pressed ? "#5500247b" : mouse.containsMouse ? "#24ffffff" : "transparent"
    }
    Row {
        id: strip
        anchors.centerIn: parent
        anchors.verticalCenterOffset: Style.space(1)
        height: Math.min(monitor.height, Style.space(30))
        spacing: monitor.gap * 2
        Repeater {
            model: monitor.columns
            delegate: Column {
                id: column
                required property var modelData
                width: modelData.width
                Repeater {
                    model: column.modelData.cells
                    delegate: Item {
                        id: cell
                        required property var modelData
                        readonly property bool stacked: column.modelData.stacked
                        readonly property string metric: modelData.id
                        width: column.width
                        height: strip.height / column.modelData.cells.length
                        Rectangle {
                            visible: monitor.options.graph === "bars" && Stats.percentage(cell.metric)
                            width: visible ? Math.round(parent.width
                                * (Stats.graphValue(cell.metric, monitor.reading, monitor.options.memory) ?? 0) / 100) : 0
                            height: parent.height
                            color: "#77003289"
                        }
                        Loader {
                            active: monitor.options.graph === "plot"
                            anchors.fill: parent
                            sourceComponent: Plot { metric: cell.metric }
                        }
                        Ink {
                            width: parent.width
                            height: cell.stacked ? parent.height / 2 : parent.height
                            text: cell.modelData.title
                            font: cell.modelData.arrow ? arrows.font : metrics.font
                            horizontalAlignment: cell.stacked ? Text.AlignHCenter : Text.AlignLeft
                        }
                        Ink {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: cell.stacked ? parent.height / 2 : parent.height
                            text: Stats.format(cell.metric, monitor.reading, monitor.options, I18n)
                            horizontalAlignment: cell.stacked ? Text.AlignHCenter : Text.AlignRight
                        }
                    }
                }
            }
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: !!monitor.tooltip
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        onEntered: if (!pressed && monitor.options.tooltip)
            monitor.tooltip.showButton(monitor, () => monitor.summary)
        onExited: monitor.tooltip?.dismiss(monitor)
        onPressed: monitor.tooltip.dismiss(monitor)
        onClicked: event => {
            if (event.button === Qt.RightButton) monitor.contextRequested(mapToItem(null, event.x, 0).x)
        }
        onDoubleClicked: event => {
            if (event.button === Qt.LeftButton) monitor.activated()
        }
    }
}
