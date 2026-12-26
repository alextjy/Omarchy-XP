pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell.Io
import qs.Commons
import "../k1/qml/Tokens.js" as K1
import "PythonHelper.js" as Helper

Column {
    id: panel
    required property bool active
    required property var strings
    signal openPackages()
    property var snapshot: ({})
    property var draft: ({})
    readonly property var devices: snapshot.devices ?? []
    readonly property var device: devices[snapshot.selected]
    readonly property var dpi: snapshot.choices?.dpi ?? []
    readonly property var rates: snapshot.choices?.["report-rate"] ?? []
    readonly property bool hasSettings: Object.keys(draft).length > 0
    readonly property bool busy: worker.request !== null
    readonly property bool changed: busy ? !!worker.request.draft : Object.keys(draft).some(key =>
        (key !== "threshold" || draft.wheel === "auto") && draft[key] !== snapshot.values?.[key])
    readonly property bool canRead: active && !busy && !changed
    readonly property string message: {
        if (busy) return changed ? "saving" : "reading"
        if (changed) return "pending"
        if (snapshot.warning) return snapshot.warning
        if (!device) return "empty"
        if (device.problem) return device.problem
        if (!hasSettings) return "unsupported"
        return snapshot.saved ? "saved" : ""
    }
    spacing: Style.space(K1.gap)
    onActiveChanged: {
        if (active) Qt.callLater(refresh)
        else retry.stop()
    }
    Component.onCompleted: if (active) Qt.callLater(refresh)

    function edit(key, value) {
        if (!active || busy || !(key in draft)) return
        draft = Object.assign({}, draft, {[key]: value})
    }

    function request(args) {
        if (!active || busy || changed !== !!args.draft) return
        retry.stop()
        // Process.running changes asynchronously. Own this request before
        // another click or a deferred refresh can launch a second process.
        worker.request = args
        worker.command = worker.helperCommand.concat(JSON.stringify(args))
        worker.running = true
    }

    function refresh() {
        if (canRead) request({id: device?.id ?? snapshot.retryId})
    }

    function select(index) {
        if (!canRead || !devices[index] || index === snapshot.selected) return
        const target = devices[index]
        draft = {}
        snapshot = {devices, selected: index}
        if (!target.problem) request({id: target.id})
    }

    function apply() {
        if (busy || !changed || !device || device.problem) return
        request({id: device.id, name: device.name, kind: device.kind, before: snapshot.values, draft})
    }

    Timer {
        id: retry
        interval: 1200
        onTriggered: panel.refresh()
    }
    CommandProcess {
        id: worker
        property var request: null
        readonly property var helperCommand: Helper.command(Qt.resolvedUrl("openlogi.py"))
        stdout: StdioCollector { waitForEnd: true }
        onCompleted: (code, crashed) => {
            let result
            try {
                if (code === 0 && !crashed) result = JSON.parse(stdout.text)
            } catch (error) {}
            if (!result || typeof result !== "object" || Array.isArray(result)) result = {warning: "failed"}
            // A scan may interrupt a save. Retry only a read for that device.
            if (result.warning === "scanning") result.retryId = request.id
            panel.snapshot = result
            panel.draft = result.values ?? {}
            request = null
            if (panel.active && result.warning === "scanning") retry.restart()
            if (list.count) list.positionViewAtIndex(panel.snapshot.selected, ListView.Contain)
        }
    }

    component Label: Text {
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        textFormat: Text.PlainText
        verticalAlignment: Text.AlignVCenter
        color: K1.text
    }

    component Cells: Item {
        id: cells
        property var entry: null
        property color ink: K1.text
        readonly property var battery: entry?.battery
        readonly property bool connected: !!entry && entry.problem !== "offline"
        readonly property bool metered: connected && Number.isInteger(battery?.percentage)
            && battery.percentage >= 0 && battery.percentage <= 100
        readonly property bool charging: ["charging", "charging_slow"].includes(battery?.status)
        readonly property string charge: {
            if (!entry) return panel.strings.t("logi.battery")
            if (!connected) return ""
            if (metered) return I18n.formatNumber(battery.percentage) + "%"
            if (["full", "good", "low", "critical"].includes(battery?.level))
                return panel.strings.t("logi." + battery.level)
            return ""
        }
        readonly property string status: {
            if (!entry) return "status"
            if (!connected) return "offline"
            if (charging) return "charging"
            if (battery?.status === "error") return "batteryError"
            return "connected"
        }
        Image {
            visible: !!cells.entry
            x: Style.space(K1.gap)
            anchors.verticalCenter: parent.verticalCenter
            width: Style.space(16)
            height: width
            mipmap: true
            source: ["mouse", "trackball"].includes(cells.entry?.kind) ? "art/mouse.png"
                : ["keyboard", "numpad"].includes(cells.entry?.kind) ? "art/keyboard.png" : "files/art/usb.png"
        }
        Label {
            id: name
            x: Style.space(cells.entry ? K1.section : K1.gap)
            height: parent.height
            width: stateLabel.x - x - Style.space(K1.gap)
            color: cells.ink
            elide: Text.ElideRight
            text: {
                if (!cells.entry) return panel.strings.t("logi.device")
                const label = cells.entry.name || panel.strings.t("logi.unnamed")
                if (cells.entry.id && panel.devices.some(row => row.name === cells.entry.name && row.id !== cells.entry.id))
                    return label + " (" + cells.entry.id + ")"
                return label
            }
            HoverHandler { id: nameHover }
            LunaTip { text: name.text; visible: name.truncated && nameHover.hovered }
        }
        Label {
            id: stateLabel
            x: Math.round(parent.width * 0.48)
            width: batteryBox.x - x - Style.space(K1.gap)
            height: parent.height
            color: cells.ink
            elide: Text.ElideRight
            text: panel.strings.t("logi." + cells.status)
        }
        Item {
            id: batteryBox
            x: Math.round(parent.width * 0.71)
            height: parent.height
            width: parent.width - x - Style.space(K1.gap)
            BorderImage {
                visible: cells.metered && width >= Style.space(26)
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - amount.implicitWidth - Style.space(K1.gap)
                height: Style.space(15)
                source: "../k1/controls/progresstrack.png"
                border { left: 4; right: 4; top: 3; bottom: 3 }
                Row {
                    anchors { fill: parent; margins: Style.space(3) }
                    spacing: Style.space(K1.tight)
                    readonly property int blocks: Math.max(1, Math.floor(width / Style.space(7)))
                    Repeater {
                        model: cells.metered ? Math.ceil(parent.blocks * cells.battery.percentage / 100) : 0
                        Image {
                            height: parent.height
                            width: Math.floor((parent.width + parent.spacing) / parent.blocks) - parent.spacing
                            source: "../k1/controls/progresschunk.png"
                            sourceClipRect: Qt.rect(0, 0, 8, 12)
                        }
                    }
                }
            }
            Label {
                id: amount
                anchors.fill: parent
                horizontalAlignment: cells.metered ? Text.AlignRight : Text.AlignLeft
                color: cells.ink
                text: cells.charge
            }
        }
    }

    Label {
        width: parent.width
        wrapMode: Text.Wrap
        text: panel.strings.t("logi.credit")
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
    Rectangle {
        id: table
        readonly property int rowHeight: Style.space(K1.row)
        width: parent.width
        height: 4 * rowHeight + 2
        border.color: K1.field
        color: K1.paper
        Rectangle {
            id: header
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
            height: table.rowHeight
            color: K1.tools
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.rule }
            Cells { anchors.fill: parent; anchors.rightMargin: bar.visible ? bar.width : 0; ink: K1.railText }
        }
        ListView {
            id: list
            anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; margins: 1; topMargin: 0 }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: panel.devices
            currentIndex: panel.snapshot.selected ?? -1
            enabled: panel.canRead && count > 0
            activeFocusOnTab: true
            keyNavigationEnabled: false
            Accessible.role: Accessible.List
            Accessible.name: panel.strings.t("logiTab")
            Keys.onUpPressed: panel.select(currentIndex - 1)
            Keys.onDownPressed: panel.select(currentIndex + 1)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Home) panel.select(0)
                else if (event.key === Qt.Key_End) panel.select(count - 1)
                else return
                event.accepted = true
            }
            ScrollBar.vertical: LunaScrollBar {
                id: bar
                lineHeight: table.rowHeight
                Accessible.name: list.Accessible.name
            }
            delegate: LunaSelection {
                id: row
                required property int index
                required property var modelData
                selected: ListView.isCurrentItem
                width: list.width - (bar.visible ? bar.width : 0)
                height: table.rowHeight
                pressed: hit.containsPress
                hovered: hit.containsMouse
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.rule }
                Accessible.role: Accessible.ListItem
                Accessible.selectable: true
                Accessible.selected: selected
                Accessible.name: modelData.name
                Accessible.onPressAction: activate()
                function activate() {
                    if (!visible || !enabled) return
                    list.forceActiveFocus(Qt.MouseFocusReason)
                    panel.select(index)
                }
                Cells {
                    anchors.fill: parent
                    entry: row.modelData
                    ink: row.selected ? K1.selectedText : !list.enabled || row.modelData.problem ? K1.disabled : K1.text
                }
                LunaFocus { visible: row.selected && list.activeFocus; anchors.fill: parent; ink: K1.focus }
                MouseArea {
                    id: hit
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: row.activate()
                }
            }
        }
        Label {
            visible: !list.count
            anchors { fill: list; margins: Style.space(K1.gap) }
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            text: visible ? panel.strings.t("logi." + panel.message) : ""
        }
    }
    Item {
        width: parent.width
        height: Math.max(statusText.implicitHeight, refreshButton.height)
        Label {
            id: statusText
            anchors.verticalCenter: parent.verticalCenter
            x: serviceButton.visible ? serviceButton.width + Style.space(8) : 0
            width: refreshButton.x - x - Style.space(8)
            wrapMode: Text.Wrap
            color: !panel.busy && !panel.changed && panel.snapshot.warning ? K1.danger : K1.text
            text: {
                if (!list.count || !panel.message) return ""
                const message = panel.strings.t("logi." + panel.message)
                return panel.snapshot.partial && !panel.changed && !panel.busy
                    ? panel.strings.t("logi.partial").arg(message) : message
            }
        }
        LunaButton {
            id: serviceButton
            width: Math.min(implicitWidth, parent.width - refreshButton.width - Style.space(8))
            readonly property bool missing: panel.message === "missing"
            anchors.verticalCenter: parent.verticalCenter
            visible: missing || panel.message === "stopped" || panel.message === "startFailed"
            text: panel.strings.t(missing ? "openUpdates" : "logi.start")
            onClicked: {
                if (missing) panel.openPackages()
                else panel.request({start: true})
            }
        }
        LunaButton {
            id: refreshButton
            width: Math.min(implicitWidth, parent.width * 0.42)
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: panel.strings.t("logi.refresh")
            enabled: panel.canRead
            onClicked: panel.refresh()
        }
    }
}
