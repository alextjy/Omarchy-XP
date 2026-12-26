pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import qs.Commons
import "../k1/qml/Tokens.js" as K1
import "TaskModel.js" as TaskModel

// The primary bar owns one editor. Keep the originating desktop for grid
// metrics and pickers, falling back to the primary output on disconnect.
Loader {
    id: host
    required property var primaryDesktop
    required property var desktops
    required property var tasks
    property QtObject origin
    readonly property var desktop: origin ?? primaryDesktop
    readonly property var candidates: item && tasks ? tasks.liveOrder.filter(row =>
        row.window.title === item.title && row.window.appId === "org.quickshell") : []
    readonly property var task: candidates.find(row => row.client?.lastIpcObject?.pid === Quickshell.processId)
    // The initial openwindow event lacks the PID, including after unlock.
    readonly property bool needsPid: !task && candidates.some(row => row.client && !row.client.lastIpcObject?.pid)
    onNeedsPidChanged: if (needsPid) tasks.requestRefresh()
    readonly property bool showing: !!item?.visible && item.visibility !== Window.Minimized && !TaskModel.offscreen(task)
    readonly property bool pickerOpen: desktops.some(view => view?.settingsPicker)
    property int pickSerial: 0
    active: false
    onPrimaryDesktopChanged: if (!primaryDesktop) active = false
    onActiveChanged: if (!active) origin = null

    function present(view, page = "") {
        if (!primaryDesktop || !view) return {error: "unavailable"}
        if (primaryDesktop.locked || view.locked) return {error: "locked"}
        if (pickerOpen || view.pickerBusy) return {error: "busy"}
        view.dismiss()
        const opened = !!item
        if (!opened || page) origin = view
        if (!opened) {
            active = true
            if (!item) {
                active = false
                return {error: "unavailable"}
            }
        }
        if (page && !item.form.showPage(page)) {
            if (!opened) active = false
            return {error: "invalid"}
        }
        if (opened) {
            if (task) tasks.switchTo(task)
            else item.requestActivate()
        }
        return {requested: "settings", page: item.form.page}
    }

    sourceComponent: Window {
        id: window
        readonly property alias form: form
        // The loader lives in a bar surface. A transient window is omitted
        // from the taskbar and follows its parent's visibility.
        transientParent: null
        flags: Qt.Window
        title: host.desktop.strings.t("themeSettings")
        color: K1.paper
        visible: !!host.primaryDesktop && !host.primaryDesktop.locked && !host.desktop.locked
        readonly property int availableWidth: Math.max(1, host.desktop.width - Style.space(24))
        readonly property int availableHeight: Math.max(1, host.desktop.height - Style.space(48))
        width: Math.min(availableWidth, form.preferredWidth)
        height: Math.min(availableHeight, form.preferredHeight)
        minimumWidth: Math.min(availableWidth, Style.space(360))
        minimumHeight: Math.min(availableHeight, Style.space(300))
        onClosing: close => {
            close.accepted = false
            if (!visible || host.pickerOpen) return
            if (form.modified && !active) host.present(host.desktop)
            form.dismiss()
        }

        // A Wayland surface has no global position. Ask for the current
        // position at activation because a floating move need not emit IPC.
        property var pending: null
        function pick(action, source) {
            const address = TaskModel.addressOf(host.task?.client)
            if (!address) {
                host.desktop.configure(action)
                return
            }
            const ticket = Quickshell.processId + "-" + (++host.pickSerial)
            pending = { action, source, ticket, page: form.page }
            fallback.restart()
            Hyprland.dispatch(`function()
                local w = hl.get_window("address:0x${address}")
                if w then
                    hl.dispatch(hl.dsp.event("luna-picker,${ticket}," .. w.at.x .. "," .. w.at.y))
                end
            end`)
        }
        function finishPick(x, y) {
            const request = pending
            fallback.stop()
            pending = null
            if (!request || !form.enabled || request.page !== form.page || !request.source?.visible) return
            const source = request.source
            const area = source.mapToItem(null, 0, 0, source.width, source.height)
            const cx = x + area.x + area.width / 2
            const cy = y + area.y + area.height / 2
            const view = host.desktops.find(d => d?.screen && cx >= d.screen.x && cy >= d.screen.y
                && cx < d.screen.x + d.screen.width && cy < d.screen.y + d.screen.height)
            const bounds = view ? Qt.rect(x + area.x - view.screen.x, y + area.y - view.screen.y,
                                          area.width, area.height) : null
            const target = view && !view.pickerBusy ? view : host.desktop
            target.configure(request.action, target === view ? bounds : null)
        }
        Timer {
            id: fallback
            interval: 96
            onTriggered: window.finishPick(NaN, NaN)
        }
        Connections {
            target: Hyprland
            enabled: !!window.pending
            function onRawEvent(event) {
                if (event.name !== "custom" || !event.data.startsWith("luna-picker,")) return
                const [, ticket, x, y] = event.data.split(",")
                if (ticket === window.pending?.ticket) window.finishPick(Number(x), Number(y))
            }
        }
        ThemeSettings {
            id: form
            anchors.fill: parent
            visible: host.showing
            enabled: visible && !host.pickerOpen
            onEnabledChanged: if (!enabled) window.pending = null
            onPageChanged: window.pending = null
            strings: host.desktop.strings
            widgets: host.desktop.widgets
            outputName: host.desktop.screen?.name ?? "primary"
            desktopGrid: host.desktop.iconGrid
            preferences: host.desktop.preferences
            onSortIcons: (key, descending) => host.desktop.sortIcons(key, descending)
            onChooseWallpaper: path => host.desktop.chooseWallpaper(path)
            onPick: (action, source) => { if (enabled) window.pick(action, source) }
            onConfigure: action => {
                if (action === "close") host.active = false
                else if (enabled) {
                    host.desktop.configure(action)
                    if (action === "installThemeUpdate") host.active = false
                }
            }
        }
    }
}
