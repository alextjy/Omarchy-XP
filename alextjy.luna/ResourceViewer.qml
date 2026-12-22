pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell
import qs.Commons
import "ResourceStats.js" as Stats

FloatingWindow {
    id: viewer
    required property var strings
    required property var preferences
    required property var appLibrary
    signal dismiss()
    signal settings()
    title: strings.t("resource.viewer")
    color: "#ece9d8"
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
    readonly property var inks: ({cpu: "#1968ce", memory: "#188341", gpu: "#8842b5",
        disk: "#bc6308", network: "#008288", power: "#c63e31"})
    readonly property var metrics: ({
        cpu: "cpu", memory: "memory",
        gpu: reading.gpu == null && reading.frequency != null ? "frequency" : "gpu",
        disk: "disk", network: "download", power: reading.battery != null ? "battery" : "temperature"
    })
    readonly property var samples: (reading.timeline ?? []).filter(point => reading.time - point.time <= minutes * 60000)
    readonly property int coreCount: Object.keys(details.cores ?? {}).length
    readonly property int padding: Style.space(compact ? 8 : 14)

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
        readonly property bool selected: entries.includes(viewer.page)
        width: navigation.width
        Image {
            width: parent.width
            height: Style.space(26)
            source: group.selected ? "files/art/specialgrouphead.png" : "files/art/normalgrouphead.png"
            ResourceLabel {
                anchors.fill: parent
                leftPadding: Style.space(10)
                text: group.caption
                color: group.selected ? "white" : "#153f91"
                font.bold: true
            }
        }
        Rectangle {
            width: parent.width
            height: entriesList.height + Style.space(8)
            color: group.selected ? "#eff3ff" : "#d6dff7"
            border.color: "white"
            Column {
                id: entriesList
                x: Style.space(4)
                y: x
                width: parent.width - 2 * x
                Repeater {
                    model: group.entries
                    delegate: AbstractButton {
                        id: link
                        required property string modelData
                        readonly property bool selected: viewer.page === modelData
                        readonly property color ink: selected || down ? "white" : "#153f91"
                        width: entriesList.width
                        height: Style.space(viewer.height < Style.space(435) ? 29 : 34)
                        focusPolicy: Qt.NoFocus
                        hoverEnabled: true
                        Accessible.role: Accessible.PageTab
                        Accessible.id: "resource.page." + modelData
                        Accessible.name: text
                        Accessible.description: navValue.visible ? navValue.text : ""
                        Accessible.selectable: true
                        Accessible.selected: selected
                        Accessible.focused: selected && navigation.activeFocus
                        Accessible.onPressAction: if (visible && enabled) click()
                        Accessible.onShowOnScreenAction: if (visible) viewer.reveal(navView, link)
                        text: viewer.pageName(modelData)
                        onSelectedChanged: if (selected) Qt.callLater(viewer.reveal, navView, link)
                        onClicked: {
                            navigation.forceActiveFocus(Qt.MouseFocusReason)
                            viewer.navigate(modelData)
                        }
                        background: Rectangle {
                            color: link.selected || link.down ? "#316ac5" : link.hovered ? "#ffffff" : "transparent"
                            LunaFocus {
                                anchors.fill: parent
                                anchors.margins: 2
                                ink: "white"
                                visible: link.selected && navigation.activeFocus
                            }
                        }
                        contentItem: Item {
                            Image {
                                visible: !viewer.hardware.includes(link.modelData)
                                x: Style.space(5)
                                width: Style.space(20)
                                height: width
                                anchors.verticalCenter: parent.verticalCenter
                                source: link.modelData === "overview" ? "art/computer.png" : "art/apps.png"
                                mipmap: true
                            }
                            Rectangle {
                                visible: viewer.hardware.includes(link.modelData)
                                x: Style.space(10)
                                width: Style.space(10)
                                height: width
                                anchors.verticalCenter: parent.verticalCenter
                                color: viewer.inks[link.modelData] ?? "transparent"
                                border.color: link.selected ? "white" : Qt.darker(color, 1.2)
                            }
                            ResourceLabel {
                                x: Style.space(29)
                                width: Math.max(0, parent.width - x - (navValue.visible ? navValue.width + Style.space(8) : 0))
                                height: parent.height
                                text: link.text
                                color: link.ink
                                font.bold: link.selected
                                fontSizeMode: Text.HorizontalFit
                                minimumPixelSize: Style.font.bodySmall
                            }
                            ResourceLabel {
                                id: navValue
                                visible: !viewer.compact
                                readonly property string metric: viewer.metrics[link.modelData] ?? ""
                                readonly property string alert: Stats.loadColor(metric, viewer.reading[metric])
                                width: Math.min(implicitWidth, parent.width * 0.49)
                                anchors.right: parent.right
                                rightPadding: Style.space(7)
                                height: parent.height
                                color: link.selected || link.down ? "white" : alert || link.ink
                                font.bold: !!alert
                                horizontalAlignment: Text.AlignRight
                                text: link.modelData === "overview" ? "" : link.modelData === "processes"
                                    ? I18n.formatNumber(viewer.processes.length) : viewer.value(metric)
                            }
                        }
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
        Rectangle {
            id: sidebar
            visible: !viewer.narrow
            width: Style.space(viewer.compact ? 140 : 202)
            x: visible ? 0 : -width
            anchors { top: parent.top; bottom: status.top }
            gradient: Gradient {
                GradientStop { position: 0; color: "#7ba2e7" }
                GradientStop { position: 1; color: "#6375d6" }
            }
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
                    x: viewer.padding
                    y: x
                    spacing: x
                    width: parent.width - 2 * x - (navScroll.visible ? navScroll.width : 0)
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
                        width: parent.width
                        onClicked: viewer.settings()
                        ResourceLabel { id: settingsText; visible: false; text: viewer.t("settings") }
                    }
                }
            }
        }

        Item {
            id: toolbar
            anchors { top: parent.top; right: parent.right; left: sidebar.right }
            height: Style.space(viewer.narrow ? 37 : 47)
            ResourceLabel {
                visible: !viewer.narrow
                anchors { left: parent.left; leftMargin: viewer.padding; right: actions.left; rightMargin: viewer.padding; verticalCenter: parent.verticalCenter }
                text: viewer.pageName(viewer.page)
                font.pixelSize: Style.space(18)
                font.bold: true
                color: "#17468d"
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
                spacing: Style.space(3)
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
                            source: period.down ? "files/art/tool-down.png" : period.selected
                                ? "files/art/tool-checked.png" : "files/art/tool-hot.png"
                            border { left: 4; right: 4; top: 4; bottom: 4 }
                        }
                        contentItem: ResourceLabel {
                            text: period.text
                            horizontalAlignment: Text.AlignHCenter
                            font.bold: period.selected
                        }
                    }
                }
                Item { visible: !viewer.narrow; width: Style.space(6); height: 1 }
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
            anchors { top: toolbar.bottom; left: sidebar.right; bottom: status.top; right: parent.right }
            color: "white"
            border.color: "#7f9db9"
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
                    width: scroll.width - x * 2 - (bar.visible ? bar.width : 0)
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
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: Style.space(24)
            spacing: 2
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
                    width: Math.floor((status.width - 4) / 3)
                    y: 2
                    height: parent.height - 3
                    color: "#ece9d8"
                    border.color: "#c7c4b5"
                    ResourceLabel {
                        anchors.fill: parent
                        leftPadding: Style.space(7)
                        rightPadding: Style.space(3)
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: Style.font.caption
                        text: status.labels[statusField.index]
                    }
                }
            }
        }
    }
}
