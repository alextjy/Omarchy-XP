pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "ResourceStats.js" as Stats
import "../k1/qml/Tokens.js" as K1

Column {
    id: dashboard
    required property var monitor
    required property int availableHeight
    readonly property string page: monitor.page
    readonly property bool overview: page === "overview"
    readonly property var sample: monitor.reading
    readonly property var details: monitor.details
    readonly property int gap: Style.space(K1.gap)
    readonly property var coreNames: Object.keys(details.cores ?? {})
    spacing: gap

    function size(value) {
        return Stats.size(value, I18n)
    }

    function capacity(used, total) {
        return total && Number.isFinite(used) ? size(used) + " / " + size(total) : "--"
    }

    function facts(id) {
        const t = monitor.t
        const value = key => monitor.value(key)
        const battery = details.batteries?.[0]
        const card = details.cards?.find(device => device.gpu === sample.gpu) ?? details.cards?.[0]
        switch (id) {
        case "cpu":
            return [[t("userTime"), value("user")], [t("systemTime"), value("system")]]
        case "memory":
            return [[t("used"), size(sample.memoryUsed)], [t("available"), size(sample.memoryTotal - sample.memoryUsed)]]
        case "disk":
            return [[t("read"), value("read")], [t("write"), value("write")]]
        case "network":
            return [[t("upload"), "↑ " + value("upload")], [t("received"), size(sample.links?.[monitor.adapter]?.received)]]
        case "gpu":
            return [[t("vram"), capacity(card?.vram, card?.vramTotal)], [t("frequency"), monitor.value("frequency", card)]]
        case "power": return [[t("battery"), batteryState(battery?.status)], [t("flow"), watts(battery?.watts)]]
        default: return []
        }
    }

    function context(id) {
        switch (id) {
        case "cpu": return sample.temperature == null ? monitor.countText("logical", coreNames.length) : monitor.value("temperature")
        case "memory": return monitor.t("capacity") + "  " + size(sample.memoryTotal)
        case "disk": return monitor.t("disk")
        case "network": return monitor.adapter || monitor.t("offline")
        case "gpu": return sample.gpuTemperature == null ? details.cards?.[0]?.driver ?? "" : monitor.value("gpuTemperature")
        case "power": return sample.battery == null ? "CPU" : details.batteries?.[0]?.name ?? ""
        default: return ""
        }
    }

    function watts(value) {
        return Number.isFinite(value) ? I18n.formatNumber(value, 1) + " W" : "--"
    }

    function batteryState(status) {
        return monitor.t(({Charging: "charging", Discharging: "discharging", Full: "full",
            "Not charging": "idle"})[status] ?? "battery")
    }

    Grid {
        id: grid
        width: parent.width
        columns: dashboard.overview ? (width >= Style.space(1000) ? 3 : width >= Style.space(420) ? 2 : 1) : 1
        spacing: dashboard.gap
        Repeater {
            model: dashboard.overview ? dashboard.monitor.hardware : dashboard.monitor.inspecting ? [] : [dashboard.page]
            delegate: AbstractButton {
                id: card
                required property string modelData
                readonly property var host: dashboard.monitor
                readonly property bool small: dashboard.overview
                readonly property string metric: host.metrics[modelData] ?? ""
                readonly property color ink: host.inks[modelData] ?? K1.cpu
                readonly property int pad: Style.space(K1.inset)
                readonly property string alert: Stats.loadColor(metric, dashboard.sample[metric])
                readonly property string sensor: modelData === "gpu" ? "gpuTemperature" : modelData === "cpu" ? "temperature" : ""
                readonly property var facts: {
                    // Some drivers expose only a clock. Show its trend in
                    // place of a second clock reading and unavailable VRAM.
                    if (small && metric !== "frequency" && !(modelData === "power" && metric === "temperature"))
                        return dashboard.facts(modelData)
                    const series = metric === chart.metric ? chart.values : Stats.series(metric, host.samples, host.adapter)
                    const stats = Stats.summary(series)
                    const format = number => Stats.format(metric, {[metric]: Math.round(number)},
                        {unit: host.options.unit, memory: "percent"}, I18n)
                    return [[host.t("average"), format(stats.average)], [host.t("peak"), format(stats.peak)]]
                }
                width: Math.floor((grid.width - grid.spacing * (grid.columns - 1)) / grid.columns)
                height: small ? Style.space(172) : Math.min(Style.space(264), Math.max(Style.space(212), dashboard.availableHeight))
                focusPolicy: small ? Qt.StrongFocus : Qt.NoFocus
                hoverEnabled: small
                text: heading.text + "  " + current.text
                Accessible.role: small ? Accessible.Button : Accessible.Graphic
                Accessible.name: text
                Accessible.description: [
                    small ? contextLabel.text : host.countText("minutes", host.minutes),
                    ...facts.map(pair => pair.join(" ")),
                    legend.visible ? host.metricName(chart.metric) + " / " + host.metricName(chart.second) : "",
                    chartMessage.visible ? chartMessage.text : ""
                ].filter(Boolean).join(", ")
                onClicked: if (small) host.navigate(modelData)
                background: Rectangle {
                    border.color: card.hovered || card.visualFocus ? K1.accent : "transparent"
                    color: card.small && card.down ? K1.mark : card.hovered ? K1.hover : K1.paper
                    radius: Style.space(K1.radius)
                }
                contentItem: Item {
                    Image {
                        id: metricIcon
                        x: card.pad
                        anchors.verticalCenter: heading.verticalCenter
                        width: Style.space(20)
                        height: width
                        mipmap: true
                        source: card.host.artwork[card.modelData]
                    }
                    ResourceLabel {
                        id: heading
                        x: metricIcon.x + metricIcon.width + Style.space(K1.gap)
                        y: Style.space(K1.gap)
                        width: Math.max(0, parent.width - x - card.pad - (card.small ? current.width + Style.space(8)
                            : legend.visible ? legend.width + x : 0))
                        color: card.ink
                        font.bold: true
                        font.pixelSize: Style.font.subtitle
                        text: card.small || card.modelData === "network" ? card.host.pageName(card.modelData)
                            : card.host.metricName(card.metric)
                    }
                    ResourceLabel {
                        id: contextLabel
                        visible: card.small
                        anchors { left: chart.left; right: chart.right; top: chart.bottom; topMargin: Style.space(K1.tight) }
                        font.pixelSize: Style.font.caption
                        color: Stats.loadColor(card.sensor, dashboard.sample[card.sensor]) || K1.muted
                        text: dashboard.context(card.modelData)
                    }
                    ResourceLabel {
                        id: current
                        x: card.small ? parent.width - width - card.pad : card.pad
                        y: card.small ? heading.y : Style.space(K1.section)
                        width: card.small ? Math.min(implicitWidth, parent.width * 0.50) : Math.round(parent.width * 0.4)
                        height: card.small ? heading.height : Style.space(32)
                        horizontalAlignment: card.small ? Text.AlignRight : Text.AlignLeft
                        color: card.alert || K1.ink
                        font.family: K1.mono
                        text: (card.modelData === "network" ? "↓ " : "") + card.host.value(card.metric)
                        font.pixelSize: card.small ? Style.font.body : Style.space(K1.figure)
                        font.bold: !card.small
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: card.small ? Style.font.caption : Style.font.title
                    }
                    Row {
                        id: factRow
                        x: card.small ? card.pad : current.x + current.width + card.pad
                        y: card.small ? contextLabel.y + contextLabel.height + Style.space(K1.tight) : current.y
                        width: Math.max(0, parent.width - x - card.pad)
                        spacing: card.pad
                        Repeater {
                            model: card.facts.length
                            delegate: Column {
                                id: fact
                                required property int index
                                readonly property var pair: card.facts[index]
                                width: Math.floor((factRow.width - factRow.spacing) / 2)
                                ResourceLabel {
                                    width: parent.width
                                    text: fact.pair?.[0] ?? ""
                                    color: K1.muted
                                    font.pixelSize: Style.font.caption
                                    height: Style.space(18)
                                }
                                ResourceLabel {
                                    width: parent.width
                                    text: fact.pair?.[1] ?? ""
                                    font.pixelSize: Style.font.bodySmall
                                    height: Style.space(20)
                                    fontSizeMode: Text.HorizontalFit
                                    minimumPixelSize: Style.font.bodySmall
                                }
                            }
                        }
                    }
                    Row {
                        id: legend
                        visible: !card.small && !!chart.second
                        anchors { right: parent.right; rightMargin: card.pad; top: parent.top; topMargin: card.pad }
                        spacing: card.pad
                        Repeater {
                            model: chart.second ? [chart.metric, chart.second] : []
                            delegate: ResourceLabel {
                                required property int index
                                required property string modelData
                                color: index ? chart.secondInk : card.ink
                                font.bold: true
                                text: "■ " + card.host.metricName(modelData)
                            }
                        }
                    }
                    ResourceChart {
                        id: chart
                        viewer: card.host
                        x: card.pad
                        y: card.small ? heading.y + heading.height + Style.space(K1.gap) : Style.space(72)
                        width: parent.width - 2 * x
                        height: parent.height - y - Style.space(card.small ? 68 : K1.pad)
                        metric: !card.small && card.modelData === "disk" ? "read" : card.metric
                        second: card.modelData === "network" ? "upload"
                            : !card.small && card.modelData === "disk" ? "write" : ""
                        ink: card.ink
                        secondInk: K1.blue
                        ResourceLabel {
                            id: chartMessage
                            anchors.centerIn: parent
                            visible: !chart.values.some(Number.isFinite)
                            text: card.host.t(card.host.reading.details ? "noData" : "waiting")
                            color: K1.muted
                        }
                    }
                    ResourceLabel {
                        visible: !card.small
                        anchors { top: chart.bottom; left: chart.left; topMargin: Style.space(K1.tight)}
                        color: K1.muted
                        text: "−" + card.host.countText("minutes", card.host.minutes)
                    }
                    ResourceLabel {
                        visible: !card.small
                        anchors { top: chart.bottom; right: chart.right; topMargin: Style.space(K1.tight)}
                        color: K1.muted
                        text: card.host.t("now")
                    }
                }
            }
        }
    }

    component SectionTitle: ResourceLabel {
        Accessible.role: Accessible.Heading
        Accessible.name: text
        width: parent.width
        font.bold: true
        color: K1.ink
        height: Style.space(23)
    }
    component Field: Item {
        required property string label
        required property string value
        property string alert: ""
        Accessible.role: Accessible.StaticText
        Accessible.name: label + "  " + value
        width: dashboard.width
        height: Style.space(25)
        ResourceLabel {
            width: parent.width * 0.48
            height: parent.height
            color: K1.muted
            text: parent.label
        }
        ResourceLabel {
            anchors.right: parent.right
            horizontalAlignment: Text.AlignRight
            width: parent.width * 0.52
            height: parent.height
            text: parent.value
            color: parent.alert || K1.text
            font.bold: !!parent.alert
        }
        Rectangle { width: parent.width; height: 1; anchors.bottom: parent.bottom; color: K1.rule }
    }

    Column {
        visible: dashboard.page === "cpu"
        width: parent.width
        SectionTitle { text: dashboard.details.processor || "CPU" }
        Field {
            label: dashboard.monitor.countText("logical", dashboard.coreNames.length)
            value: dashboard.monitor.t("temperature") + "  " + dashboard.monitor.value("temperature")
            alert: Stats.loadColor("temperature", dashboard.sample.temperature)
        }
        Field {
            visible: !!dashboard.details.load
            label: dashboard.monitor.t("load") + "  (" + [1, 5, 15].map(n => dashboard.monitor.countText("minutes", n)).join(" / ") + ")"
            value: (dashboard.details.load ?? []).map(n => I18n.formatNumber(n, 2)).join("   /   ")
        }
        Row {
            width: parent.width
            spacing: dashboard.gap * 2
            Field {
                width: (parent.width - parent.spacing) / 2
                label: dashboard.monitor.t("userTime")
                value: dashboard.monitor.value("user")
            }
            Field {
                width: (parent.width - parent.spacing) / 2
                label: dashboard.monitor.t("systemTime")
                value: dashboard.monitor.value("system")
            }
        }
        Grid {
            id: cores
            columns: Math.max(2, Math.floor(width / Style.space(165)))
            width: parent.width
            columnSpacing: dashboard.gap * 2
            topPadding: Style.space(K1.gap)
            Repeater {
                model: cores.visible ? dashboard.coreNames.length : 0
                delegate: Item {
                    id: core
                    required property int index
                    readonly property string key: dashboard.coreNames[index] ?? ""
                    readonly property var percent: dashboard.details.cores?.[key]
                    readonly property string alert: Stats.loadColor("cpu", percent)
                    Accessible.role: Accessible.StaticText
                    Accessible.name: key.toUpperCase() + "  " + coreValue.text
                    height: Style.space(23)
                    width: Math.floor((cores.width + cores.columnSpacing) / cores.columns - cores.columnSpacing)
                    ResourceLabel { text: core.key.toUpperCase(); height: parent.height }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        x: Style.space(56)
                        width: Math.max(0, parent.width - x - Style.space(40))
                        height: Style.space(10)
                        color: K1.mist
                        Rectangle {
                            width: Math.round(parent.width * (core.percent ?? 0) / 100)
                            height: parent.height
                            color: core.alert || K1.accent
                        }
                    }
                    ResourceLabel {
                        id: coreValue
                        anchors.right: parent.right
                        text: core.percent == null ? "--" : I18n.formatNumber(core.percent) + "%"
                        color: core.alert || K1.text
                        height: parent.height
                    }
                }
            }
        }
    }

    Column {
        width: parent.width
        visible: dashboard.page === "memory"
        Field {
            label: dashboard.monitor.t("used")
            value: dashboard.capacity(dashboard.sample.memoryUsed, dashboard.sample.memoryTotal)
            alert: Stats.loadColor("memory", dashboard.sample.memory)
        }
        Field {
            label: dashboard.monitor.t("available")
            value: dashboard.size(dashboard.sample.memoryTotal - dashboard.sample.memoryUsed)
        }
        Field { label: dashboard.monitor.t("cache"); value: dashboard.size(dashboard.sample.cache) }
        Field {
            label: dashboard.monitor.t("swap")
            value: dashboard.capacity(dashboard.sample.swapUsed, dashboard.sample.swapTotal)
            alert: Stats.loadColor("swap", dashboard.sample.swap)
        }
        Field { label: dashboard.monitor.t("pressure"); value: dashboard.monitor.value("pressure") }
    }

    Repeater {
        model: dashboard.page === "disk" ? dashboard.details.volumes?.length ?? 0 : 0
        delegate: Field {
            required property int index
            readonly property var volume: dashboard.details.volumes?.[index] ?? {}
            label: [volume.path, volume.device].join("    ")
            value: dashboard.monitor.t("free") + "   " + dashboard.capacity(volume.free, volume.total)
            alert: Stats.loadColor("disk", 100 * (1 - volume.free / volume.total))
        }
    }

    Repeater {
        model: dashboard.page === "disk" ? dashboard.details.drives?.length ?? 0 : 0
        delegate: Column {
            id: disk
            required property int index
            readonly property var drive: dashboard.details.drives?.[index] ?? {}
            width: dashboard.width
            SectionTitle { text: [parent.drive.name, parent.drive.model].join("    ") }
            Field { label: dashboard.monitor.t("capacity"); value: dashboard.size(parent.drive.capacity) }
            Field {
                label: dashboard.monitor.t("disk")
                value: dashboard.monitor.value("disk", parent.drive)
                alert: Stats.loadColor("disk", parent.drive.disk)
            }
            Repeater {
                model: ["read", "write"]
                delegate: Field {
                    required property string modelData
                    label: dashboard.monitor.t(modelData) + " / " + dashboard.monitor.t("total")
                    value: dashboard.monitor.value(modelData, disk.drive) + " / " + dashboard.size(disk.drive[modelData + "Bytes"])
                }
            }
        }
    }

    Column {
        width: parent.width
        visible: dashboard.page === "network"
        LunaButton {
            text: dashboard.sample.adapter ? dashboard.monitor.t("automatic").arg(dashboard.sample.adapter)
                : dashboard.monitor.t("auto")
            enabled: !!dashboard.monitor.options.adapter
            Accessible.selected: !dashboard.monitor.options.adapter
            onClicked: dashboard.monitor.preferences.setResourceOptions({adapter: ""})
        }
        Repeater {
            model: dashboard.page === "network" ? Object.keys(dashboard.sample.links ?? {}).sort() : []
            delegate: Column {
                id: adapter
                required property string modelData
                readonly property var link: dashboard.sample.links?.[modelData] ?? {}
                width: dashboard.width
                topPadding: dashboard.gap
                Item {
                    width: parent.width
                    height: Style.space(29)
                    SectionTitle { text: adapter.modelData; width: parent.width - choose.width }
                    LunaButton {
                        id: choose
                        anchors.right: parent.right
                        enabled: adapter.modelData !== dashboard.monitor.options.adapter
                        text: dashboard.monitor.t(enabled ? "choose" : "selected")
                        Accessible.name: text + " " + adapter.modelData
                        Accessible.selected: adapter.modelData === dashboard.monitor.options.adapter
                        onClicked: dashboard.monitor.preferences.setResourceOptions({adapter: adapter.modelData})
                    }
                }
                Field {
                    label: dashboard.monitor.t("download") + "   /   " + dashboard.monitor.t("upload")
                    value: Stats.format("download", adapter.link, dashboard.monitor.options, I18n) + "   /   "
                        + Stats.format("upload", adapter.link, dashboard.monitor.options, I18n)
                }
                Field {
                    label: dashboard.monitor.t("traffic")
                    value: dashboard.size(adapter.link.received) + "   /   " + dashboard.size(adapter.link.sent)
                }
            }
        }
    }

    Repeater {
        model: dashboard.page === "gpu" ? dashboard.details.cards?.length ?? 0 : 0
        delegate: Column {
            required property int index
            readonly property var cardInfo: dashboard.details.cards?.[index] ?? {}
            width: dashboard.width
            SectionTitle { text: [parent.cardInfo.name, parent.cardInfo.driver].join("    ") }
            Field {
                label: dashboard.monitor.t("gpu")
                value: dashboard.monitor.value("gpu", parent.cardInfo)
                alert: Stats.loadColor("gpu", parent.cardInfo.gpu)
            }
            Field {
                label: dashboard.monitor.t("gpuTemperature")
                value: dashboard.monitor.value("gpuTemperature", parent.cardInfo)
                alert: Stats.loadColor("gpuTemperature", parent.cardInfo.gpuTemperature)
            }
            Field { label: dashboard.monitor.t("frequency"); value: dashboard.monitor.value("frequency", parent.cardInfo) }
            Field { label: dashboard.monitor.t("vram"); value: dashboard.capacity(parent.cardInfo.vram, parent.cardInfo.vramTotal) }
        }
    }

    Column {
        visible: dashboard.page === "power"
        width: parent.width
        Repeater {
            model: ["temperature", "gpuTemperature"]
            delegate: Field {
                required property string modelData
                label: dashboard.monitor.t(modelData)
                value: dashboard.monitor.value(modelData)
                alert: Stats.loadColor(modelData, dashboard.sample[modelData])
            }
        }
        Repeater {
            model: dashboard.page === "power" ? dashboard.details.batteries?.length ?? 0 : 0
            delegate: Column {
                required property int index
                readonly property var battery: dashboard.details.batteries?.[index] ?? {}
                width: dashboard.width
                topPadding: dashboard.gap
                SectionTitle { text: parent.battery.name + "    " + dashboard.batteryState(parent.battery.status) }
                Field {
                    label: dashboard.monitor.t("battery")
                    value: parent.battery.capacity == null ? "--" : I18n.formatNumber(parent.battery.capacity) + "%"
                }
                Field { label: dashboard.monitor.t("flow"); value: dashboard.watts(parent.battery.watts) }
                Field {
                    label: dashboard.monitor.t("health")
                    value: parent.battery.health == null ? "--" : I18n.formatNumber(parent.battery.health) + "%"
                }
                Field { label: dashboard.monitor.t("cycles"); value: parent.battery.cycles == null ? "--" : I18n.formatNumber(parent.battery.cycles) }
            }
        }
    }
}
