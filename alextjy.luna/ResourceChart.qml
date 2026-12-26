pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "ResourceStats.js" as Stats
import "../k1/qml/Tokens.js" as K1

Rectangle {
    id: chart
    required property var viewer
    required property string metric
    required property color ink
    property string second: ""
    property color secondInk: K1.warning
    property var samples: viewer.samples
    readonly property bool compact: height < Style.space(90)
    readonly property var values: Stats.series(metric, samples, viewer.adapter)
    readonly property var other: second ? Stats.series(second, samples, viewer.adapter) : []
    readonly property real peak: Math.max(Stats.percentage(metric) || metric === "temperature" ? 100 : 1,
        ...values.filter(Number.isFinite), ...other.filter(Number.isFinite))
    readonly property real end: samples.length ? samples[samples.length - 1].time : 0
    readonly property real span: viewer.minutes * 60000
    readonly property int hoverIndex: {
        if (!mouse.containsMouse || !samples.length || width <= 4) return -1
        const fraction = Math.max(0, Math.min(1, (mouse.mouseX - 2) / (width - 4)))
        return Stats.sampleAt(samples, end - (1 - fraction) * span, viewer.interval)
    }
    function xAt(i) {
        return 2 + (width - 4) * (1 - (end - samples[i].time) / span)
    }

    color: K1.railStart
    border.color: K1.line
    onValuesChanged: plot.requestPaint()
    onOtherChanged: plot.requestPaint()
    onSpanChanged: plot.requestPaint()
    onInkChanged: plot.requestPaint()

    Canvas {
        id: plot
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.fillStyle = K1.rule
            const columns = chart.compact ? 8 : 20
            const rows = chart.compact ? 3 : 6
            for (let x = 1; x < columns; ++x) ctx.fillRect(Math.round(width * x / columns), 1, 1, height - 2)
            for (let y = 1; y < rows; ++y) ctx.fillRect(1, Math.round(height * y / rows), width - 2, 1)

            function draw(points, ink, shade) {
                ctx.lineWidth = chart.compact ? 1.6 : 2
                ctx.strokeStyle = ink
                ctx.fillStyle = ink
                let start = -1
                let x, y
                for (let i = 0; i <= points.length; ++i) {
                    const valid = Number.isFinite(points[i])
                    if (start >= 0 && (!valid || chart.samples[i].time - chart.samples[i-1].time > chart.viewer.interval * 2.5)) {
                        ctx.stroke()
                        if (shade) {
                            ctx.lineTo(x, height - 1)
                            ctx.lineTo(start, height - 1)
                            ctx.closePath()
                            ctx.globalAlpha = 0.18
                            ctx.fill()
                            ctx.globalAlpha = 1
                        }
                        ctx.fillRect(x - 1.5, y - 1.5, 3, 3)
                        start = -1
                    }
                    if (!valid) continue
                    x = chart.xAt(i)
                    y = height - 3 - points[i] / chart.peak * (height - 6)
                    if (start < 0) {
                        ctx.beginPath()
                        start = x
                        ctx.moveTo(x, y)
                    } else ctx.lineTo(x, y)
                }
            }
            draw(chart.values, chart.ink, true)
            draw(chart.other, chart.secondInk, false)
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        hoverEnabled: true
    }
    Rectangle {
        visible: chart.hoverIndex >= 0
        x: chart.hoverIndex >= 0 && chart.samples[chart.hoverIndex] ? chart.xAt(chart.hoverIndex) : 0
        y: 1
        width: 1
        height: parent.height - 2
        color: K1.field
        Rectangle {
            readonly property int inset: Style.space(K1.tight)
            x: Math.max(-parent.x, Math.min(chart.width - width - parent.x,
                parent.x + width + inset > chart.width ? -width - inset : inset))
            y: Math.min(inset, chart.height - height - 2)
            color: K1.tooltip
            border.color: K1.text
            width: Math.min(chart.width, hint.implicitWidth + 2 * inset)
            height: hint.implicitHeight + 2 * inset
            ResourceLabel {
                id: hint
                Accessible.role: Accessible.ToolTip
                Accessible.name: text
                anchors.centerIn: parent
                width: Math.max(0, parent.width - 2 * parent.inset)
                font.pixelSize: Style.font.bodySmall
                lineHeight: 1.15
                text: {
                    const i = chart.hoverIndex
                    const sample = chart.samples[i]
                    if (!sample) return ""
                    const label = id => chart.viewer.metricName(id) + "   " + chart.viewer.value(id, sample)
                    const offset = "−" + Stats.duration(Math.round((chart.end - sample.time) / 1000)).slice(3)
                    return (chart.second ? offset + "\n" : offset + "    ")
                        + label(chart.metric) + (chart.second ? "\n" + label(chart.second) : "")
                }
            }
        }
    }
}
