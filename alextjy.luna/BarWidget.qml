pragma ComponentBehavior: Bound
import QtQuick
import QtQml.Models
import Quickshell.Wayland
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell
import qs.Commons
import qs.Ui

BarWidget {
    id: root
    moduleName: "alextjy.luna"
    readonly property bool acceptsUnderFullscreen: true

    // The right instance paints behind Omarchy's own tray and clock.
    readonly property bool tray: setting("tray", false)
    readonly property bool fullBar: setting("taskbar", false) && !vertical
    readonly property int inset: fullBar ? Style.space(8) : 0
    readonly property int startWidth: vertical ? barSize : Math.max(Style.space(99), label.implicitWidth + Style.space(55))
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
    readonly property alias localUpdates: updateStatus
    readonly property var systemTray: fullBar ? findTray(barWindow?.contentItem) : null
    readonly property var shellRoot: systemTray?.bar?.shell ?? null
    readonly property var appLibrary: shellRoot?.appLibrary ?? null

    ShellIpc {
        id: lunaIpc
        target: root.primary ? "alextjy.luna" : ""
        function ping(): string { return "ok" }
        function sound(name: string): void {
            sounds.item?.play(name)
        }
        function start(): void {
            root.toggleStart(Hyprland.focusedMonitor?.name)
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

    LunaPreferences {
        id: preferences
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
            const existing = tasks.item?.liveOrder.find(item => item.window.title === viewer.item?.title
                && item.window.appId === "org.quickshell")
            if (existing) tasks.item.switchTo(existing)
        }
        onWindowConfigChanged: Qt.callLater(root.syncWindows)
        onHotCornerConfigChanged: Qt.callLater(root.syncWindows)
        onTouchConfigChanged: Qt.callLater(root.syncTouch)
        onTouchpadConfigChanged: Qt.callLater(root.syncTouchpad)
        onReadyChanged: if (ready) Qt.callLater(root.syncTouchpad)
    }

    Loader {
        active: root.primary && !!root.barWindow && !root.bar?.sessionLocked
            && (preferences.resourceOptions.enabled || viewer.active)
        sourceComponent: ResourceSampler {
            preferences: root.options
            viewing: viewer.active
            paused: viewer.item?.paused ?? false
            previewing: root.bar.moduleWidgets(root.moduleName).some(widget => widget.showingResources)
        }
        onActiveChanged: if (!active) preferences.resourceSample = {}
    }

    Loader {
        id: viewer
        readonly property bool available: root.primary && !!root.barWindow && !root.bar?.sessionLocked
        active: false
        onAvailableChanged: if (!available) active = false
        sourceComponent: ResourceViewer {
            preferences: root.options
            strings: translations
            appLibrary: root.appLibrary
            onDismiss: viewer.active = false
            onSettings: if (desktop.item) desktop.item.mode = "resourceSettings"
        }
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
            property Binding dateTip: Binding {
                target: barInk.clock ? barInk.modelData : null
                property: "tooltipText"
                value: barInk.clock?.displayDate?.toLocaleDateString(Qt.locale(I18n.formatLocale), Locale.LongFormat) ?? ""
            }
            property Binding foreground: Binding { target: barInk.modelData; property: "foreground"; value: "#ffffff" }
            property Binding active: Binding { target: barInk.modelData; property: "activeColor"; value: "#ffffff" }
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
        parent: root.barWindow?.contentItem ?? root
        active: root.fullBar && !!root.barWindow
        width: parent.width
        height: root.height
        z: 2
        sourceComponent: Item {
            TrayButton {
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
        source: "art/bar.png"
    }

    BorderImage {
        visible: root.tray && !root.vertical
        y: Style.space(4)
        width: root.Screen.width
        height: root.height - y
        border.left: 25
        border.right: 10
        source: "art/tray.png"
    }

    BorderImage {
        id: start
        visible: !root.tray
        x: -root.inset
        width: root.startWidth
        height: root.height
        source: root.menuOpen || mouse.containsPress ? "art/start-down.png"
              : mouse.containsMouse ? "art/start-hot.png" : "art/start-normal.png"
        border.left: 6
        border.right: root.vertical ? 8 : 52

        Image {
            anchors.verticalCenter: parent.verticalCenter
            x: root.vertical ? (parent.width - width) / 2 : Style.space(7)
            source: "art/omarchy.png"
            mipmap: true
            width: Math.min(Style.space(27), parent.height)
            height: width
            fillMode: Image.PreserveAspectFit
        }

        Text {
            id: label
            visible: !root.vertical
            anchors.verticalCenter: parent.verticalCenter
            x: Style.space(36)
            text: translations.t("start")
            textFormat: Text.PlainText
            font.family: xpFonts.family
            font.pixelSize: Style.space(19)
            font.italic: true
            font.bold: true
            color: "#ffffff"
            style: Text.Raised
            styleColor: "#454c10"
        }

        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            Accessible.role: Accessible.Button
            Accessible.name: label.text
            Accessible.onPressAction: root.menuOpen = !root.menuOpen
            onEntered: if (!root.menuOpen && !pressed) taskbarTip.showButton(start, translations.t("startTip"))
            onExited: taskbarTip.dismiss(start)
            onPressed: taskbarTip.dismiss(start)
            onClicked: root.menuOpen = !root.menuOpen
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
                - (language.requested ? language.width + Style.space(5) : 0)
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
        width: Math.max(height, languageCode.implicitWidth + Style.space(7))
        x: root.resourceEdge - width - Style.space(5)
        y: Math.round((root.height - height) / 2) + 1
        z: 2
        color: switchInput.pressed ? "#001f72" : switchInput.containsMouse ? "#1859bf" : "#003399"
        border.color: switchInput.containsMouse ? "#bad8ff" : "#6b9bdf"
        Accessible.role: Accessible.Button
        Accessible.name: root.options.inputSource?.label ?? ""
        Accessible.onPressAction: root.options.inputCommand("next")
        Text {
            id: languageCode
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: root.options.inputSource?.short ?? ""
            color: "white"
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
            onClicked: event => root.options.inputCommand(event.button === Qt.RightButton ? "previous" : "next")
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
            appLibrary: root.appLibrary
            languageWidth: language.visible ? language.width : 0
            previewsEnabled: !root.bar?.sessionLocked && !root.bar?.activePopout
                && !frameControls.item?.visible && !root.firstBar?.overviewOpen
            onLaunchRequested: entry => desktop.item?.launch(entry)
            onContextRequested: root.close()
        }
    }

    readonly property bool overviewOpen: !!overview.item?.visible || !!overview.item?.held
    readonly property alias edgeShelf: shelfWindow.item
    Loader {
        id: shelfWindow
        active: root.fullBar && !!root.barWindow
        sourceComponent: EdgeShelf {
            screen: root.barWindow?.screen ?? null
            options: root.options.shelf
            strings: translations
            locations: root.places
            clipboard: root.shellRoot?.panelLoaders?.["omarchy.clipboard"]?.item ?? null
            blocked: !root.options.ready || !!root.bar?.sessionLocked || !!root.firstBar?.overviewOpen || !!root.bar?.activePopout
                || !!desktop.item?.mode || !!frameControls.item?.visible
            onSettings: if (desktop.item) desktop.item.mode = "shelfTab"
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
            locked: root.bar?.sessionLocked ?? false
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
        active: !root.tray && !!root.barWindow
        sourceComponent: PanelWindow {
            id: popup
            screen: root.barWindow?.screen ?? null
            anchors { left: true; right: true; top: true; bottom: true }
            exclusionMode: ExclusionMode.Normal
            exclusiveZone: 0
            color: "transparent"
            visible: root.menuOpen && start.visible && !root.bar?.sessionLocked
            WlrLayershell.namespace: "luna-start"
            WlrLayershell.layer: WlrLayer.Overlay
            WlrLayershell.keyboardFocus: WlrKeyboardFocus.Exclusive
            onVisibleChanged: {
                if (visible) contents.open()
                else root.close()
            }

            MenuBackdrop {
                panel: popup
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
                running: popup.visible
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
                height: Math.min(popup.height, Style.space(486))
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
                onChangePicture: {
                    root.close()
                    if (desktop.item) desktop.item.mode = "avatar"
                }
                onOpenSettings: {
                    root.close()
                    if (desktop.item) desktop.item.mode = "settings"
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
