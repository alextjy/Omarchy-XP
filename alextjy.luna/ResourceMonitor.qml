pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons
import "ResourceStats.js" as Stats
import "ApplicationSearch.js" as Applications
import "../k1/qml/Tokens.js" as K1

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
    readonly property bool previewVisible: preview.active
    readonly property string adapter: preferences.resourceAdapter
    readonly property string linkName: !adapter ? strings.t("resource.offline") : reading.links?.[adapter]
        ? adapter : strings.t("resource.unavailable").arg(adapter)
    readonly property string openHint: !options.app ? "" : strings.t("resource.openHint").arg(
        options.app === "viewer" ? strings.t("resource.viewer") : options.app === "btop" ? "btop++"
            : Applications.displayName(DesktopEntries.byId(options.app.slice(4)), strings) ?? options.app.slice(4))
    readonly property string summary: details()
    readonly property int gap: Style.space(K1.tight)
    readonly property var columns: Stats.columns(options, availableWidth - gap * 2, gap,
        (text, arrow) => Math.ceil((arrow ? arrows : metrics).advanceWidth(text)), strings)
    implicitWidth: columns.length ? strip.implicitWidth + gap * 2 : 0
    implicitHeight: Style.bar.sizeHorizontal
    Accessible.ignored: !tooltip
    Accessible.role: Accessible.Button
    Accessible.name: strings.t("resource.title")
    Accessible.description: summary
    Accessible.onPressAction: if (visible && enabled && tooltip && !tooltip.locked) {
        if (options.app) launch()
        else openMenu(width / 2)
    }
    activeFocusOnTab: !!tooltip
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
            openMenu(width / 2)
        } else if (options.app && [Qt.Key_Enter, Qt.Key_Return, Qt.Key_Space].includes(event.key)) {
            if (!event.isAutoRepeat) launch()
        } else return
        event.accepted = true
    }
    onVisibleChanged: if (!visible) hidePreview()
    onOptionsChanged: if (!options.tooltip) hidePreview()

    function hidePreview() {
        delay.stop()
        preview.active = false
    }

    function launch() {
        hidePreview()
        activated()
    }

    function openMenu(x) {
        hidePreview()
        contextRequested(mapToItem(null, x, 0).x)
    }

    function details() {
        const lines = []
        const number = id => Stats.format(id, reading, options, I18n)
        const size = key => Stats.size(reading[key], I18n)
        lines.push(linkName + "    " + strings.t("resource.upload") + " " + number("upload")
            + "    " + strings.t("resource.download") + " " + number("download"))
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
        if (reading.gpu != null || reading.gpuTemperature != null || reading.frequency != null) {
            const gpu = ["GPU  " + number("gpu")]
            if (reading.gpuTemperature != null) gpu.push(number("gpuTemperature"))
            else if (reading.frequency != null) gpu.push(number("frequency"))
            lines.push(gpu.join("    "))
        }
        if (tooltip && openHint) lines.push(openHint)
        return lines.join("\n")
    }

    FontMetrics {
        id: metrics
        font.family: K1.mono
        font.pixelSize: Style.font.caption
        font.features: { "tnum": 1 }
    }
    FontMetrics {
        id: arrows
        font.family: K1.mono
        font.pixelSize: Style.space(K1.small)
        font.bold: true
    }
    component Ink: Text {
        Accessible.ignored: true
        textFormat: Text.PlainText
        font: metrics.font
        color: K1.paper
        style: Text.Raised
        styleColor: K1.selectedText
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
            context.strokeStyle = K1.signal
            context.fillStyle = Qt.alpha(K1.lockBlue, 0.47)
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
        anchors.topMargin: Style.space(K1.tight)
        anchors.bottomMargin: Style.space(1)
        color: mouse.pressed ? Qt.alpha(K1.lockBlue, 0.33) : mouse.containsMouse ? Qt.alpha(K1.paper, 0.14) : "transparent"
    }
    Row {
        id: strip
        Accessible.ignored: !!monitor.tooltip
        Accessible.role: Accessible.StaticText
        Accessible.name: monitor.strings.t("resource.title")
        Accessible.description: monitor.summary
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
                            color: Qt.alpha(K1.lockBlue, 0.47)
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
                            readonly property string alert: Stats.loadColor(cell.metric, monitor.reading[cell.metric])
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: cell.stacked ? parent.height / 2 : parent.height
                            text: Stats.format(cell.metric, monitor.reading, monitor.options, I18n)
                            color: alert === Stats.red ? K1.alertText : alert ? K1.warningText : K1.paper
                            styleColor: alert ? K1.warmInk : K1.selectedText
                            horizontalAlignment: cell.stacked ? Text.AlignHCenter : Text.AlignRight
                        }
                    }
                }
            }
        }
    }
    Timer {
        id: delay
        interval: 500
        onTriggered: if (monitor.visible && mouse.containsMouse && !mouse.pressed
            && monitor.options.tooltip && monitor.tooltip && !monitor.tooltip.locked) preview.active = true
    }
    LunaFocus {
        anchors.fill: parent
        anchors.margins: Style.space(2)
        ink: K1.paper
        visible: monitor.activeFocus
    }
    Loader {
        id: preview
        active: false
        sourceComponent: ResourcePreview { sourceItem: monitor }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: !!monitor.tooltip
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        onEntered: if (!pressed && monitor.options.tooltip) {
            monitor.tooltip.dismiss()
            delay.restart()
        }
        onExited: monitor.hidePreview()
        onPressed: monitor.hidePreview()
        onClicked: event => {
            if (event.button === Qt.RightButton) monitor.openMenu(event.x)
            else if (monitor.options.app) monitor.launch()
        }
        // The first release already launched the app. Consume the second.
        onDoubleClicked: event => event.accepted = true
    }
}
