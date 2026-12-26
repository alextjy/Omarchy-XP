pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "../k1/qml" as Kit
import "../k1/qml/Tokens.js" as K1
import "WindowOptions.js" as Windows
import "TouchOptions.js" as Touch
import "InputOptions.js" as Inputs
import "ResourceStats.js" as Resources
import "HotCornerOptions.js" as Corners
import "TouchpadOptions.js" as TouchpadOptions
import "SelectionOptions.js" as Clip

LunaRail {
    id: nav
    required property LunaSearchField filter
    required property var strings
    required property string page
    required property var modifiedTabs
    required property bool compact
    signal picked(string page, string match, int reason)
    readonly property string query: filter.text.trim().toLowerCase()
    readonly property bool searching: query.length > 0
    readonly property var current: pages.find(item => item.id === page) ?? pages[0]
    readonly property var pages: [
        {section: "appearance", id: "desktop", icon: "display",
            keys: ["wallpaper", "background", "liveWallpaper", "wallpaperOnBattery", "desktopIcons",
                "showIcons", "largeIcons", "autoArrange", "alignToGrid", "iconRows", "iconColumns",
                "settingsSort", "manualOrder", "arrange", "sort", "sortSize", "sortType", "sortModified",
                "descending", "shortcuts", "wallpaperAlways", "wallpaperStill", "displayLanguage",
                "changeLanguage", "settingsUninstall"]},
        {section: "appearance", id: "widget.tab", icon: "widgets",
            keys: ["widget.add", "widget.installSkill", "widget.layout", "widget.enabled",
                "widget.development", "widget.create", "widget.preview", "widget.install", "widget.custom",
                "widget.snap", "widget.avoidIcons", "widget.lockAll", "widget.installed", "widget.network",
                "widget.analog-clock", "widget.digital-clock", "widget.calendar", "widget.weather",
                "widget.metrics", "widget.note", "widget.music", "widget.countdown"]},
        {section: "appearance", id: "settingsStart", icon: "audio",
            keys: ["profile", "changePicture", "settingsAvatar", "startAndTray", "hoverMenus", "autoHideTray",
                "sounds", "eventSounds", "soundPreview"]},
        {section: "appearance", id: "resourceTab", icon: "resources",
            keys: ["btop++", "settingsNetworkCard", ...["viewer", "title", "enabled", "items", ...Resources.metrics,
                "moveUp", "moveDown", "reset", "format", "interval", "unit", "byte", "bit", "adapter", "auto",
                "ram", ...Resources.memoryModes, "horizontal", "graph", ...Resources.graphs,
                "mouse", "tooltip", "app"].map(id => "resource." + id)]},
        {section: "appearance", id: "shelfTab", icon: "shelf",
            keys: ["shelf.enabled", "shelf.edge", "hotCornerDelay", "shelf.notes", "shelf.tasks",
                "shelf.clipboard", "shelf.files", "shelf.storage", "Markdown", "Unclutter"]},
        {section: "appearance", id: "calendarSettings", icon: "calendar",
            keys: ["calendar.lunar", "calendar.holidays", "calendar.subscribe", "calendar.country",
                "calendar.url", "calendar.display", "iCalendar", "ICS", "Google", "Apple"]},
        {section: "windowTab", id: "settingsSnap", icon: "app",
            keys: ["edgeActions", "edgeSnap", "edgeUp", "edgeDown", "edgeLeft", "edgeRight", "edgeTopLeft",
                "edgeTopRight", "edgeBottomLeft", "edgeBottomRight", "distance", "corner", "previewTitle",
                "preview", "outline", "thickness", "opacity", ...Windows.choices("outline"), ...Windows.edges]},
        {section: "windowTab", id: "titleGestures", icon: "touch",
            keys: ["gestures", "touchpadTab", "grid", "middleClick", "pinchIn", "pinchOut",
                ...Windows.grids, ...Touch.cardinal, ...Touch.diagonal, ...Windows.gestures]},
        {section: "windowTab", id: "settingsBar", icon: "start",
            keys: ["touchpadTab", "buttonTitle", "taskButtons", "barTitle", "emptyBar", "restorePositions",
                "pinchIn", "pinchOut", ...Touch.cardinal, ...Windows.buttonActions, ...Windows.barActions]},
        {section: "windowTab", id: "settingsLayout", icon: "keyboard",
            keys: ["gridTitle", "gap", "dragRestore", "resizeAdjacent", "focusAfterSnap", "movePointer",
                "modifiers", ...Windows.modifierKeys, ...Windows.modifiers, "wheel", "hotkeys",
                "keyboard", ...Windows.choices("keyboard"), "resetWindows"]},
        {section: "windowTab", id: "hotCorners", icon: "pointer",
            keys: ["hotCornerDelay", ...Corners.corners, ...Corners.actions]},
        {section: "settingsInput", id: "touchpadTab", icon: "mouse", keys: TouchpadOptions.searchKeys},
        {section: "settingsInput", id: "touchTab", icon: "touch",
            keys: ["touchEnabled", "touchBindings", "touchInput", "touchAction", "focusPointer", "recordKey",
                "touchModifier", "touchScope", "scriptPath", "openStart", "allApps", "newTouch", "removeTouch",
                "saveTouch", "undoRemoveTouch", "chooseApp", ...Touch.devices, ...Touch.mouse,
                ...Touch.cardinal, ...Touch.diagonal, ...Touch.pinches, "holdRelease", ...Object.keys(Touch.groups),
                ...[].concat(...Object.values(Touch.groups))]},
        {section: "settingsInput", id: "sensitivity", icon: "settings",
            keys: ["touchpadTab", "sharedGestures", "holdTime", "turnAngle", "touchPreview", "threshold", "pinch", "timeout", "invert"]},
        {section: "settingsInput", id: "clipTab", icon: "editor",
            keys: ["PopClip", "clip.auto", "clip.hold", "clip.engine", "clip.exclude", "clip.template", "clip.local",
                ...Clip.actions.map(Clip.label)]},
        {section: "settingsInput", id: "inputTab", icon: "editor",
            keys: ["inputSource", "inputIndicator", "inputPreview", "Fcitx5", "XKB", "Input Source Pro", "InputSourcePro",
                ...["enabled", "taskbar", "fallback", "keep",
                "remember", "position", "duration", "onFocus", "onSwitch", "onHold", ...Inputs.positions].map(id => "input." + id)]},
        {section: "settingsInput", id: "abcmTab", icon: "keyboard",
            keys: ["abcm", "Rime", "Fcitx5", "cloudwu", "abcm.enabled", "abcm.simplification", "abcm.ascii_mode",
                "abcm.ascii_punct", "abcm.page_size", "abcm.page_down_cycle", "abcm.stroke_hints",
                "abcm.enable_user_dict", "abcm.enable_completion", "abcm.auto_ascii", "abcm.keywords",
                "abcm.Shift_L", "abcm.Shift_R", "abcm.Control_L", "abcm.Control_R", "abcm.Caps_Lock",
                "abcm.Eisu_toggle", "abcm.good_old_caps_lock", "abcm.advanced", "abcm.speller", "abcm.punctuator",
                "abcm.translator", "abcm.key_binder", "abcm.recognizer", "abcm.simplifier", "abcm.engine",
                "abcm.switches", "abcm.ascii_composer", "abcm.menu", "abcm.schema", "abcm.abcm", "abcm.reset"]},
        {section: "settingsInput", id: "inputRules", icon: "text",
            keys: ["inputScope", "inputMatch", "inputTab", "inputPunctuation", "inputTop", "inputSource",
                "input.keep", "input.remember", "newTouch", "removeTouch", "saveTouch", "chooseApp",
                ...Inputs.scopes.concat(Inputs.modes).map(id => "input." + id)]},
        {section: "settingsInput", id: "settingsKeys", icon: "keyboard",
            keys: ["inputShortcuts", "inputModifiers", "recordKey", "inputSource", "touchInput", "sendKeys",
                "newTouch", "removeTouch", "saveTouch",
                ...Inputs.triggers.concat(Inputs.actions).map(id => "input." + id)]},
        {section: "settingsDevices", id: "nearbyTab", icon: "phone",
            keys: ["remote.title", "remote.start", "Tailscale", "nearby.title", "nearby.setup", "nearby.mode",
                "nearby.calibrate", "nearby.auto", "nearby.touch", "BLE", "RSSI"]},
        {section: "settingsDevices", id: "logiTab", icon: "mouse",
            keys: ["OpenLogi", "Logitech", "Flow", "Easy-Switch", "SmartShift", "Bolt", "Unifying", "RGB", "Webcam",
                "logiFeature.profiles", "logiFeature.ring", "logiFeature.buttons", "logiFeature.gestures",
                "logiFeature.workflow", "logiFeature.receiver", "logiFeature.audio",
                "logiFeature.camera", "logiFeature.lights", "logiFeature.backlight", "logiFeature.pair",
                "logiFeature.assets", "logiFeature.scroll", "logi.quick", "DPI", "logi.battery", "logi.device",
                "logi.refresh", "logi.start",
                "logi.motion", "logi.connection", "logi.speed", "logi.rate", "logi.wheel", "logi.mode",
                "logi.auto", "logi.threshold", "logi.fixed", "logi.free", "logi.buttons", "logi.assign",
                "logi.fn", "Fn", "touchKeyboard", "touchMouse"]},
        {section: "settingsDevices", id: "omarchySettings", icon: "omarchy",
            keys: ["workspace", "corners", "transparency", "gaps", "singleWindow", "animations", "nightlight",
                "textSize", "icons", "barPosition", "barBackground", "clock", "verticalClock", "dockPosition",
                "dockVisibility", "dockBackground", "dnd", "crash", "idle", "screensaver", "suspend", "profile",
                "charge", "browser", "editor", "terminal"].map(id => "omarchy." + id)},
        {section: "settingsDevices", id: "omarchyPlugins", icon: "install",
            keys: ["omarchy.find", "omarchy.add", "omarchy.update", "omarchy.remove", "omarchy.enable",
                "omarchy.disable", "Git"]},
        {section: "settingsDevices", id: "settingsSystem", icon: "updates",
            keys: ["themeUpdates", "themeAutoInstall", "themeCheck", "themeInstall", "GitHub",
                "updatesTitle", "updateInterval", "updateManual", "autoUpdateAppImages", "openUpdates", "cableViewer", "cablePeek", "cableEdge",
                "cableResident", "cableShow", "USB"]},
        {section: "settingsDevices", id: "settingsMcp", icon: "lock",
            keys: ["mcpEnabled", "mcpThemeWrite", "mcpSystemWrite", "mcpClient", "mcpCopyConfig",
                "mcpCopyCommand", "Agent", "stdio", "JSON", "Model Context Protocol"]},
        {section: "settingsDevices", id: "settingsAbout", icon: "omarchy",
            keys: ["aboutVersion", "diagnostics", "doctor", "copyReport", "refreshReport"]}
    ]

    // When a search finds an alternate name or a choice, reveal its control.
    readonly property var destinations: ({
        Agent: "mcpEnabled", "Model Context Protocol": "mcpEnabled", stdio: "mcpClient", JSON: "mcpCopyConfig",
        doctor: "diagnostics", GitHub: "themeUpdates", settingsNetworkCard: "resource.adapter", "resource.auto": "resource.adapter",
        "resource.ram": "resource.memory", "btop++": "resource.app", "resource.viewer": "resource.app",
        "resource.byte": "resource.unit", "resource.bit": "resource.unit",
        "resource.available": "resource.memory", "resource.used": "resource.memory", "resource.percent": "resource.memory",
        "resource.bars": "resource.graph", "resource.plot": "resource.graph", "resource.none": "resource.graph",
        DPI: "logi.speed", Fn: "logi.fn", USB: "cableViewer", Fcitx5: "inputSource",
        XKB: "inputSource", "Input Source Pro": "inputSource", InputSourcePro: "inputSource",
        displayLanguage: "changeLanguage", updateManual: "updateInterval", wallpaperAlways: "wallpaperOnBattery", wallpaperStill: "wallpaperOnBattery",
        manualOrder: "settingsSort", sort: "settingsSort", sortSize: "settingsSort", sortType: "settingsSort",
        sortModified: "settingsSort", arrows: "keyboard", WASD: "keyboard", IJKL: "keyboard"
    })
    function sectionKey(section) {
        if (section === "appearance") return "widget.style"
        if (section === "settingsDevices" && !strings.englishStrings[section]) return "settingsDesktop"
        return section
    }

    readonly property var results: {
        if (!query) return []
        const matches = []
        for (const item of pages) {
            const match = [item.id, ...item.keys, sectionKey(item.section)].find(key => {
                // The user may be trying to get back from an unfamiliar language.
                if (key === "displayLanguage" && ["english", "简体中文", "繁體中文", "语言", "語言", "zh-cn", "zh-tw",
                    "español", "français", "português", "العربية", "हिन्दी", "हिंदी", "বাংলা", "bahasa indonesia", "اردو"]
                    .some(name => name.includes(query))) return true
                const english = strings.englishStrings[key]
                return strings.t(key, key).toLowerCase().includes(query)
                    || (typeof english === "string" && english.toLowerCase().includes(query))
            })
            if (match) matches.push(Object.assign({}, item, {match}))
        }
        return matches
    }
    property int cursor: 0
    readonly property int selected: compact ? cursor : pages.indexOf(current)
    property int resultIndex: 0
    onResultsChanged: resultIndex = 0
    onSelectedChanged: Qt.callLater(reveal)
    onHeightChanged: Qt.callLater(reveal)
    onVisibleChanged: if (visible) {
        cursor = pages.indexOf(current)
        Qt.callLater(reveal)
    }

    function reveal(index = selected) {
        const row = entries.itemAt(index)
        if (!row) return
        const top = row.y + links.y
        if (top < list.contentY) list.contentY = top
        else if (top + row.height > list.contentY + list.height)
            list.contentY = top + row.height - list.height
    }

    function focusList(reason = Qt.TabFocusReason) {
        links.showFocus = reason === Qt.TabFocusReason || reason === Qt.BacktabFocusReason
        links.forceActiveFocus(reason)
        reveal()
    }

    function choose(target, reason = Qt.TabFocusReason) {
        if (!target) return
        filter.clear()
        picked(target.id, destinations[target.match] ?? target.match ?? "", reason)
    }

    function cycle(step) {
        choose(pages[(pages.indexOf(current) + step + pages.length) % pages.length])
    }

    function moveBy(step) {
        if (searching) {
            if (results.length) resultIndex = (resultIndex + step + results.length) % results.length
        } else if (compact) cursor = (selected + step + pages.length) % pages.length
        else cycle(step)
    }

    Flickable {
        id: list
        anchors.fill: parent
        anchors.rightMargin: 1
        contentHeight: links.height + 2 * links.y
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: LunaScrollBar {
            id: bar
            lineHeight: Style.space(K1.navHeight)
            Accessible.name: links.Accessible.name
        }
        Column {
            id: links
            property bool showFocus: true
            Keys.onShortcutOverride: showFocus = true
            readonly property bool narrow: width < Style.space(150)
            readonly property int inset: Style.space(narrow ? K1.gap : K1.inset)
            y: Style.space(K1.gap)
            width: list.width - (bar.visible ? bar.width : 0)
            activeFocusOnTab: true
            Accessible.role: Accessible.PageTabList
            Accessible.name: nav.strings.t("settingsAll")
            Keys.onUpPressed: nav.moveBy(-1)
            Keys.onDownPressed: nav.moveBy(1)
            Keys.onLeftPressed: nav.moveBy(-1)
            Keys.onRightPressed: nav.moveBy(1)
            Keys.onReturnPressed: nav.choose(nav.pages[nav.selected])
            Keys.onEnterPressed: nav.choose(nav.pages[nav.selected])
            Keys.onSpacePressed: nav.choose(nav.pages[nav.selected])
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Home) nav.moveBy(-nav.selected)
                else if (event.key === Qt.Key_End) nav.moveBy(nav.pages.length - 1 - nav.selected)
                else return
                event.accepted = true
            }
            Repeater {
                id: entries
                model: nav.pages
                delegate: Item {
                    id: row
                    required property int index
                    required property var modelData
                    readonly property bool first: !index || nav.pages[index - 1].section !== modelData.section
                    readonly property bool selected: index === nav.selected
                    width: links.width
                    height: link.y + link.height
                    Text {
                        id: group
                        visible: row.first
                        width: parent.width
                        topPadding: Style.space(row.index ? K1.group : K1.tight)
                        bottomPadding: Style.space(K1.tight)
                        leftPadding: links.inset
                        rightPadding: leftPadding
                        text: nav.strings.t(nav.sectionKey(row.modelData.section))
                        Accessible.role: Accessible.Heading
                        Accessible.name: text
                        textFormat: Text.PlainText
                        color: K1.muted
                        font.family: Style.font.family
                        font.pixelSize: Style.space(K1.caption)
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }
                    Kit.NavigationItem {
                        id: link
                        metrics: Style
                        y: row.first ? group.height : 0
                        width: parent.width
                        focusPolicy: Qt.NoFocus
                        focusCue: row.selected && links.activeFocus && links.showFocus
                        selected: row.selected
                        compact: links.narrow
                        Accessible.onShowOnScreenAction: nav.reveal(row.index)
                        artwork: Qt.resolvedUrl("art/" + row.modelData.icon + ".png")
                        text: nav.strings.t(row.modelData.id) + (nav.modifiedTabs.includes(row.modelData.id) ? " *" : "")
                        onClicked: nav.choose(row.modelData, Qt.MouseFocusReason)
                    }
                }
            }
        }
    }
}
