pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "ResourceStats.js" as Stats

Rectangle {
    id: chart
    required property var viewer
    required property string metric
    required property color ink
    property string second: ""
    property color secondInk: "#95501b"
    property var samples: viewer.samples
    property bool interactive: false
    readonly property var values: Stats.series(metric, samples, viewer.adapter)
    readonly property var other: second ? Stats.series(second, samples, viewer.adapter) : []
    readonly property real peak: Math.max(Stats.percentage(metric) || metric === "temperature" ? 100 : 1,
        ...values.filter(Number.isFinite), ...other.filter(Number.isFinite))
    readonly property real end: samples.length ? samples[samples.length - 1].time : 0
    readonly property real span: viewer.minutes * 60000
    readonly property int hoverIndex: {
        if (!mouse.containsMouse || !samples.length) return -1
        const time = end - (1 - mouse.mouseX / width) * span
        if (time < samples[0].time - viewer.interval / 2) return -1
        let i = samples.length - 1
        while (i > 0 && time < (samples[i].time + samples[i - 1].time) / 2) --i
        return i
    }
    function xAt(i) {
        return 2 + (width - 4) * (1 - (end - samples[i].time) / span)
    }

    color: "#f9fcff"
    border.color: "#b4c7dc"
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
            ctx.fillStyle = "#e1ebf4"
            const columns = chart.interactive ? 24 : 12
            const rows = chart.interactive ? 8 : 4
            for (let x = 1; x < columns; ++x) ctx.fillRect(Math.round(width * x / columns), 1, 1, height - 2)
            for (let y = 1; y < rows; ++y) ctx.fillRect(1, Math.round(height * y / rows), width - 2, 1)

            function draw(points, ink, shade) {
                ctx.lineWidth = chart.interactive ? 2 : 1.6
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
        enabled: chart.interactive
        acceptedButtons: Qt.NoButton
        hoverEnabled: true
    }
    Rectangle {
        visible: chart.hoverIndex >= 0
        x: visible ? chart.xAt(chart.hoverIndex) : 0
        y: 1
        width: 1
        height: parent.height - 2
        color: "#708cae"
        Rectangle {
            x: parent.x + width + 6 > chart.width ? -width - 5 : 5
            y: Style.space(4)
            color: "#ffffe1"
            border.color: "#111111"
            width: hint.implicitWidth + Style.space(12)
            height: hint.implicitHeight + Style.space(6)
            Text {
                id: hint
                anchors.centerIn: parent
                font.family: Style.font.family
                font.pixelSize: Style.font.body
                text: {
                    const i = chart.hoverIndex
                    if (i < 0) return ""
                    const sample = chart.samples[i]
                    const label = id => chart.viewer.metricName(id) + "   " + chart.viewer.value(id, sample)
                    return "−" + Stats.duration(Math.round((chart.end - sample.time) / 1000)).slice(3)
                        + "\n" + label(chart.metric) + (chart.second ? "\n" + label(chart.second) : "")
                }
            }
        }
    }
}
