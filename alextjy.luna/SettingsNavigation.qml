pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "WindowOptions.js" as Windows
import "TouchOptions.js" as Touch
import "InputOptions.js" as Inputs
import "ResourceStats.js" as Resources
import "HotCornerOptions.js" as Corners
import "TouchpadOptions.js" as TouchpadOptions
import "SelectionOptions.js" as Clip

Rectangle {
    id: nav
    required property var strings
    required property string page
    required property var modifiedTabs
    required property bool compact
    signal picked(string page, string match)
    readonly property string query: filter.text.trim().toLowerCase()
    readonly property bool searching: query.length > 0
    readonly property var current: pages.find(item => item.id === page) ?? pages[0]
    readonly property var pages: [
        {section: "settingsDesktop", id: "desktop", icon: "wallpaper",
            keys: ["wallpaper", "background", "liveWallpaper", "wallpaperOnBattery", "desktopIcons",
                "showIcons", "largeIcons", "autoArrange", "alignToGrid", "iconRows", "iconColumns",
                "settingsSort", "manualOrder", "arrange", "sort", "sortSize", "sortType", "sortModified",
                "descending", "shortcuts", "wallpaperAlways", "wallpaperStill", "displayLanguage",
                "changeLanguage", "settingsUninstall"]},
        {section: "settingsDesktop", id: "widget.tab", icon: "apps",
            keys: ["widget.add", "widget.installSkill", "widget.layout", "widget.enabled",
                "widget.development", "widget.create", "widget.preview", "widget.install", "widget.custom",
                "widget.snap", "widget.avoidIcons", "widget.lockAll", "widget.installed", "widget.network",
                "widget.analog-clock", "widget.digital-clock", "widget.calendar", "widget.weather",
                "widget.metrics", "widget.note", "widget.music", "widget.countdown"]},
        {section: "settingsDesktop", id: "settingsStart", icon: "menu",
            keys: ["profile", "changePicture", "settingsAvatar", "startAndTray", "hoverMenus", "autoHideTray",
                "sounds", "eventSounds", "soundPreview"]},
        {section: "settingsDesktop", id: "resourceTab", icon: "computer",
            keys: ["btop++", "settingsNetworkCard", ...["viewer", "title", "enabled", "items", ...Resources.metrics,
                "moveUp", "moveDown", "reset", "format", "interval", "unit", "byte", "bit", "adapter", "auto",
                "ram", ...Resources.memoryModes, "horizontal", "graph", ...Resources.graphs,
                "mouse", "tooltip", "app"].map(id => "resource." + id)]},
        {section: "settingsDesktop", id: "settingsSystem", icon: "updates",
            keys: ["themeUpdates", "themeAutoInstall", "themeCheck", "themeInstall", "GitHub",
                "updatesTitle", "updateInterval", "updateManual", "autoUpdateAppImages", "openUpdates", "cableViewer", "cablePeek", "cableEdge",
                "cableResident", "cableShow", "USB"]},
        {section: "settingsDesktop", id: "nearbyTab", icon: "lock",
            keys: ["remote.title", "remote.start", "Tailscale", "nearby.title", "nearby.setup", "nearby.mode",
                "nearby.calibrate", "nearby.auto", "nearby.touch", "BLE", "RSSI"]},
        {section: "settingsDesktop", id: "hotCorners", icon: "pointer",
            keys: ["hotCornerDelay", ...Corners.corners, ...Corners.actions]},
        {section: "settingsDesktop", id: "shelfTab", icon: "clipboard",
            keys: ["shelf.enabled", "shelf.edge", "hotCornerDelay", "shelf.notes", "shelf.tasks",
                "shelf.clipboard", "shelf.files", "shelf.storage", "Markdown", "Unclutter"]},
        {section: "settingsDesktop", id: "clipTab", icon: "editor",
            keys: ["PopClip", "clip.auto", "clip.hold", "clip.engine", "clip.exclude", "clip.template", "clip.local",
                ...Clip.actions.map(Clip.label)]},
        {section: "settingsDesktop", id: "calendarSettings", icon: "settings",
            keys: ["calendar.lunar", "calendar.holidays", "calendar.subscribe", "calendar.country",
                "calendar.url", "calendar.display", "iCalendar", "ICS", "Google", "Apple"]},
        {section: "settingsDesktop", id: "omarchySettings", icon: "config",
            keys: ["workspace", "corners", "transparency", "gaps", "singleWindow", "animations", "nightlight",
                "textSize", "icons", "barPosition", "barBackground", "clock", "verticalClock", "dockPosition",
                "dockVisibility", "dockBackground", "dnd", "crash", "idle", "screensaver", "suspend", "profile",
                "charge", "browser", "editor", "terminal"].map(id => "omarchy." + id)},
        {section: "settingsDesktop", id: "omarchyPlugins", icon: "apps",
            keys: ["omarchy.find", "omarchy.add", "omarchy.update", "omarchy.remove", "omarchy.enable",
                "omarchy.disable", "Git"]},
        {section: "settingsDesktop", id: "logiTab", icon: "mouse",
            keys: ["OpenLogi", "Logitech", "Flow", "Easy-Switch", "SmartShift", "Bolt", "Unifying", "RGB", "Webcam",
                "logiFeature.profiles", "logiFeature.ring", "logiFeature.buttons", "logiFeature.gestures",
                "logiFeature.workflow", "logiFeature.receiver", "logiFeature.audio",
                "logiFeature.camera", "logiFeature.lights", "logiFeature.backlight", "logiFeature.pair",
                "logiFeature.assets", "logiFeature.scroll", "logi.quick", "DPI", "logi.battery", "logi.device",
                "logi.refresh", "logi.start",
                "logi.motion", "logi.connection", "logi.speed", "logi.rate", "logi.wheel", "logi.mode",
                "logi.auto", "logi.threshold", "logi.fixed", "logi.free", "logi.buttons", "logi.assign",
                "logi.fn", "Fn", "touchKeyboard", "touchMouse"]},
        {section: "settingsDesktop", id: "settingsMcp", icon: "lock",
            keys: ["mcpEnabled", "mcpThemeWrite", "mcpSystemWrite", "mcpClient", "mcpCopyConfig",
                "mcpCopyCommand", "Agent", "stdio", "JSON", "Model Context Protocol"]},
        {section: "settingsDesktop", id: "settingsAbout", icon: "omarchy",
            keys: ["aboutVersion", "diagnostics", "doctor", "copyReport", "refreshReport"]},
        {section: "windowTab", id: "settingsSnap", icon: "appearance",
            keys: ["edgeActions", "edgeSnap", "edgeUp", "edgeDown", "edgeLeft", "edgeRight", "edgeTopLeft",
                "edgeTopRight", "edgeBottomLeft", "edgeBottomRight", "distance", "corner", "previewTitle",
                "preview", "outline", "thickness", "opacity", ...Windows.choices("outline"), ...Windows.edges]},
        {section: "windowTab", id: "titleGestures", icon: "app",
            keys: ["gestures", "touchpadTab", "grid", "middleClick", "pinchIn", "pinchOut",
                ...Windows.grids, ...Touch.cardinal, ...Touch.diagonal, ...Windows.gestures]},
        {section: "windowTab", id: "settingsBar", icon: "apps",
            keys: ["touchpadTab", "buttonTitle", "taskButtons", "barTitle", "emptyBar", "restorePositions",
                "pinchIn", "pinchOut", ...Touch.cardinal, ...Windows.buttonActions, ...Windows.barActions]},
        {section: "windowTab", id: "settingsLayout", icon: "config",
            keys: ["gridTitle", "gap", "dragRestore", "resizeAdjacent", "focusAfterSnap", "movePointer",
                "modifiers", ...Windows.modifierKeys, ...Windows.modifiers, "wheel", "hotkeys",
                "keyboard", ...Windows.choices("keyboard"), "resetWindows"]},
        {section: "settingsInput", id: "touchpadTab", icon: "mouse", keys: TouchpadOptions.searchKeys},
        {section: "settingsInput", id: "touchTab", icon: "pointer",
            keys: ["touchEnabled", "touchBindings", "touchInput", "touchAction", "focusPointer", "recordKey",
                "touchModifier", "touchScope", "scriptPath", "openStart", "allApps", "newTouch", "removeTouch",
                "saveTouch", "undoRemoveTouch", "chooseApp", ...Touch.devices, ...Touch.mouse,
                ...Touch.cardinal, ...Touch.diagonal, ...Touch.pinches, "holdRelease", ...Object.keys(Touch.groups),
                ...[].concat(...Object.values(Touch.groups))]},
        {section: "settingsInput", id: "sensitivity", icon: "settings",
            keys: ["touchpadTab", "sharedGestures", "holdTime", "turnAngle", "touchPreview", "threshold", "pinch", "timeout", "invert"]},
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
        {section: "settingsInput", id: "inputRules", icon: "documents",
            keys: ["inputScope", "inputMatch", "inputTab", "inputPunctuation", "inputTop", "inputSource",
                "input.keep", "input.remember", "newTouch", "removeTouch", "saveTouch", "chooseApp",
                ...Inputs.scopes.concat(Inputs.modes).map(id => "input." + id)]},
        {section: "settingsInput", id: "settingsKeys", icon: "keyboard",
            keys: ["inputShortcuts", "inputModifiers", "recordKey", "inputSource", "touchInput", "sendKeys",
                "newTouch", "removeTouch", "saveTouch",
                ...Inputs.triggers.concat(Inputs.actions).map(id => "input." + id)]}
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
    readonly property var results: {
        if (!query) return pages
        const matches = []
        for (const item of pages) {
            const match = [item.id, ...item.keys, item.section].find(key => {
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
    readonly property int selected: searching || compact ? cursor : pages.indexOf(current)
    onResultsChanged: {
        cursor = query ? 0 : pages.indexOf(current)
        Qt.callLater(reveal)
    }
    onSelectedChanged: Qt.callLater(reveal)
    onHeightChanged: Qt.callLater(reveal)
    onVisibleChanged: if (visible) {
        if (!searching) cursor = pages.indexOf(current)
        Qt.callLater(reveal)
    }

    function reveal(index = selected) {
        const row = entries.itemAt(index)
        if (!row) return
        if (row.y < list.contentY) list.contentY = row.y
        else if (row.y + row.height > list.contentY + list.height)
            list.contentY = row.y + row.height - list.height
    }

    function search() {
        filter.forceActiveFocus(Qt.ShortcutFocusReason)
        filter.selectAll()
    }

    function clearSearch() {
        filter.clear()
        focusList()
    }

    function focusList() {
        links.forceActiveFocus(Qt.TabFocusReason)
    }

    function choose(index) {
        const target = results[index]
        if (!target) return
        clearSearch()
        picked(target.id, destinations[target.match] ?? target.match ?? "")
    }

    function cycle(step) {
        filter.clear()
        choose((pages.indexOf(current) + step + pages.length) % pages.length)
    }

    function moveBy(step) {
        if (!results.length) return
        const next = (selected + step + results.length) % results.length
        if (searching || compact) cursor = next
        else choose(next)
    }

    gradient: Gradient {
        GradientStop { position: 0; color: "#7ba2e7" }
        GradientStop { position: 1; color: "#6375d6" }
    }

    LunaSearchField {
        id: filter
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Style.space(10) }
        strings: nav.strings
        placeholderText: nav.strings.t("settingsSearch")
        onClearRequested: nav.clearSearch()
        Keys.onPressed: event => {
            if (inputMethodComposing) return
            if (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
                nav.moveBy(event.key === Qt.Key_Up ? -1 : 1)
            else if (event.key === Qt.Key_Escape && text.length) nav.clearSearch()
            else return
            event.accepted = true
        }
        onAccepted: nav.choose(nav.selected)
    }

    Flickable {
        id: list
        anchors { top: filter.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; topMargin: Style.space(10) }
        contentHeight: links.height + Style.space(10)
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        ScrollBar.vertical: LunaScrollBar {
            id: bar
            lineHeight: Style.space(30)
            Accessible.name: links.Accessible.name
        }
        Column {
            id: links
            x: Style.space(10)
            width: list.width - 2 * x - (bar.visible ? bar.width : 0)
            activeFocusOnTab: true
            Accessible.role: Accessible.PageTabList
            Accessible.name: nav.strings.t("settingsAll")
            Keys.onUpPressed: nav.moveBy(-1)
            Keys.onDownPressed: nav.moveBy(1)
            Keys.onLeftPressed: nav.moveBy(-1)
            Keys.onRightPressed: nav.moveBy(1)
            Keys.onReturnPressed: nav.choose(nav.selected)
            Keys.onEnterPressed: nav.choose(nav.selected)
            Keys.onSpacePressed: nav.choose(nav.selected)
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Home) nav.moveBy(-nav.selected)
                else if (event.key === Qt.Key_End) nav.moveBy(nav.results.length - 1 - nav.selected)
                else return
                event.accepted = true
            }
            Repeater {
                id: entries
                model: nav.results
                delegate: Item {
                    id: row
                    required property int index
                    required property var modelData
                    readonly property bool first: !index || nav.results[index - 1]?.section !== modelData.section
                    readonly property bool last: nav.results[index + 1]?.section !== modelData.section
                    readonly property bool special: modelData.section === nav.current.section
                    readonly property bool selected: index === nav.selected
                    width: links.width
                    height: link.y + link.height + (last ? Style.space(4) : 0)
                    Image {
                        id: group
                        visible: row.first
                        y: row.first && row.index ? Style.space(10) : 0
                        height: visible ? Style.space(25) : 0
                        width: parent.width
                        source: row.special ? "files/art/specialgrouphead.png" : "files/art/normalgrouphead.png"
                        Text {
                            anchors { left: parent.left; right: parent.right; margins: Style.space(10); verticalCenter: parent.verticalCenter }
                            elide: Text.ElideRight
                            text: nav.strings.t(row.modelData.section)
                            Accessible.role: Accessible.Heading
                            Accessible.name: text
                            textFormat: Text.PlainText
                            color: row.special ? "white" : "#16499e"
                            font.family: Style.font.family
                            font.pixelSize: Style.font.body
                            font.bold: true
                        }
                    }
                    Rectangle {
                        y: group.y + group.height
                        width: parent.width
                        height: row.height - y
                        color: "white"
                        Rectangle {
                            x: 1
                            width: parent.width - 2
                            height: parent.height - (row.last ? 1 : 0)
                            color: row.special ? "#eff3ff" : "#d6dff7"
                        }
                    }
                    AbstractButton {
                        id: link
                        y: group.y + group.height + (row.first ? Style.space(4) : 0)
                        x: Style.space(4)
                        width: parent.width - 2 * x
                        height: Style.space(detail.visible ? 46 : 30)
                        focusPolicy: Qt.NoFocus
                        hoverEnabled: true
                        Accessible.role: Accessible.PageTab
                        Accessible.name: text
                        Accessible.selectable: true
                        Accessible.onPressAction: if (visible && enabled) click()
                        Accessible.selected: row.selected
                        Accessible.onShowOnScreenAction: nav.reveal(row.index)
                        Accessible.description: detail.text
                        text: nav.strings.t(row.modelData.id) + (nav.modifiedTabs.includes(row.modelData.id) ? " *" : "")
                        onClicked: nav.choose(row.index)
                        background: Rectangle {
                            color: row.selected || link.down ? "#316ac5" : link.hovered ? "#ffffff" : "transparent"
                            LunaFocus {
                                anchors.fill: parent
                                anchors.margins: 2
                                visible: row.selected && links.activeFocus
                                ink: "white"
                            }
                        }
                        contentItem: Item {
                            Image {
                                anchors.verticalCenter: parent.verticalCenter
                                x: Style.space(7)
                                width: Style.space(20)
                                height: width
                                source: "art/" + row.modelData.icon + ".png"
                                mipmap: true
                            }
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                x: Style.space(34)
                                width: parent.width - x - Style.space(4)
                                Text {
                                    id: label
                                    Accessible.ignored: true
                                    width: parent.width
                                    text: link.text
                                    textFormat: Text.PlainText
                                    font.family: Style.font.family
                                    font.pixelSize: Style.font.body
                                    font.underline: link.hovered && !row.selected
                                    elide: Text.ElideRight
                                    color: row.selected || link.down ? "white" : "#153f91"
                                }
                                Text {
                                    id: detail
                                    Accessible.ignored: true
                                    visible: !!text
                                    width: parent.width
                                    text: row.modelData.match && row.modelData.match !== row.modelData.id
                                        ? nav.strings.t(row.modelData.match, row.modelData.match) : ""
                                    textFormat: Text.PlainText
                                    font.family: Style.font.family
                                    font.pixelSize: Style.font.caption
                                    elide: Text.ElideRight
                                    color: row.selected || link.down ? "white" : "#364b70"
                                }
                            }
                            LunaTip {
                                visible: link.hovered && (label.truncated || detail.truncated)
                                text: detail.text || label.text
                            }
                        }
                    }
                }
            }
            Text {
                visible: !nav.results.length
                width: parent.width
                padding: Style.space(6)
                wrapMode: Text.Wrap
                color: "white"
                font.family: Style.font.family
                font.pixelSize: Style.font.body
                text: nav.strings.t("settingsEmpty")
                textFormat: Text.PlainText
            }
        }
    }
}
