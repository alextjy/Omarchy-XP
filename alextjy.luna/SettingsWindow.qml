pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons
import "TaskModel.js" as TaskModel

// The primary bar owns one editor. Keep the originating desktop for grid
// metrics and pickers, falling back to the primary output on disconnect.
Loader {
    id: host
    required property var primaryDesktop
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
    active: false
    onPrimaryDesktopChanged: if (!primaryDesktop) active = false
    onActiveChanged: if (!active) origin = null

    function present(view, page = "") {
        if (!primaryDesktop || !view) return {error: "unavailable"}
        if (primaryDesktop.locked || view.locked) return {error: "locked"}
        if (desktop.settingsPicker || view.settingsPicker || view.pickerBusy) return {error: "busy"}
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
        color: "#ece9d8"
        visible: !!host.primaryDesktop && !host.primaryDesktop.locked && !host.desktop.locked
        readonly property int availableWidth: Math.max(1, host.desktop.width - Style.space(24))
        readonly property int availableHeight: Math.max(1, host.desktop.height - Style.space(48))
        width: Math.min(availableWidth, form.preferredWidth)
        height: Math.min(availableHeight, form.preferredHeight)
        minimumWidth: Math.min(availableWidth, Style.space(360))
        minimumHeight: Math.min(availableHeight, Style.space(300))
        onClosing: close => {
            close.accepted = false
            if (!visible || host.desktop.settingsPicker) return
            if (form.modified && !active) host.present(host.desktop)
            form.dismiss()
        }

        ThemeSettings {
            id: form
            anchors.fill: parent
            visible: host.showing
            enabled: visible && !host.desktop.settingsPicker
            strings: host.desktop.strings
            widgets: host.desktop.widgets
            outputName: host.desktop.screen?.name ?? "primary"
            desktopGrid: host.desktop.iconGrid
            preferences: host.desktop.preferences
            onSortIcons: (key, descending) => host.desktop.sortIcons(key, descending)
            onChooseWallpaper: path => host.desktop.chooseWallpaper(path)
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
