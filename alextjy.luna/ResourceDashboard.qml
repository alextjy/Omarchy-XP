pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "ResourceStats.js" as Stats

Column {
    id: dashboard
    required property var monitor
    required property int availableHeight
    readonly property string page: monitor.page
    readonly property bool overview: page === "overview"
    readonly property var sample: monitor.reading
    readonly property var details: monitor.details
    readonly property int gap: Style.space(10)
    readonly property var coreNames: Object.keys(details.cores ?? {})
    spacing: gap

    function size(value) {
        return Stats.size(value, I18n)
    }

    function capacity(used, total) {
        return total ? size(used) + " / " + size(total) : "--"
    }

    function subtitle(id) {
        const t = monitor.t
        const value = key => monitor.value(key)
        switch (id) {
        case "cpu": return monitor.countText("logical", coreNames.length) + "    " + value("temperature")
        case "memory": return capacity(sample.memoryUsed, sample.memoryTotal)
        case "disk": return t("rw").arg(value("read")).arg(value("write"))
        case "network": return (monitor.adapter || t("offline")) + "    ↑ " + value("upload")
        case "gpu": {
            const card = details.cards?.[0]
            if (!card) return t("noData")
            return [card.driver || card.name, card.gpuTemperature != null ? value("gpuTemperature") : "",
                card.vramTotal ? capacity(card.vram, card.vramTotal) : ""].filter(Boolean).join("    ")
        }
        case "power": {
            const battery = details.batteries?.[0]
            if (!battery) return t("temperature")
            return batteryState(battery.status) + "    " + watts(battery.watts)
        }
        }
        return ""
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
        columns: dashboard.overview ? (width >= Style.space(655) ? 3 : width >= Style.space(322) ? 2 : 1) : 1
        spacing: dashboard.gap
        Repeater {
            model: dashboard.overview ? dashboard.monitor.hardware : dashboard.monitor.inspecting ? [] : [dashboard.page]
            delegate: AbstractButton {
                id: card
                required property string modelData
                readonly property var host: dashboard.monitor
                readonly property bool small: dashboard.overview
                readonly property string metric: host.metrics[modelData] ?? ""
                readonly property color ink: host.inks[modelData] ?? "#1968ce"
                readonly property int pad: Style.space(10)
                readonly property bool condensed: !small && height < Style.space(190)
                width: Math.floor((grid.width - grid.spacing * (grid.columns - 1)) / grid.columns)
                height: Math.min(Style.space(small ? 152 : 248), Math.max(Style.space(125), dashboard.availableHeight))
                focusPolicy: small ? Qt.StrongFocus : Qt.NoFocus
                hoverEnabled: small
                text: host.pageName(modelData) + "  " + host.value(metric)
                onClicked: if (small) host.navigate(modelData)
                background: Rectangle {
                    border.color: card.hovered || card.visualFocus ? "#316ac5" : "#afc5df"
                    color: card.small && card.down ? "#daeaff" : card.hovered ? "#f1f7ff" : "white"
                    radius: Style.space(3)
                }
                contentItem: Item {
                    ResourceLabel {
                        id: heading
                        x: card.pad
                        y: Style.space(7)
                        width: Math.max(0, parent.width - 2 * x - (legend.visible ? legend.width + x : 0))
                        color: card.ink
                        font.bold: true
                        font.pixelSize: Style.font.subtitle
                        text: card.small || chart.second ? card.host.pageName(card.modelData) : card.host.metricName(card.metric)
                    }
                    ResourceLabel {
                        visible: card.small
                        anchors.right: parent.right
                        anchors.rightMargin: card.pad
                        y: Style.space(2)
                        text: "›"
                        color: card.hovered ? "#1856bb" : "#7791b2"
                        font.pixelSize: Style.space(22)
                    }
                    ResourceLabel {
                        id: current
                        x: card.pad
                        y: Style.space(26)
                        width: card.condensed ? Math.round(parent.width * 0.37) : parent.width - 2 * x
                        height: Style.space(32)
                        text: (card.small && card.modelData === "network" ? "↓ " : "") + card.host.value(card.metric)
                        font.pixelSize: Style.space(card.width < Style.space(200) ? 22 : 26)
                        font.bold: true
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: Style.font.title
                    }
                    ResourceLabel {
                        x: card.condensed ? current.x + current.width + card.pad : card.pad
                        y: card.condensed ? current.y : current.y + current.height
                        width: parent.width - x - card.pad
                        height: card.condensed ? current.height : Style.space(20)
                        color: "#49607b"
                        text: dashboard.subtitle(card.modelData)
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: Style.font.bodySmall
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
                        y: Style.space(card.condensed ? 62 : 82)
                        width: parent.width - 2 * x
                        height: parent.height - y - (card.small ? card.pad : Style.space(25))
                        metric: !card.small && card.modelData === "disk" ? "read" : card.metric
                        second: card.modelData === "network" ? "upload"
                            : !card.small && card.modelData === "disk" ? "write" : ""
                        ink: card.ink
                        secondInk: "#4666be"
                        interactive: !card.small
                        ResourceLabel {
                            anchors.centerIn: parent
                            visible: !chart.values.some(Number.isFinite)
                            text: card.host.t(card.host.reading.details ? "noData" : "waiting")
                            color: "#536983"
                        }
                    }
                    ResourceLabel {
                        visible: !card.small
                        anchors { top: chart.bottom; left: chart.left; topMargin: 2 }
                        color: "#536983"
                        text: "−" + card.host.countText("minutes", card.host.minutes)
                    }
                    ResourceLabel {
                        visible: !card.small
                        anchors { top: chart.bottom; right: chart.right; topMargin: 2 }
                        color: "#536983"
                        text: card.host.t("now")
                    }
                }
            }
        }
    }

    component SectionTitle: ResourceLabel {
        width: parent.width
        font.bold: true
        color: "#16499e"
        height: Style.space(23)
    }
    component Field: Item {
        required property string label
        required property string value
        width: parent.width
        height: Style.space(25)
        ResourceLabel {
            width: parent.width * 0.48
            height: parent.height
            color: "#48617d"
            text: parent.label
        }
        ResourceLabel {
            anchors.right: parent.right
            horizontalAlignment: Text.AlignRight
            width: parent.width * 0.52
            height: parent.height
            text: parent.value
        }
        Rectangle { width: parent.width; height: 1; anchors.bottom: parent.bottom; color: "#e6edf5" }
    }

    Column {
        visible: dashboard.page === "cpu"
        width: parent.width
        SectionTitle { text: dashboard.details.processor || "CPU" }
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
            topPadding: Style.space(6)
            Repeater {
                model: cores.visible ? dashboard.coreNames.length : 0
                delegate: Item {
                    id: core
                    required property int index
                    readonly property string key: dashboard.coreNames[index] ?? ""
                    readonly property var percent: dashboard.details.cores?.[key]
                    height: Style.space(23)
                    width: Math.floor((cores.width + cores.columnSpacing) / cores.columns - cores.columnSpacing)
                    ResourceLabel { text: core.key.toUpperCase(); height: parent.height }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        x: Style.space(56)
                        width: Math.max(0, parent.width - x - Style.space(40))
                        height: Style.space(10)
                        color: "#e6eff8"
                        Rectangle {
                            width: Math.round(parent.width * (core.percent ?? 0) / 100)
                            height: parent.height
                            color: "#2878d9"
                        }
                    }
                    ResourceLabel {
                        anchors.right: parent.right
                        text: core.percent == null ? "--" : I18n.formatNumber(core.percent) + "%"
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
            label: dashboard.monitor.t("available")
            value: dashboard.size(dashboard.sample.memoryTotal - dashboard.sample.memoryUsed)
        }
        Field { label: dashboard.monitor.t("cache"); value: dashboard.size(dashboard.sample.cache) }
        Field {
            label: dashboard.monitor.t("swap")
            value: dashboard.capacity(dashboard.sample.swapUsed, dashboard.sample.swapTotal)
        }
        Field { label: dashboard.monitor.t("pressure"); value: dashboard.monitor.value("pressure") }
    }

    Repeater {
        model: dashboard.page === "disk" ? dashboard.details.volumes?.length ?? 0 : 0
        delegate: Field {
            required property int index
            readonly property var volume: dashboard.details.volumes?.[index] ?? {}
            width: dashboard.width
            label: [volume.path, volume.device].join("    ")
            value: dashboard.monitor.t("free") + "   " + dashboard.capacity(volume.free, volume.total)
        }
    }

    Repeater {
        model: dashboard.page === "disk" ? dashboard.details.drives?.length ?? 0 : 0
        delegate: Column {
            required property int index
            readonly property var drive: dashboard.details.drives?.[index] ?? {}
            width: dashboard.width
            SectionTitle { text: [parent.drive.name, parent.drive.model].join("    ") }
            Field { label: dashboard.monitor.t("capacity"); value: dashboard.size(parent.drive.capacity) }
            Field { label: dashboard.monitor.t("disk"); value: dashboard.monitor.value("disk", parent.drive) }
            Field { label: dashboard.monitor.t("read"); value: dashboard.monitor.value("read", parent.drive) }
            Field { label: dashboard.monitor.t("write"); value: dashboard.monitor.value("write", parent.drive) }
        }
    }

    Column {
        width: parent.width
        visible: dashboard.page === "network"
        LunaButton {
            text: dashboard.sample.adapter ? dashboard.monitor.t("automatic").arg(dashboard.sample.adapter)
                : dashboard.monitor.t("auto")
            enabled: !!dashboard.monitor.options.adapter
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
            Field { label: dashboard.monitor.t("gpu"); value: dashboard.monitor.value("gpu", parent.cardInfo) }
            Field { label: dashboard.monitor.t("gpuTemperature"); value: dashboard.monitor.value("gpuTemperature", parent.cardInfo) }
            Field { label: dashboard.monitor.t("frequency"); value: dashboard.monitor.value("frequency", parent.cardInfo) }
            Field { label: dashboard.monitor.t("vram"); value: dashboard.capacity(parent.cardInfo.vram, parent.cardInfo.vramTotal) }
        }
    }

    Column {
        visible: dashboard.page === "power"
        width: parent.width
        Field { label: dashboard.monitor.t("temperature"); value: dashboard.monitor.value("temperature") }
        Field { label: dashboard.monitor.t("gpuTemperature"); value: dashboard.monitor.value("gpuTemperature") }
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
