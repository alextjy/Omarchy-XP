pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell
import qs.Commons
import "../k1/qml" as Kit
import "ResourceStats.js" as Stats
import "../k1/qml/Tokens.js" as K1

FloatingWindow {
    id: viewer
    required property var strings
    required property var preferences
    required property var appLibrary
    signal dismiss()
    signal settings()
    title: strings.t("resource.viewer")
    color: K1.paper
    implicitWidth: Math.min(Style.space(1100), (screen?.width ?? 1280) - Style.space(24))
    implicitHeight: Math.min(Style.space(730), (screen?.height ?? 800) - Style.space(102))
    minimumSize: Qt.size(Math.min(implicitWidth, Style.space(540)), Math.min(implicitHeight, Style.space(390)))
    visible: true
    onVisibleChanged: if (!visible) dismiss()

    property string page: "overview"
    property int minutes: 1
    property bool suspended: false
    ResourceSnapshot { id: samplesView; latest: ({}) }
    Binding {
        target: samplesView
        property: "latest"
        value: viewer.preferences.resourceSample
        when: !viewer.suspended && (!!viewer.preferences.resourceSample.details || viewer.preferences.resourceSample.time == null)
        restoreMode: Binding.RestoreNone
    }
    readonly property bool paused: samplesView.phase === "paused"
    readonly property bool frozen: samplesView.phase !== "live"
    readonly property alias reading: samplesView.reading

    function setPaused(value) {
        if (value !== paused) samplesView.togglePause()
        return value === paused
    }
    readonly property var details: reading.details ?? {}
    readonly property var processes: details.processes ?? []
    readonly property var options: preferences.resourceOptions
    readonly property int interval: options.interval
    readonly property string adapter: options.adapter || reading.adapter || ""
    readonly property bool compact: width < Style.space(790)
    readonly property bool narrow: width < Style.space(610)
    readonly property bool inspecting: page === "processes"
    readonly property var hardware: ["cpu", "memory", "gpu", "disk", "network", "power"]
    readonly property var pages: ["overview", "processes", ...hardware]
    readonly property var inks: ({cpu: K1.cpu, memory: K1.memory, gpu: K1.gpu,
        disk: K1.disk, network: K1.network, power: K1.power})
    readonly property var artwork: ({
        overview: "art/resources.png", processes: "art/apps.png", cpu: "art/cpu.png",
        memory: "art/memory.png", gpu: "art/gpu.png", disk: "files/art/drive.png",
        network: "art/network.png", power: "art/energy.png"
    })
    readonly property var metrics: ({
        cpu: "cpu", memory: "memory",
        gpu: reading.gpu == null && reading.frequency != null ? "frequency" : "gpu",
        disk: "disk", network: "download", power: reading.battery != null ? "battery" : "temperature"
    })
    readonly property var samples: (reading.timeline ?? []).filter(point => reading.time - point.time <= minutes * 60000)
    readonly property int coreCount: Object.keys(details.cores ?? {}).length
    readonly property int padding: surface.inset

    function t(key) {
        return strings.t("resource." + key)
    }

    function countText(key, count) {
        return strings.tn("resource." + key, count).arg(I18n.formatNumber(count))
    }

    function metricName(key) {
        if (!key) return ""
        return key === "cpu" ? "CPU" : key === "gpu" ? "GPU" : t(key)
    }

    function pageName(id) {
        if (id === "disk") return t("drives")
        return metricName(id)
    }

    function value(key, sample = reading) {
        const source = key === "upload" || key === "download" ? sample.links?.[adapter] : sample
        return Stats.format(key, source ?? {}, {unit: options.unit, memory: "percent"}, I18n)
    }

    function processColor(key, row) {
        return Stats.processColor(key, row?.[key], coreCount, reading.memoryTotal)
    }

    function navigate(id) {
        page = id
        scroll.contentY = 0
    }

    function cycle(step) {
        navigate(pages[(pages.indexOf(page) + step + pages.length) % pages.length])
    }

    function reveal(view, item) {
        if (!view.visible || !item) return
        const top = item.mapToItem(view.contentItem, 0, 0).y
        if (top < view.contentY) view.contentY = Math.max(0, top)
        else if (top + item.height > view.contentY + view.height)
            view.contentY = Math.max(0, Math.min(view.contentHeight - view.height, top + item.height - view.height))
    }

    Connections {
        target: toolbar.Window.window
        function onActiveFocusItemChanged() {
            const item = toolbar.Window.activeFocusItem
            for (let owner = item?.parent; owner; owner = owner.parent) {
                if (owner === navigation) return viewer.reveal(navView, item)
                if (owner === body) return viewer.reveal(scroll, item)
            }
        }
    }

    component NavigationGroup: Column {
        id: group
        required property var entries
        required property string caption
        width: navigation.width
        ResourceLabel {
            width: parent.width
            height: Style.space(K1.buttonHeight)
            leftPadding: Style.space(K1.inset)
            text: group.caption
            color: K1.muted
            font.bold: true
            font.pixelSize: Style.font.caption
            Accessible.role: Accessible.Heading
        }
        Column {
            id: entriesList
            width: parent.width
            Repeater {
                model: group.entries
                delegate: Kit.NavigationItem {
                    id: link
                    required property string modelData
                    readonly property string metric: viewer.metrics[modelData] ?? ""
                    readonly property string alert: Stats.loadColor(metric, viewer.reading[metric])
                    metrics: Style
                    selected: viewer.page === modelData
                    width: entriesList.width
                    focusPolicy: Qt.NoFocus
                    focusCue: selected && navigation.activeFocus
                    Accessible.id: "resource.page." + modelData
                    Accessible.focused: focusCue
                    Accessible.onShowOnScreenAction: if (visible) viewer.reveal(navView, link)
                    text: viewer.pageName(modelData)
                    artwork: Qt.resolvedUrl(viewer.artwork[modelData])
                    detail: viewer.compact || modelData === "overview" ? "" : modelData === "processes"
                        ? I18n.formatNumber(viewer.processes.length) : viewer.value(metric)
                    detailInk: alert || ink
                    emphasizeDetail: !!alert
                    onSelectedChanged: if (selected) Qt.callLater(viewer.reveal, navView, link)
                    onClicked: {
                        navigation.forceActiveFocus(Qt.MouseFocusReason)
                        viewer.navigate(modelData)
                    }
                }
            }
        }
    }

    FocusScope {
        anchors.fill: parent
        focus: true
        Keys.onPressed: event => {
            if (event.key === Qt.Key_F4 && (event.modifiers & Qt.AltModifier)) {
                viewer.dismiss()
            } else if (event.matches(StandardKey.Find)) {
                viewer.navigate("processes")
                table.find()
            } else if (event.key === Qt.Key_Escape) {
                if (viewer.inspecting && table.back()) event.accepted = true
                else if (viewer.page !== "overview") viewer.navigate("overview")
                else viewer.dismiss()
            } else if ((event.modifiers & Qt.ControlModifier) && [Qt.Key_Tab, Qt.Key_Backtab].includes(event.key)) {
                viewer.cycle(event.key === Qt.Key_Backtab || (event.modifiers & Qt.ShiftModifier) ? -1 : 1)
            } else if (event.key === Qt.Key_F5 || event.key === Qt.Key_Pause) pause.click()
            else return
            event.accepted = true
        }
        Kit.Page {
            id: surface
            metrics: Style
            navigation: sidebar
            overlay: viewer.narrow
        }
        LunaRail {
            id: sidebar
            visible: !viewer.narrow
            width: Style.space(viewer.compact ? 144 : K1.rail)
            x: visible ? 0 : -width
            anchors { top: parent.top; bottom: parent.bottom }
            Flickable {
                id: navView
                anchors.fill: parent
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                contentHeight: navigation.height + 2 * navigation.y
                ScrollBar.vertical: LunaScrollBar {
                    id: navScroll
                    Accessible.name: viewer.title
                }
                Column {
                    id: navigation
                    y: Style.space(K1.gap)
                    spacing: Style.space(K1.group)
                    width: navView.width - 1 - (navScroll.visible ? navScroll.width : 0)
                    activeFocusOnTab: true
                    Accessible.role: Accessible.PageTabList
                    Accessible.name: viewer.title
                    Keys.onUpPressed: viewer.cycle(-1)
                    Keys.onDownPressed: viewer.cycle(1)
                    NavigationGroup { caption: viewer.t("activity"); entries: viewer.pages.slice(0, 2) }
                    NavigationGroup { caption: viewer.t("hardware"); entries: viewer.hardware }
                    LunaButton {
                        text: viewer.compact || settingsText.implicitWidth + viewer.padding * 2 > width
                            ? viewer.t("configure") : settingsText.text
                        x: Style.space(K1.gap)
                        width: parent.width - 2 * x
                        onClicked: viewer.settings()
                        ResourceLabel { id: settingsText; visible: false; text: viewer.t("settings") }
                    }
                }
            }
        }

        Kit.PageHeader {
            id: toolbar
            page: surface
            metrics: Style
            compact: viewer.narrow
            Kit.Heading {
                metrics: Style
                visible: !viewer.narrow
                anchors { left: parent.left; leftMargin: viewer.padding; right: actions.left; rightMargin: viewer.padding; verticalCenter: parent.verticalCenter }
                text: viewer.pageName(viewer.page)
            }
            InputPicker {
                visible: viewer.narrow
                anchors { left: parent.left; leftMargin: viewer.padding; right: actions.left; rightMargin: viewer.padding; verticalCenter: parent.verticalCenter }
                selection: viewer.page
                options: viewer.pages.map(id => ({value: id, label: viewer.pageName(id)}))
                Accessible.name: viewer.pageName(viewer.page)
                onChanged: value => viewer.navigate(value)
            }
            Row {
                id: actions
                anchors { right: parent.right; rightMargin: viewer.padding; verticalCenter: parent.verticalCenter }
                spacing: Style.space(K1.tight)
                readonly property var periods: [1, 5, 15]
                InputPicker {
                    visible: viewer.narrow
                    width: Style.space(78)
                    selection: String(viewer.minutes)
                    options: actions.periods.map(n => ({value: String(n), label: viewer.countText("minutes", n)}))
                    Accessible.name: viewer.countText("minutes", viewer.minutes)
                    onChanged: value => viewer.minutes = Number(value)
                }
                Repeater {
                    model: viewer.narrow ? [] : actions.periods
                    delegate: AbstractButton {
                        id: period
                        required property int modelData
                        readonly property bool selected: viewer.minutes === modelData
                        width: Style.space(56)
                        height: pause.height
                        hoverEnabled: true
                        text: viewer.countText("minutes", modelData)
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: text
                        checkable: true
                        autoExclusive: true
                        checked: selected
                        onClicked: viewer.minutes = modelData
                        background: BorderImage {
                            visible: period.hovered || period.selected || period.down || period.visualFocus
                            source: period.down ? "../k1/controls/tool-down.png" : period.selected
                                ? "../k1/controls/tool-checked.png" : "../k1/controls/tool-hot.png"
                            border { left: 4; right: 4; top: 4; bottom: 4 }
                        }
                        contentItem: ResourceLabel {
                            text: period.text
                            horizontalAlignment: Text.AlignHCenter
                            font.bold: period.selected
                        }
                    }
                }
                Item { visible: !viewer.narrow; width: Style.space(K1.gap); height: 1 }
                LunaButton {
                    id: pause
                    enabled: viewer.paused || !!viewer.reading.details
                    text: viewer.t(viewer.paused ? "resume" : "pause")
                    onClicked: viewer.setPaused(!viewer.paused)
                }
                LunaButton {
                    visible: viewer.narrow
                    text: viewer.t("configure")
                    onClicked: viewer.settings()
                }
            }
        }
        Rectangle {
            anchors { top: toolbar.bottom; left: surface.left; bottom: status.top; right: parent.right }
            color: K1.paper
            Flickable {
                id: scroll
                anchors.fill: parent
                anchors.margins: 1
                clip: true
                contentHeight: body.height + viewer.padding * 2
                interactive: !viewer.inspecting
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: LunaScrollBar {
                    id: bar
                    Accessible.name: viewer.pageName(viewer.page)
                }
                Column {
                    id: body
                    x: viewer.padding
                    y: x
                    width: scroll.width - x - Math.max(x, bar.visible ? bar.width + Style.space(K1.tight) : 0)
                    spacing: viewer.padding
                    ResourceDashboard {
                        id: dashboard
                        width: body.width
                        visible: !viewer.inspecting
                        monitor: viewer
                        availableHeight: scroll.height - 2 * body.y
                    }
                    ResourceProcesses {
                        id: table
                        monitor: viewer
                        width: body.width
                        visible: ["overview", "processes", "cpu", "memory", "disk"].includes(viewer.page)
                        height: viewer.inspecting ? scroll.height - 2 * body.y
                            : Math.max(implicitHeight, scroll.height - 3 * body.y - dashboard.height)
                    }
                }
            }
        }

        Row {
            id: status
            Accessible.role: Accessible.StatusBar
            Accessible.name: labels.join(", ")
            anchors { left: surface.left; right: parent.right; bottom: parent.bottom }
            height: Style.space(K1.navHeight)
            spacing: 0
            readonly property var labels: [
                viewer.inspecting && table.filtered ? viewer.t("matches")
                    .arg(I18n.formatNumber(table.matchedCount)).arg(viewer.countText("members", viewer.processes.length))
                    : viewer.t("counts").arg(viewer.countText("members", viewer.processes.length))
                        .arg(viewer.countText("threadCount", viewer.processes.reduce((n, row) => n + row.threads, 0))),
                viewer.t("uptime").arg(Stats.duration(viewer.details.uptime)),
                viewer.paused ? viewer.t("paused") : viewer.frozen || !viewer.reading.details ? viewer.t("waiting")
                    : viewer.t("refresh").arg(I18n.formatNumber(viewer.interval / 1000))
            ]
            Repeater {
                model: status.labels.length
                delegate: Rectangle {
                    id: statusField
                    required property int index
                    width: Math.round((index + 1) * status.width / 3) - Math.round(index * status.width / 3)
                    height: parent.height
                    color: K1.railStart
                    Rectangle { width: parent.width; height: 1; color: K1.line }
                    ResourceLabel {
                        anchors.fill: parent
                        leftPadding: Style.space(K1.gap)
                        rightPadding: Style.space(K1.tight)
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: Style.font.caption
                        text: status.labels[statusField.index]
                    }
                }
            }
        }
    }
}
