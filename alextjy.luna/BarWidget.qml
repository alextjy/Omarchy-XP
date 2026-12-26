pragma ComponentBehavior: Bound
import QtQuick
import QtQml.Models
import Quickshell.Wayland
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell
import qs.Commons
import qs.Ui
import "TouchOptions.js" as TouchOptions
import "TaskModel.js" as TaskModel
import "McpOptions.js" as Mcp
import "../k1/qml/Tokens.js" as K1

BarWidget {
    id: root
    moduleName: "alextjy.luna"
    readonly property bool acceptsUnderFullscreen: true

    // The right instance paints behind Omarchy's own tray and clock.
    readonly property bool tray: setting("tray", false)
    readonly property bool fullBar: setting("taskbar", false) && !vertical
    readonly property int inset: fullBar ? Style.space(K1.gap) : 0
    readonly property int startWidth: vertical ? barSize : Math.max(Style.space(100), label.implicitWidth + Style.space(56))
    readonly property var barWindow: root.QsWindow.window
    readonly property var trayWidget: fullBar && bar && typeof bar.moduleWidgets === "function"
        ? bar.moduleWidgets(moduleName).find(item => item.tray && item.barWindow === barWindow) : null
    // The tray moves when the user reveals a drawer. Follow the actual
    // section position, including its ancestors' layout changes.
    readonly property real trayEdge: {
        if (!trayWidget) return Screen.width - Style.space(300)
        let x = 0
        for (let item = trayWidget; item; item = item.parent) x += item.x
        return x
    }
    property bool menuOpen: false
    readonly property var firstBar: fullBar ? bar?.moduleWidgets(moduleName).find(widget => widget.fullBar) : null
    readonly property bool primary: firstBar === root
    readonly property var places: firstBar?.localPlaces ?? desktopPlaces
    readonly property alias localPlaces: desktopPlaces
    readonly property var options: firstBar?.localOptions ?? preferences
    readonly property alias localOptions: preferences
    readonly property alias localWidgets: widgetService
    readonly property alias localSettings: settingsWindow
    readonly property alias localDesktop: desktop.item
    readonly property bool widgetMetrics: !!desktop.item?.widgetMetrics
    readonly property bool widgetGpu: !!desktop.item?.widgetGpu
    readonly property var widgetConsumers: primary ? bar.moduleWidgets(moduleName).filter(w => w.widgetMetrics) : []
    readonly property bool resourceVisible: options.resourceOptions.enabled
        && tasks.item?.monitor?.lastIpcObject?.dpmsStatus !== false
        && ((resources.visible && !underFullscreen && !bar?.barHidden) || !!desktop.item?.resourceSettingsVisible)
    readonly property bool resourceRequested: primary && bar.moduleWidgets(moduleName).some(w => w.resourceVisible)
    readonly property alias localUpdates: updateStatus
    readonly property alias localTasks: tasks.item
    readonly property var systemTray: fullBar ? findTray(barWindow?.contentItem) : null
    readonly property var shellRoot: systemTray?.bar?.shell ?? null
    readonly property var appLibrary: shellRoot?.appLibrary ?? null

    Component {
        id: controlRequest
        FileView {
            printErrors: false
            blockAllReads: true
        }
    }

    ShellIpc {
        id: lunaIpc
        target: root.primary ? "alextjy.luna" : ""
        function ping(): string { return "ok" }
        function control(request: string): string {
            if (!root.primary || root.bar?.sessionLocked !== false)
                return JSON.stringify({error: "locked"})
            try {
                if (!/^luna-request-[a-z0-9_]{8,64}$/.test(request)) return JSON.stringify({error: "invalid"})
                const path = Quickshell.env("XDG_RUNTIME_DIR") + "/" + request
                const file = controlRequest.createObject(root, {path})
                let data
                try {
                    data = JSON.parse(file.text())
                } finally {
                    file.destroy()
                }
                if (data.version !== 1) return JSON.stringify({error: "version"})
                if (!data.instance || Quickshell.env("HYPRLAND_INSTANCE_SIGNATURE") !== data.instance)
                    return JSON.stringify({error: "session"})
                if (data.status) return JSON.stringify({version: 1, ready: preferences.ready,
                    display: Quickshell.env("WAYLAND_DISPLAY"), instance: Quickshell.env("HYPRLAND_INSTANCE_SIGNATURE")})
                if (data.nearby)
                    return JSON.stringify(phoneControl.run(data.nearby, data.arguments))
                if (data.remote)
                    return JSON.stringify(remote.run(data.remote, data.arguments))
                if (data.menu)
                    return JSON.stringify(startPopup.item?.menuModel.control(data) ?? {error: "unavailable"})
                if (data.selection)
                    return JSON.stringify(selection.item?.control(data) ?? {error: "unavailable"})
                if (data.notifications)
                    return JSON.stringify(root.controlNotifications(data))
                if (data.clipboard === "sources")
                    return JSON.stringify(shelfClipboard.item?.sources() ?? {error: "unavailable"})
                if (data.phoneShelf)
                    return JSON.stringify(shelfClipboard.item?.phone.run(data.phoneShelf, data.enabled, data.pairing) ?? {error: "unavailable"})
                if (typeof data.pauseViewer === "boolean") {
                    if (!viewer.item?.setPaused(data.pauseViewer)) return JSON.stringify({error: "unavailable"})
                    return JSON.stringify({paused: viewer.item.paused})
                }
                if (data.history) {
                    const history = viewer.item?.frozen ? viewer.item.reading.timeline : sampler.item?.history
                    if (!history?.length) return JSON.stringify({error: "unavailable"})
                    const cutoff = history[history.length - 1].time - data.history * 60000
                    return JSON.stringify({items: history.filter(sample => sample.time >= cutoff),
                        interval: sampler.item.interval, paused: sampler.item.paused})
                }
                if (data.tray) {
                    const tray = root.systemTray
                    if (!tray?.allItems || !tray.pinnedIds || !tray.hiddenIds || typeof tray.persistTrayState !== "function")
                        return JSON.stringify({error: "version"})
                    const items = tray.allItems.map(item => ({id: String(item.id || ""), title: item.title}))
                    if (data.tray === "list")
                        return JSON.stringify({items, pinned: tray.pinnedIds, hidden: tray.hiddenIds, open: tray.drawerOpen})
                    if (data.tray === "drawer" && typeof data.open === "boolean") {
                        if (tray.managePopupOpen || tray.trayMenuOpen) tray.close()
                        tray.expanded = data.open
                        return JSON.stringify({requested: data.open})
                    }
                    if (!data.id || !["pinned", "hidden", "drawer"].includes(data.state)
                            || !(items.some(item => item.id === data.id)
                            || tray.pinnedIds.includes(data.id) || tray.hiddenIds.includes(data.id)))
                        return JSON.stringify({error: "invalid"})
                    const pinned = tray.pinnedIds.filter(id => id !== data.id)
                    const hidden = tray.hiddenIds.filter(id => id !== data.id)
                    if (data.state === "pinned") pinned.push(data.id)
                    if (data.state === "hidden") hidden.push(data.id)
                    tray.persistTrayState(pinned, hidden)
                    return JSON.stringify({requested: data.state})
                }
                if (data.desktop === "action") {
                    if (data.action === "start") lunaIpc.start()
                    else if (Object.keys(TouchOptions.systemActions).includes(data.action))
                        Hyprland.dispatch('hl.dsp.global("omarchy:' + TouchOptions.systemActions[data.action] + '")')
                    else return JSON.stringify({error: "unknown"})
                    return JSON.stringify({requested: data.action})
                }
                if (data.desktop === "resource" && data.viewer === true) {
                    if (!viewer.available) return JSON.stringify({error: "unavailable"})
                    preferences.showResourceViewer()
                    return JSON.stringify({requested: "viewer"})
                }
                if (data.desktop === "settings")
                    return JSON.stringify(desktop.item?.showSettings(data.page) ?? {error: "unavailable"})
                if (data.desktop) {
                    const view = desktop.item
                    if (!view?.iconGrid.ready) return JSON.stringify({error: "unavailable"})
                    if (data.desktop === "icons") return JSON.stringify({
                        icons: view.icons.map(item => ({key: item.key, name: item.name, path: item.path || item.link,
                            system: item.system, app: item.entry?.id, position: view.iconGrid.layout.storedCells[item.key]})),
                        columns: view.iconGrid.horizontal, rows: view.iconGrid.vertical
                    })
                    if (data.desktop === "shortcuts") return JSON.stringify(view.controlShortcuts(data))
                    if (data.desktop === "open") {
                        const icon = view.icons.find(item => item.key === data.key)
                        if (!icon) return JSON.stringify({error: "unknown"})
                        view.activate(icon)
                        return JSON.stringify({requested: icon.key})
                    }
                    if (data.desktop === "refresh") {
                        view.refresh()
                        return JSON.stringify({requested: "refresh"})
                    }
                    if (data.desktop === "resource") {
                        const app = preferences.resourceOptions.app
                        if (!app) return JSON.stringify({error: "unavailable"})
                        view.launchResource()
                        return JSON.stringify({requested: app})
                    }
                    if (data.desktop === "launch") {
                        const entry = DesktopEntries.applications.values.find(app => app.id === data.id)
                        if (!entry) return JSON.stringify({error: "unknown"})
                        view.launch(entry)
                        return JSON.stringify({requested: data.id})
                    }
                    return JSON.stringify({error: "unknown"})
                }
                const canSwitch = !!inputService.item?.active && preferences.inputStatus.sources.length > 0
                if (data.input === "list") return JSON.stringify(Object.assign({}, preferences.inputStatus, {
                    enabled: preferences.inputOptions.enabled, available: canSwitch
                }))
                if (["next", "previous", "last", "show"].includes(data.input)
                        || preferences.inputStatus.sources.some(source => source.value === data.input)) {
                    if (!canSwitch)
                        return JSON.stringify({error: "unavailable"})
                    preferences.inputCommand(data.input)
                    return JSON.stringify({requested: data.input})
                }
                return JSON.stringify(preferences.control(data, desktop.item))
            } catch (error) {
                return JSON.stringify({error: "invalid"})
            }
        }
        function mcp(request: string): string {
            const locked = !root.primary || root.bar?.sessionLocked !== false
            return JSON.stringify(Mcp.handle(preferences, locked, request, desktop.item, {
                WAYLAND_DISPLAY: Quickshell.env("WAYLAND_DISPLAY"),
                HYPRLAND_INSTANCE_SIGNATURE: Quickshell.env("HYPRLAND_INSTANCE_SIGNATURE")
            }))
        }
        function sound(name: string): void {
            sounds.item?.play(name)
        }
        function appImageShortcut(id: string, action: string): string {
            if (!/^luna-appimage-[a-f0-9]{32}$/.test(id) || !desktop.item) return "error"
            if (action === "status") return desktop.item.shortcuts.includes(id) ? "yes" : "no"
            if (action !== "add" && action !== "remove") return "error"
            const added = action === "add" ? [id] : []
            const removed = action === "remove" ? [id] : []
            return desktop.item.editShortcuts(added, removed) ? "ok" : "error"
        }
        function start(): void {
            root.toggleStart(Hyprland.focusedMonitor?.name)
        }
        function popclip(): void {
            selection.item?.control({selection: "show"})
        }
        function shelf(): void {
            const widgets = root.bar.moduleWidgets(root.moduleName)
            const output = widgets.find(item => item.fullBar && item.barWindow?.screen?.name === Hyprland.focusedMonitor?.name)
            const widget = output ?? root
            widget.edgeShelf?.toggle()
        }
    }

    function toggleStart(screen) {
        const widgets = bar.moduleWidgets(moduleName)
        const widget = widgets.find(item => item.fullBar && item.barWindow?.screen?.name === screen) ?? root
        if (!widget.bar?.sessionLocked) widget.menuOpen = !widget.menuOpen
    }

    function controlNotifications(data) {
        const service = shellRoot?.services?.["omarchy.notifications"]
        if (data.notifications === "list" && data.history) {
            if (typeof service?.currentHistory !== "function") return {error: "version"}
            const items = service.currentHistory().map(row => ({
                app: row.app, summary: row.summary, body: row.body, time: row.ts
            }))
            return {items}
        }
        if (!service?.layout?.decks || typeof service.deedsFor !== "function") return {error: "version"}
        const items = []
        for (const deck of service.layout.decks) {
            for (const row of deck.rows) {
                const id = String(row.key)
                const deeds = service.deedsFor(id)
                const revision = Qt.md5(JSON.stringify([id, row.app, row.summary, row.body, deeds, row.execArgv, row.execActions]))
                const buttons = deeds.map((item, index) => ({index, kind: item.kind, label: item.label}))
                items.push({id, revision, app: row.app, summary: row.summary, body: row.body, buttons})
            }
        }
        if (data.notifications === "list") return {items}
        const item = items.find(row => row.id === data.id && row.revision === data.revision)
        if (!item) return {error: "conflict"}
        if (data.notifications === "close") service.closeToast(item.id, "dismissed", true)
        else if (data.notifications !== "activate" || data.confirm !== true) return {error: "invalid"}
        else if (data.button === undefined) service.activate(item.id, true)
        else if (!item.buttons[data.button] || !service.runDeed(item.id, data.button)) return {error: "invalid"}
        return {requested: item.id}
    }

    DesktopLocations {
        id: desktopPlaces
        active: root.primary
        onOpenBroadband: {
            const existing = focusBroadband.panel
            if (!existing) Util.execArgv([desktopPlaces.explorer, "--mihomo"])
            else if (existing.minimized || !existing.window.activated) tasks.item.switchTo(existing)
            focusBroadband.restart()
        }
        onOpenNetwork: settings => {
            const existing = tasks.item?.liveOrder.find(item => item.window.appId === "luna-tailscale")
            if (existing && (existing.minimized || !existing.window.activated)) tasks.item.switchTo(existing)
            if (!existing || settings)
                Util.execArgv([desktopPlaces.explorer, settings ? "--tailscale-settings" : "--tailscale"])
        }
    }

    // Once the window appears or leaves the minimized workspace, the shorter
    // interval lets the desktop release keyboard focus before we request it.
    Timer {
        id: focusBroadband
        readonly property var panel: root.primary
            ? tasks.item?.liveOrder.find(item => item.window.appId === "luna-mihomo") : null
        readonly property bool ready: !!panel && !panel.minimized
        interval: ready ? 50 : 3000
        onTriggered: if (ready) tasks.item.dispatchAtPointer(['hl.dsp.focus({ window = "class:^luna-mihomo$" })'])
    }

    UpdateStatus {
        id: updateStatus
        active: root.primary
        locked: !!root.bar?.sessionLocked
        autoUpdateAppImages: root.options.ready && root.options.autoUpdateAppImages
        minutes: root.options.updateInterval
        program: desktopPlaces.explorer
    }

    ThemeUpdates {
        id: releases
        active: root.primary && preferences.ready && !!root.barWindow && !root.bar?.sessionLocked
        minutes: preferences.themeUpdateMinutes
    }

    Loader {
        id: sounds
        active: root.primary && root.options.eventSounds
        sourceComponent: SystemSounds { shell: root.shellRoot }
    }

    Loader {
        id: cablePopup
        active: root.primary && root.options.cablePeek && !!root.barWindow && !root.bar?.sessionLocked
        sourceComponent: CablePeek {
            screen: root.barWindow?.screen ?? null
            preferences: root.options
            strings: translations
            fullscreen: root.underFullscreen
        }
    }

    WidgetService {
        id: widgetService
        primary: root.primary
        locked: !!root.bar?.sessionLocked
        strings: translations
        updateStatus: root.localUpdates
    }

    NearbyControl {
        id: phoneControl
        host: preferences
        locked: !root.primary || root.bar?.sessionLocked !== false
    }

    RemoteControl {
        id: remote
        locked: !root.primary || root.bar?.sessionLocked !== false || !preferences.ready
        taskbar: tasks.item
        desktopView: desktop.item
        output: Hyprland.focusedMonitor?.name || root.barWindow?.screen?.name || ""
    }

    LunaPreferences {
        id: preferences
        nearbyControl: phoneControl
        remoteControl: remote
        iconGrid: desktop.item?.iconGrid ?? null
        themeUpdater: releases
        path: root.primary ? I18n.configHome + "/omarchy/luna-settings.json" : ""
        strings: translations
        onPreviewSound: sounds.item?.play("dialog-information")
        onShowResourceViewer: {
            if (!viewer.available) return
            if (!viewer.active) {
                viewer.active = true
                return
            }
            if (viewer.task) tasks.item.switchTo(viewer.task)
        }
        onWindowConfigChanged: Qt.callLater(root.syncWindows)
        onHotCornerConfigChanged: Qt.callLater(root.syncWindows)
        onTouchConfigChanged: Qt.callLater(root.syncTouch)
        onTouchpadConfigChanged: Qt.callLater(root.syncTouchpad)
        onReadyChanged: if (ready) Qt.callLater(root.syncTouchpad)
    }

    Loader {
        id: sampler
        active: root.primary && !!root.barWindow && !root.bar?.sessionLocked
            && (preferences.resourceOptions.enabled || viewer.active || root.widgetConsumers.length > 0)
        sourceComponent: ResourceSampler {
            preferences: root.options
            barRequested: root.resourceRequested
            viewing: viewer.active
            suspended: viewer.suspended
            chartRequested: root.widgetConsumers.length > 0
            gpuRequested: root.widgetConsumers.some(w => w.widgetGpu)
            savingPower: widgetService.savingPower && !root.resourceRequested && !detailed
            paused: viewer.item?.paused ?? false
            previewing: root.bar.moduleWidgets(root.moduleName).some(widget => widget.resourceVisible && widget.showingResources)
        }
        onActiveChanged: if (!active) preferences.resourceSample = {}
    }

    Loader {
        id: viewer
        readonly property var task: item ? tasks.item?.liveOrder.find(row => row.window.title === item.title
            && row.window.appId === "org.quickshell") : null
        readonly property bool suspended: TaskModel.offscreen(task)
        readonly property bool available: root.primary && !!root.barWindow && !root.bar?.sessionLocked
        active: false
        onAvailableChanged: if (!available) active = false
        sourceComponent: ResourceViewer {
            preferences: root.options
            suspended: viewer.suspended
            strings: translations
            appLibrary: root.appLibrary
            onDismiss: viewer.active = false
            onSettings: desktop.item?.showSettings("resourceTab")
        }
    }

    SettingsWindow {
        id: settingsWindow
        primaryDesktop: root.primary ? desktop.item : null
        desktops: root.primary ? root.bar.moduleWidgets(root.moduleName)
            .filter(widget => widget.fullBar && widget.localDesktop).map(widget => widget.localDesktop) : []
        tasks: tasks.item
    }

    Loader {
        id: inputService
        active: root.primary && !root.bar?.sessionLocked && (preferences.inputOptions.enabled || preferences.inputConfiguring)
        sourceComponent: InputSources { preferences: root.options }
        onActiveChanged: if (!active) preferences.inputStatus = {sources: [], current: ""}
    }
    readonly property string inputConfig: inputService.active && !preferences.inputConfiguring ? preferences.inputConfig : "{}"
    onInputConfigChanged: Qt.callLater(syncInput)
    function syncInput() {
        if (windowsReady)
            Hyprland.dispatch("function() if hl.plugin.luna and hl.plugin.luna.input then hl.plugin.luna.input("
                + inputConfig + ") end end")
    }
    function syncTouchpad() {
        if (windowsReady && preferences.ready)
            Hyprland.dispatch("function() if _G.luna_touchpad then _G.luna_touchpad("
                + preferences.touchpadConfig + ") end end")
    }

    readonly property bool windowsReady: primary && !!Hyprland.focusedMonitor
    readonly property bool selectionBlocked: !!bar?.activePopout || !!desktop.item?.mode || !!frameControls.item?.visible
        || !!edgeShelf?.opened
    Loader {
        id: selection
        active: root.windowsReady && preferences.ready && !!root.barWindow && !root.bar?.sessionLocked && !root.overviewOpen
            && !root.bar.moduleWidgets(root.moduleName).some(widget => widget.fullBar && widget.selectionBlocked)
        sourceComponent: SelectionBar {
            strings: translations
            options: preferences.selection
            explorer: desktopPlaces.explorer
            onSettings: output => {
                const target = root.bar.moduleWidgets(root.moduleName).find(widget =>
                    widget.fullBar && widget.barWindow?.screen?.name === output)
                const widget = target ?? root
                widget.openSelectionSettings()
            }
        }
    }
    function openSelectionSettings() {
        if (desktop.item) desktop.item.showSettings("clipTab")
    }
    readonly property string selectionConfig: [selection.active && preferences.selection.automatic,
        preferences.selection.hold && preferences.selection.items.includes("paste"),
        !!shelfClipboard.item?.manager].join(",")
    onSelectionConfigChanged: Qt.callLater(syncSelection)
    function syncSelection() {
        if (windowsReady)
            Hyprland.dispatch('function() if hl.plugin.luna and hl.plugin.luna.selection then hl.plugin.luna.selection("configure",'
                + selectionConfig + ') end end')
    }
    function syncWindows() {
        if (windowsReady)
            Hyprland.dispatch("function() if hl.plugin.luna and hl.plugin.luna.configure then hl.plugin.luna.configure("
                + preferences.windowConfig + ", _G.omarchy_default_bindings ~= false, " + preferences.hotCornerConfig + ") end end")
    }
    function syncTouch() {
        if (windowsReady)
            Hyprland.dispatch("function() if hl.plugin.luna and hl.plugin.luna.touch then hl.plugin.luna.touch("
                + preferences.touchConfig + ") end end")
    }
    onWindowsReadyChanged: if (windowsReady) {
        Qt.callLater(syncSelection)
        Qt.callLater(syncWindows)
        Qt.callLater(syncTouch)
        Qt.callLater(syncInput)
        Qt.callLater(syncTouchpad)
    }
    Connections {
        target: Hyprland
        enabled: root.primary
        function onRawEvent(event) {
            if ((event.name === "openlayer" || event.name === "closelayer") && event.data === "luna-expose" && overview.item)
                overview.item.mapped = event.name === "openlayer"
            if (event.name === "configreloaded") {
                overview.item?.dismiss()
                Qt.callLater(root.syncSelection)
                Qt.callLater(root.syncWindows)
                Qt.callLater(root.syncTouch)
                Qt.callLater(root.syncInput)
                preferences.touchpadStatus = null
                Qt.callLater(root.syncTouchpad)
            }
            if (event.name === "custom" && event.data === "luna-touchpad-devices") {
                Qt.callLater(root.syncTouchpad)
                return
            }
            if (event.name === "custom" && event.data.startsWith("luna-touchpad,")) {
                try {
                    preferences.touchpadStatus = JSON.parse(event.data.slice("luna-touchpad,".length))
                } catch (error) {
                    preferences.touchpadStatus = null
                }
                return
            }
            if (event.name !== "custom" || root.bar?.sessionLocked) return
            if (event.data.startsWith("luna-shelf,")) {
                const [, address, text, image, plain] = event.data.split(",")
                const client = address && Hyprland.toplevels.values.find(item => TaskModel.addressOf(item) === address)
                const appId = client?.wayland?.appId || client?.lastIpcObject?.class || ""
                const name = tasks.item?.entryFor({appId})?.name
                shelfClipboard.item?.offered({appId, name}, text === "true", image === "true", plain === "true")
                return
            }
            if (event.data.startsWith("luna-expose,")) {
                const [, action, monitor] = event.data.split(",")
                overview.item?.handle(action, monitor || Hyprland.focusedMonitor?.name)
                return
            }
            if (event.data === "luna-start") {
                lunaIpc.start()
                return
            }
            if (event.data.startsWith("luna-start,")) {
                root.toggleStart(event.data.slice("luna-start,".length))
                return
            }
            if (!preferences.touchEnabled) return
            const match = /^luna-touch,(\d+),(\d+)$/.exec(event.data)
            if (!match) return
            const rule = preferences.touchRule(match[1], match[2])
            if (!rule) return
            if (rule.action === "start") lunaIpc.start()
            if (rule.action === "launchApp") desktop.item?.launch(DesktopEntries.byId(rule.value))
            if (rule.action === "runScript") Util.execArgv(["bash", "--", rule.value])
        }
    }

    implicitHeight: barSize
    implicitWidth: tray ? Style.space(13) : startWidth - inset

    function close() {
        menuOpen = false
    }

    function openPanel(name) {
        close()
        const appId = "luna-" + name
        const existing = tasks.item?.liveOrder.find(item => item.window.appId === appId)
        if (!existing) {
            Util.execArgv([root.places.explorer, "--" + name])
            return
        }
        if (existing.minimized || !existing.window.activated) tasks.item.switchTo(existing)
        focusPanel.appId = appId
        focusPanel.restart()
    }

    // Restoring the workspace can leave keyboard focus on the desktop
    // under the pointer. Focus the prompt after the menu has released it.
    Timer {
        id: focusPanel
        property string appId
        interval: 50
        onTriggered: Hyprland.dispatch('hl.dsp.focus({ window = "class:^' + appId + '$" })')
    }

    onMenuOpenChanged: {
        taskbarTip.dismiss()
        if (menuOpen) bar?.requestPopout(root)
        else bar?.releasePopout(root)
    }

    // The bar supplies the same theme ink to its buttons and popup bodies.
    // Tint just the visible WidgetButtons on this surface. Separate popup
    // windows and full-colour application icons keep their own palettes.
    function barButtons(item) {
        if (item instanceof WidgetButton) return [item]
        const result = []
        for (const child of item.children) {
            if (child !== root && child !== tasks) result.push(...barButtons(child))
        }
        return result
    }

    Instantiator {
        // The shell reparents existing buttons when switching layouts.
        // Wait for their final slots and keep one binding per button.
        model: ScriptModel {
            readonly property var buttons: root.fullBar && root.barWindow
                ? root.barButtons(root.barWindow.contentItem) : []
            function sync() { values = buttons }
            onButtonsChanged: Qt.callLater(sync)
        }
        delegate: QtObject {
            id: barInk
            required property var modelData
            readonly property var clock: modelData?.parent?.moduleName === "omarchy.clock"
                ? modelData.parent : null
            property Item action: Item {
                parent: barInk.modelData
                anchors.fill: parent
                visible: !!parent && !parent.concealed && !root.bar?.sessionLocked
                Accessible.role: parent?.pressable ? Accessible.Button : Accessible.StaticText
                Accessible.name: {
                    const module = parent?.parent?.moduleName
                    if (module === "omarchy.audio") return translations.t("cableVolume")
                    if (module === "omarchy.network") return translations.t("resource.network")
                    if (module === "omarchy.monitor") return I18n.t("monitor.display")
                    if (module === "omarchy.agents") return I18n.t("agents.title")
                    if (!parent?.tooltipText && parent?.iconLabel && module) return module
                    return parent?.tooltipText || parent?.labelText || parent?.text || ""
                }
                Accessible.description: parent?.tooltipText && parent.tooltipText !== Accessible.name
                    ? parent.tooltipText : ""
                Accessible.ignored: !visible || !parent?.interactive || !Accessible.name
                    || parent === drawer.item?.original
                Accessible.onPressAction: {
                    if (visible && enabled && !Accessible.ignored && parent.pressable)
                        parent.triggerPress(Qt.LeftButton)
                }
            }
            property Binding dateTip: Binding {
                target: barInk.clock ? barInk.modelData : null
                property: "tooltipText"
                value: barInk.clock?.displayDate?.toLocaleDateString(Qt.locale(I18n.formatLocale), Locale.LongFormat) ?? ""
            }
            property Binding foreground: Binding { target: barInk.modelData; property: "foreground"; value: K1.paper }
            property Binding active: Binding { target: barInk.modelData; property: "activeColor"; value: K1.paper }
            property Binding press: Binding { target: barInk.modelData; property: "pressScale"; value: 1 }
        }
    }

    function findTray(item) {
        if (!item || item === root || item === tasks) return null
        if (item instanceof BarWidget && item.moduleName === "omarchy.tray" && "drawerOpen" in item) return item
        for (const child of item.children) {
            const tray = findTray(child)
            if (tray) return tray
        }
        return null
    }

    Loader {
        id: drawer
        parent: root.barWindow?.contentItem ?? root
        active: root.fullBar && !!root.barWindow
        width: parent.width
        height: root.height
        z: 2
        sourceComponent: Item {
            readonly property alias original: trayButton.original
            TrayButton {
                id: trayButton
                tooltip: taskbarTip
                tray: root.systemTray
                autoHide: root.options.autoHideTray
                strings: translations
                locked: !!root.bar?.sessionLocked
            }
        }
    }

    TipWindow {
        id: taskbarTip
        screen: root.barWindow?.screen ?? null
        locked: !!root.bar?.sessionLocked
    }

    LunaFonts { id: xpFonts }
    Binding {
        target: Style
        property: "fontFamily"
        value: xpFonts.family
        when: root.primary
    }

    PanelStyle {
        preferences: root.options
        locked: !!root.bar?.sessionLocked
        barContent: root.barWindow?.contentItem ?? null
        panelLoaders: root.primary ? root.shellRoot?.panelLoaders : null
        opened: root.fullBar && !!root.bar?.activePopout && !root.menuOpen
    }

    NotificationStyle {
        strings: translations
        barWindow: root.barWindow
        cableHeight: cablePopup.item?.visible && !cablePopup.item.left ? cablePopup.item.height : 0
        service: root.fullBar && root.bar?.position === "bottom"
            ? root.shellRoot?.services?.["omarchy.notifications"] ?? null : null
    }

    LunaTranslations {
        id: translations
        directory: Qt.resolvedUrl("i18n")
    }

    Image {
        visible: root.fullBar
        x: -root.inset
        width: root.Screen.width
        height: root.height
        source: "../k1/controls/bar.png"
    }

    BorderImage {
        visible: root.tray && !root.vertical
        y: Style.space(4)
        width: root.Screen.width
        height: root.height - y
        border.left: 25
        border.right: 10
        source: "../k1/controls/tray.png"
    }

    BorderImage {
        id: start
        visible: !root.tray
        x: -root.inset
        width: root.startWidth
        height: root.height
        source: root.menuOpen || mouse.containsPress ? "../k1/controls/start-down.png"
              : mouse.containsMouse ? "../k1/controls/start-hot.png" : "../k1/controls/start-normal.png"
        border.left: 6
        border.right: root.vertical ? 8 : 52

        Image {
            anchors.verticalCenter: parent.verticalCenter
            x: root.vertical ? (parent.width - width) / 2 : Style.space(K1.gap)
            source: "art/omarchy.png"
            mipmap: true
            width: Math.min(Style.space(K1.pad), parent.height)
            height: width
            fillMode: Image.PreserveAspectFit
        }

        Text {
            id: label
            Accessible.ignored: true
            visible: !root.vertical
            anchors.verticalCenter: parent.verticalCenter
            x: Style.space(36)
            text: translations.t("start")
            textFormat: Text.PlainText
            font.family: xpFonts.family
            font.pixelSize: Style.space(K1.heading)
            font.italic: true
            font.bold: true
            color: K1.paper
            style: Text.Raised
            styleColor: K1.warmInk
        }

        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            Accessible.role: Accessible.Button
            Accessible.name: label.text
            Accessible.expandable: true
            Accessible.expanded: root.menuOpen
            Accessible.onToggleAction: activate()
            Accessible.onPressAction: activate()
            function activate() {
                if (!visible || !enabled || root.bar?.sessionLocked) return
                taskbarTip.dismiss(start)
                root.menuOpen = !root.menuOpen
            }
            onEntered: if (!root.menuOpen && !pressed) taskbarTip.showButton(start, translations.t("startTip"))
            onExited: taskbarTip.dismiss(start)
            onPressed: taskbarTip.dismiss(start)
            onClicked: activate()
        }
    }

    // Follow the tray drawer, leaving room for the language switcher and
    // at least one workspace, task button and the taskbar paging arrows.
    Loader {
        id: resources
        parent: root.barWindow?.contentItem ?? root
        active: tasks.active && root.options.resourceOptions.enabled && !root.bar?.sessionLocked
        visible: active && root.visible && width > 0
        x: Math.floor(root.trayEdge) - width
        height: root.height
        z: 2
        sourceComponent: ResourceMonitor {
            preferences: root.options
            strings: translations
            tooltip: taskbarTip
            availableWidth: Math.floor(root.trayEdge) - root.startWidth - Style.space(90)
                - (language.requested ? language.width + Style.space(K1.tight) : 0)
            onActivated: {
                root.close()
                desktop.item?.launchResource()
            }
            onContextRequested: position => {
                root.close()
                desktop.item?.showMenu("resources", null, Qt.point(position, desktop.item.height))
            }
        }
    }
    readonly property bool showingResources: !!resources.item?.previewVisible
    readonly property real resourceEdge: resources.visible ? resources.x : trayEdge

    Rectangle {
        id: language
        parent: root.barWindow?.contentItem ?? root
        readonly property bool requested: root.fullBar && root.visible && !root.bar?.sessionLocked
            && root.options.inputOptions.enabled && root.options.inputOptions.taskbar && !!root.options.inputSource
        visible: requested && x > root.startWidth
        height: Math.min(root.height, Style.space(21))
        width: Math.max(height, languageCode.implicitWidth + Style.space(K1.gap))
        x: root.resourceEdge - width - Style.space(K1.tight)
        y: Math.round((root.height - height) / 2) + 1
        z: 2
        color: switchInput.pressed ? K1.ink : switchInput.containsMouse ? K1.blue : K1.lockBlue
        border.color: switchInput.containsMouse ? K1.active : K1.railBorder
        Accessible.role: Accessible.Button
        Accessible.name: root.options.inputSource?.label || languageCode.text
        Accessible.description: translations.t("input.next")
        Accessible.onPressAction: if (visible && enabled) changeSource("next")
        Accessible.onIncreaseAction: if (visible && enabled) changeSource("next")
        Accessible.onDecreaseAction: if (visible && enabled) changeSource("previous")
        function changeSource(direction) {
            taskbarTip.dismiss(language)
            root.options.inputCommand(direction)
        }
        Text {
            id: languageCode
            Accessible.ignored: true
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: root.options.inputSource?.short ?? ""
            color: K1.paper
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            font.bold: true
        }
        MouseArea {
            id: switchInput
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onEntered: taskbarTip.showButton(language, root.options.inputSource?.label ?? "")
            onExited: taskbarTip.dismiss(language)
            onPressed: taskbarTip.dismiss(language)
            onClicked: event => language.changeSource(event.button === Qt.RightButton ? "previous" : "next")
        }
    }

    // Omarchy puts a drag handle above every widget. Place the window
    // buttons directly in the bar surface so a drag only moves a window.
    Loader {
        id: tasks
        parent: root.barWindow?.contentItem ?? root
        active: root.fullBar && !!root.barWindow
        visible: active && root.visible
        x: root.startWidth
        z: 1
        width: Math.max(0, (language.visible ? language.x : root.resourceEdge) - x)
        height: root.height
        sourceComponent: Tasks {
            primaryTasks: root.firstBar?.localTasks ?? null
            strings: translations
            enabled: !root.bar?.sessionLocked
            appLibrary: root.appLibrary
            languageWidth: language.visible ? language.width : 0
            previewsEnabled: !root.bar?.sessionLocked && !root.bar?.activePopout
                && !frameControls.item?.visible && !root.firstBar?.overviewOpen
            onLaunchRequested: entry => desktop.item?.launch(entry)
            onContextRequested: root.close()
        }
    }

    readonly property bool overviewOpen: !!overview.item?.activeSession
    readonly property alias edgeShelf: shelfWindow.item
    readonly property alias localClipboard: shelfClipboard.item
    Loader {
        id: shelfClipboard
        active: root.primary && preferences.ready && root.bar?.sessionLocked === false
            && preferences.shelf.enabled && preferences.shelf.items.includes("clipboard")
        sourceComponent: ShelfClipboard {
            id: clips
            manager: root.shellRoot?.panelLoaders?.["omarchy.clipboard"]?.item ?? null
            selection: preferences.selection
            phone: PhoneClipboard {
                available: shelfClipboard.active && !!clips.manager?.historyLoaded
            }
        }
    }
    Loader {
        id: shelfWindow
        active: root.fullBar && !!root.barWindow
        sourceComponent: EdgeShelf {
            screen: root.barWindow?.screen ?? null
            options: root.options.shelf
            strings: translations
            locations: root.places
            clipboard: root.firstBar?.localClipboard ?? null
            blocked: !root.options.ready || !!root.bar?.sessionLocked || !!root.firstBar?.overviewOpen || !!root.bar?.activePopout
                || !!desktop.item?.mode || !!frameControls.item?.visible
            onSettings: if (desktop.item) desktop.item.showSettings("shelfTab")
        }
    }
    Loader {
        id: overview
        active: root.primary && !!tasks.item && !root.bar?.sessionLocked
        sourceComponent: Expose {
            taskbar: tasks.item
            strings: translations
            background: root.shellRoot?.services?.["omarchy.background"] ?? null
            onOpening: {
                for (const widget of root.bar.moduleWidgets(root.moduleName)) {
                    if (widget.fullBar) widget.bar?.activePopout?.close()
                }
                taskbarTip.dismiss()
            }
        }
    }

    Loader {
        id: desktop
        active: tasks.active
        sourceComponent: Desktop {
            widgets: root.firstBar?.localWidgets ?? widgetService
            settingsWindow: root.firstBar?.localSettings ?? null
            appLibrary: root.appLibrary
            shelf: root.edgeShelf
            primary: root.primary
            preferences: root.options
            backgroundService: root.shellRoot?.services?.["omarchy.background"] ?? null
            covered: root.underFullscreen
            locations: root.places
            onOpenUpdates: root.openPanel("updates")
            screen: root.barWindow?.screen ?? null
            strings: translations
            locked: root.bar?.sessionLocked !== false
        }
    }

    Loader {
        id: frameControls
        active: tasks.active
        sourceComponent: FrameControls {
            screen: root.barWindow?.screen ?? null
            strings: translations
            preferences: root.options
            locked: !!root.bar?.sessionLocked || !!root.firstBar?.overviewOpen
        }
    }

    Loader {
        id: startPopup
        active: !root.tray && !!root.barWindow
        sourceComponent: PanelWindow {
            id: popup
            readonly property alias menuModel: contents
            screen: root.barWindow?.screen ?? null
            anchors { left: true; right: true; top: true; bottom: true }
            exclusionMode: ExclusionMode.Normal
            exclusiveZone: 0
            color: "transparent"
            readonly property bool requested: root.menuOpen && start.visible && !root.bar?.sessionLocked
            visible: start.visible && !root.bar?.sessionLocked && contents.presenting
            mask: Region { item: popup.requested ? popup.contentItem : null }
            WlrLayershell.namespace: "luna-start"
            WlrLayershell.layer: WlrLayer.Overlay
            WlrLayershell.keyboardFocus: requested ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
            onVisibleChanged: if (!visible && root.menuOpen) root.close()

            MenuBackdrop {
                panel: popup
                enabled: popup.requested
                onOutsidePress: {
                    focusBehind()
                    root.close()
                }
            }
            SelectionFade {
                id: startSelection
                appLibrary: root.appLibrary
                screen: popup.screen
                locked: !!root.bar?.sessionLocked
            }
            Process {
                id: clamavStatus
                property var report: null
                command: ["env", "QT_QPA_PLATFORM=offscreen", root.places.explorer, "--clamav-status"]
                stdout: StdioCollector {
                    onStreamFinished: {
                        try {
                            clamavStatus.report = JSON.parse(text)
                        } catch (error) {
                            clamavStatus.report = {}
                        }
                    }
                }
                onExited: (code, status) => {
                    if (code || status) report = {}
                }
            }
            Timer {
                running: popup.requested
                triggeredOnStart: true
                repeat: true
                interval: 15000
                onTriggered: if (!clamavStatus.running) clamavStatus.running = true
            }
            StartMenu {
                id: contents
                appLibrary: root.appLibrary
                onSelected: (row, bounds, large) => startSelection.play(row, bounds, large)
                anchors.left: parent.left
                anchors.bottom: root.bar?.position === "bottom" ? parent.bottom : undefined
                width: Math.min(popup.width, implicitWidth)
                height: Math.min(popup.height, implicitHeight)
                opened: popup.requested
                fromBottom: root.bar?.position === "bottom"
                barHeight: root.vertical ? 0 : root.barSize
                strings: translations
                headingFont: xpFonts.family
                hoverMenus: root.options.hoverMenus
                favorites: root.places.favorites
                updates: root.firstBar?.localUpdates ?? updateStatus
                clamav: clamavStatus.report
                onOpenUpdates: root.openPanel("updates")
                onOpenClamAV: root.openPanel("clamav")
                onOpenPlace: path => {
                    root.close()
                    root.places.open(path)
                }
                onLaunch: command => {
                    root.close()
                    root.bar.run(command)
                }
                onChangePicture: bounds => {
                    root.close()
                    desktop.item?.openPage("avatar", null, null, bounds)
                }
                onOpenSettings: {
                    root.close()
                    // Return the menu's AT-SPI action and release the keyboard
                    // before creating or focusing the top-level window.
                    if (desktop.item) Qt.callLater(desktop.item.showSettings)
                }
                onLaunchApp: entry => {
                    root.close()
                    desktop.item?.launch(entry)
                }
                onDismiss: root.close()
            }
        }
    }
}
