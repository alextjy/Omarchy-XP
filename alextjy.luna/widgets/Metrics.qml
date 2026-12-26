pragma ComponentBehavior: Bound
import QtQuick
import "../ResourceStats.js" as Stats
import "../../k1/qml/Tokens.js" as K1

Column {
    id: monitor
    required property var api
    Repeater {
        model: monitor.api.spec.items
        delegate: Item {
            id: row
            required property var modelData
            readonly property var api: monitor.api
            readonly property string metric: modelData.source.slice(7)
            readonly property real value: api.reading[metric] ?? NaN
            readonly property bool percent: Stats.percentage(metric)
            readonly property color ink: value >= 90 && percent ? K1.danger
                : metric === "memory" ? K1.memory : K1.blue
            width: monitor.width
            height: monitor.height / monitor.api.spec.items.length
            WidgetText {
                api: row.api
                width: parent.width * .55
                height: Math.min(api.dp(K1.pad), row.height)
                horizontalAlignment: Text.AlignLeft
                text: api.t("resource." + row.metric)
                font.bold: true
            }
            WidgetText {
                api: row.api
                width: parent.width * .45
                anchors.right: parent.right
                height: Math.min(api.dp(K1.pad), row.height)
                horizontalAlignment: Text.AlignRight
                font.family: api.monoFamily
                text: Stats.format(row.metric, api.reading, {memory: "percent", unit: "byte"},
                    {formatNumber: (n, digits = 0) => n.toLocaleString(api.locale, "f", digits)})
                font.bold: true
            }
            Rectangle {
                visible: row.height >= row.api.dp(32) && row.modelData.display !== "value"
                y: row.api.dp(K1.pad)
                width: parent.width
                height: Math.max(1, row.height - y - row.api.dp(K1.tight))
                border.color: K1.railBorder
                color: K1.rule
                radius: 2
                Rectangle {
                    x: 2
                    y: 2
                    height: Math.max(0, parent.height - 4)
                    visible: row.modelData.display === "progress-bar"
                    width: Math.max(0, parent.width - 4) * Math.min(1, Math.max(0, row.value || 0) / 100)
                    color: row.ink
                    radius: 1
                }
                Canvas {
                    anchors.fill: parent
                    anchors.margins: 2
                    visible: row.modelData.display === "line-chart"
                    readonly property var values: (row.api.reading.history ?? []).map(s => s[row.metric] ?? 0)
                    onValuesChanged: if (visible) requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        if (!values.length) return
                        const top = row.percent ? 100 : Math.max(1, ...values)
                        ctx.strokeStyle = row.ink
                        ctx.lineWidth = 2
                        ctx.beginPath()
                        values.forEach((v, i) => {
                            const x = i * width / Math.max(1, values.length - 1)
                            const y = Math.max(1, (1 - v / top) * (height - 1))
                            if (i) ctx.lineTo(x, y)
                            else ctx.moveTo(x, y)
                        })
                        ctx.stroke()
                    }
                }
            }
        }
    }
    TapHandler {
        enabled: !!monitor.api.spec.onClick
        onTapped: monitor.api.action(monitor.api.spec.onClick)
    }
}
