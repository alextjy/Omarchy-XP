pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons
import qs.Ui as Ui
import "WindowOptions.js" as WindowOptions
import "TouchOptions.js" as Touch
import "InputOptions.js" as Inputs

FocusScope {
    id: dialog
    required property var strings
    required property var preferences
    required property var widgets
    required property string outputName
    required property DesktopIcons desktopGrid
    readonly property int preferredWidth: Style.space(fullLogi ? 1532 : 804)
    readonly property int preferredHeight: Style.space(fullLogi ? 968 : 696)
    readonly property bool compact: width < Style.space(fullLogi ? 1330 : 708)
    property string page: "desktop"
    readonly property bool logiTab: page === "logiTab"
    property bool quickLogi: false
    readonly property bool fullLogi: logiTab && !quickLogi && !logi.changed
    readonly property bool windowPage: navigation.current.section === "windowTab"
    readonly property bool inputGeneral: page === "inputTab"
    readonly property bool inputTab: inputGeneral || page === "inputRules" || page === "settingsKeys"
    readonly property bool configuringInput: inputTab && visible && enabled && Window.active
    readonly property var inputOptions: preferences.inputOptions
    readonly property var windows: preferences.windows
    property bool browsing: false
    readonly property var editors: [touchEditor, ruleEditor, keyEditor, abcm]
    readonly property var modifiedTabs: editors.filter(loader => loader.item?.hasDrafts)
        .map(loader => loader.tab).concat(logi.changed ? ["logiTab"] : [])
    readonly property bool modified: modifiedTabs.length > 0
    readonly property bool savingDevice: (logi.busy && logi.changed) || !!abcm.item?.saving
    signal configure(string action)
    signal dismiss()
    signal sortIcons(string key, bool descending)
    signal chooseWallpaper(string path)
    focus: true
    onDismiss: prompt.request("close")
    onConfiguringInputChanged: {
        if (configuringInput) preferences.inputEditor = dialog
        else if (preferences.inputEditor === dialog) preferences.inputEditor = null
    }
    onCompactChanged: browsing = false
    onPageChanged: {
        prompt.clear()
        scroll.reset()
    }
    Component.onCompleted: Qt.callLater(focusPage)

    function focusPage() {
        if (compact) menuButton.forceActiveFocus(Qt.TabFocusReason)
        else navigation.focusList()
    }

    function showPage(next) {
        if (!navigation.pages.some(item => item.id === next)) return false
        navigation.clearSearch()
        navigation.picked(next, "")
        return true
    }

    function openNavigation() {
        prompt.clear()
        browsing = compact
        navigation.search()
    }

    function handleEscape() {
        if (prompt.action) prompt.cancel()
        else if (navigation.searching) navigation.clearSearch()
        else if (browsing) {
            browsing = false
            focusPage()
        } else dismiss()
    }

    Keys.onEscapePressed: handleEscape()
    Keys.onPressed: event => {
        if (event.key === Qt.Key_F4 && (event.modifiers & Qt.AltModifier)) {
            dismiss()
            event.accepted = true
            return
        }
        if (event.matches(StandardKey.Save) && !browsing && !prompt.action) {
            const editor = editors.find(loader => loader.visible)?.item
            if (editor && !event.isAutoRepeat) editor.save()
            event.accepted = true
            return
        }
        if (about.item && about.item.handleKey(event, scroll)) {
            event.accepted = true
            return
        }
        if (logiTab && !browsing && event.key === Qt.Key_F5) {
            if (fullLogi) logiDesktop.item?.refresh()
            else logi.refresh()
            event.accepted = true
            return
        }
        if (!(event.modifiers & Qt.ControlModifier)) return
        if (event.key === Qt.Key_F) {
            openNavigation()
            event.accepted = true
            return
        }
        if (![Qt.Key_Tab, Qt.Key_Backtab, Qt.Key_PageUp, Qt.Key_PageDown].includes(event.key)) return
        const back = event.key === Qt.Key_PageUp || event.key === Qt.Key_Backtab
            || (event.key === Qt.Key_Tab && (event.modifiers & Qt.ShiftModifier))
        navigation.cycle(back ? -1 : 1)
        event.accepted = true
    }

    // Keep the focused control in view when the available height is small.
    Connections {
        target: dialog.Window.window
        function onActiveFocusItemChanged() {
            const item = dialog.Window.activeFocusItem
            if (!item) return
            for (let owner = item.parent; owner; owner = owner.parent) {
                // Returning to the form abandons the pending action.
                if (owner === navigation || owner === sections) prompt.clear()
                if (owner !== sections) continue
                const section = item === languageButton ? languageSection : item === uninstallButton ? uninstallSection : null
                scroll.keepInView(section && section.height <= scroll.height ? section : item)
                return
            }
        }
    }

    component Section: SettingsSection {
        width: sections.width
    }

    component LabelText: Text {
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: enabled ? "black" : "#77776d"
        verticalAlignment: Text.AlignVCenter
    }

    // Each rule editor loads on first visit and keeps its drafts while hidden.
    component DraftEditor: Loader {
        required property string tab
        width: sections.width
        visible: dialog.page === tab
        property bool visited: false
        active: visible || visited
        onLoaded: visited = true
    }

    component InputEditor: DraftEditor {
        id: editor
        sourceComponent: InputRules {
            strings: dialog.strings
            preferences: dialog.preferences
            shortcut: editor.tab === "settingsKeys"
            availableHeight: scroll.height
        }
    }

    component Option: LunaCheck {
        required property string key
        readonly property bool windowSetting: key in WindowOptions.defaults
        width: parent.width
        implicitHeight: Style.space(26)
        text: dialog.strings.t(key)
        checked: windowSetting ? dialog.windows[key] : dialog.preferences[key]
        onPicked: next => {
            if (windowSetting) dialog.preferences.setWindowOption(key, next)
            else dialog.preferences.update({[key]: next})
        }
    }

    component GridCount: PreferenceChoice {
        required property string key
        required property var axis
        caption: dialog.strings.t(key)
        selection: String(dialog.preferences[key] ? axis.count : 0)
        choices: Array.from({length: axis.limit + 1}, (_, n) => ({
            value: String(n), label: n ? I18n.formatNumber(n) : dialog.strings.t("gridAuto").arg(I18n.formatNumber(axis.automatic))
        }))
        onPicked: value => dialog.preferences.update({[key]: Number(value)})
    }

    component InputCheck: LunaCheck {
        required property string option
        width: parent.width
        text: dialog.strings.t("input." + option)
        checked: dialog.inputOptions[option]
        onPicked: next => dialog.preferences.setInputOptions({[option]: next})
    }

    component InputChoice: PreferenceChoice {
        required property string option
        caption: dialog.strings.t("input." + option)
        selection: String(dialog.inputOptions[option])
        onPicked: value => dialog.preferences.setInputOptions({[option]: option === "duration" ? Number(value) : value})
    }

    component UpdateFrequency: PreferenceChoice {
        property bool theme: false
        readonly property var intervals: dialog.preferences.updateIntervals
        caption: dialog.strings.t("updateInterval")
        selection: String(theme ? dialog.preferences.themeUpdateMinutes : dialog.preferences.updateInterval)
        choices: (theme ? intervals.concat([2880, 10080]) : intervals).map(minutes => {
            const count = minutes < 60 ? minutes : minutes / 60
            const key = minutes < 60 ? "updateMinutes" : "updateHours"
            return {value: String(minutes), label: minutes === 0 ? dialog.strings.t("updateManual")
                : dialog.strings.tn(key, count).replace("%1", I18n.formatNumber(count))}
        })
        onPicked: value => {
            if (theme) {
                const options = {themeUpdateMinutes: Number(value)}
                if (!options.themeUpdateMinutes) options.themeAutoInstall = false
                dialog.preferences.update(options)
            } else dialog.preferences.update({updateInterval: Number(value)})
        }
    }

    component Choice: Item {
        id: row
        required property string key
        property bool stacked: false
        property bool highlighted: false
        property int fieldWidth: Math.round(width * 0.55)
        property bool fieldEnabled: true
        property string scope: ""
        readonly property string captionKey: Touch.physicalTrigger(
            key.replace(/^(?:bar|button)(In|Out)$/, "pinch$1").replace(/^(bar|button)/, "swipe"), dialog.windows.invert)
        readonly property bool gesture: captionKey.startsWith("swipe") || captionKey === "middleClick"
            || captionKey === "pinchIn" || captionKey === "pinchOut"
        readonly property bool narrow: gesture && !stacked && fieldWidth < width && width - fieldWidth < Style.space(162)
        readonly property bool focused: !!selector.trigger?.activeFocus
        readonly property bool fixedCell: dialog.windows.grid !== "2x2"
            && (key.startsWith("swipe") || key === "middleClick")
        width: parent.width
        height: Style.space(gesture ? 48 : 28)
        signal chosen()
        Rectangle {
            visible: row.stacked && row.enabled && (row.highlighted || row.focused || chooser.popupOpen)
            anchors.fill: parent
            color: "#e4efff"
            border.color: "#97bff2"
            radius: Style.space(3)
        }
        HoverHandler { id: gestureHover; enabled: row.gesture && !row.scope }
        Loader {
            id: illustration
            active: row.visible && row.gesture && choiceLabel.visible
            x: row.stacked ? Math.round((parent.width - width) / 2) : 0
            y: row.stacked ? Style.space(5) : Math.round((parent.height - height) / 2)
            width: Style.space(58)
            height: Style.space(36)
            sourceComponent: TriggerPreview {
                Accessible.role: Accessible.Button
                Accessible.name: choiceLabel.text
                Accessible.ignored: !canPlay
                Accessible.onPressAction: play()
                viewport: scroll
                small: true
                fingers: row.captionKey === "middleClick" ? 0 : 2
                trigger: ({pinchIn: "contract", pinchOut: "expand", middleClick: "middleButton"})[row.captionKey] ?? row.captionKey
                highlighted: row.focused || row.highlighted || gestureHover.hovered
            }
        }
        LabelText {
            id: choiceLabel
            Accessible.ignored: !row.fixedCell
            visible: row.stacked || row.fieldWidth < row.width
            x: illustration.active && !row.stacked ? illustration.width + Style.space(8) : 0
            y: illustration.active && row.stacked ? illustration.y + illustration.height : 0
            height: row.stacked || row.narrow ? chooser.y - y : parent.height
            width: row.stacked || row.narrow ? parent.width - x
                : Math.max(0, parent.width - row.fieldWidth - x - Style.space(5))
            horizontalAlignment: row.stacked ? Text.AlignHCenter : Text.AlignLeft
            color: !row.enabled ? "#77776d" : row.stacked ? "#164b94" : "black"
            text: dialog.strings.t(row.captionKey)
            wrapMode: row.gesture && !row.stacked ? Text.Wrap : Text.NoWrap
            elide: Text.ElideRight
            HoverHandler { id: labelHover }
            LunaTip {
                visible: choiceLabel.truncated && labelHover.hovered
                text: choiceLabel.text
            }
        }
        Ui.Dropdown {
            id: chooser
            visible: !row.fixedCell
            enabled: row.fieldEnabled
            anchors.right: parent.right
            anchors.rightMargin: row.stacked ? Style.space(6) : 0
            y: row.stacked ? parent.height - height - Style.space(7)
                : row.narrow ? parent.height - height - Style.space(3) : Math.round((parent.height - height) / 2)
            width: row.stacked ? parent.width - 2 * anchors.rightMargin
                : row.narrow ? parent.width - choiceLabel.x : row.fieldWidth
            Accessible.role: Accessible.ComboBox
            Accessible.name: row.scope ? row.scope + " " + choiceLabel.text : choiceLabel.text
            Accessible.description: currentLabel()
            Accessible.expandable: true
            Accessible.expanded: popupOpen
            Accessible.focusable: true
            Accessible.focused: row.focused
            Accessible.onPressAction: if (visible && enabled) {
                selector.trigger?.forceActiveFocus()
                toggle()
            }
            rowHeight: Style.space(22)
            foreground: "black"
            background: "white"
            accent: "#316ac5"
            Binding on value { value: dialog.windows[row.key] }
            options: WindowOptions.choices(row.key).map(id => {
                const label = row.key.startsWith("bar") && id === "centerWindow" ? "restorePositions" : id
                return {value: id, label: dialog.strings.t(label, label)}
            })
            onChanged: value => {
                dialog.preferences.setWindowOption(row.key, value)
                row.chosen()
            }
        }
        SelectorStyle { id: selector; control: chooser }
        Grid {
            id: cells
            visible: row.fixedCell
            anchors.verticalCenter: chooser.verticalCenter
            anchors.horizontalCenter: chooser.horizontalCenter
            columns: 3
            rows: dialog.windows.grid === "3x3" ? 3 : 2
            spacing: 1
            readonly property int column: row.key.endsWith("Left") ? 0 : row.key.endsWith("Right") ? 2 : 1
            readonly property int line: /Up|Top/.test(row.key) ? 0 : /Down|Bottom/.test(row.key) ? rows - 1 : 1
            readonly property bool fullColumn: rows === 2 && ["swipeLeft", "swipeRight", "middleClick"].includes(row.key)
            Repeater {
                model: cells.visible ? cells.rows * cells.columns : 0
                delegate: Rectangle {
                    required property int index
                    width: Style.space(16)
                    height: Style.space(cells.rows === 3 ? 6 : 9)
                    border.color: "#a2a093"
                    color: index % 3 === cells.column && (cells.fullColumn || Math.floor(index / 3) === cells.line)
                        ? "#316ac5" : "white"
                }
            }
        }
    }

    // Match each choice to its physical edge or swipe direction. Tab
    // follows the same reading order when a narrow screen needs one column.
    component Directions: Item {
        id: directions
        required property bool edges
        readonly property bool spatial: width >= Style.space(445)
        readonly property int spacing: Style.space(7)
        readonly property int cellWidth: Math.floor((width - 2 * spacing) / 3)
        readonly property int cellHeight: Style.space(edges ? 60 : 100)
        readonly property int rowHeight: Style.space(edges ? 28 : 48)
        readonly property var keys: edges
            ? ["edgeTopLeft", "edgeUp", "edgeTopRight", "edgeLeft", "edgeRight",
               "edgeBottomLeft", "edgeDown", "edgeBottomRight"]
            : ["swipeTopLeft", "swipeUp", "swipeTopRight", "swipeLeft", "middleClick", "swipeRight",
               "swipeBottomLeft", "swipeDown", "swipeBottomRight"]
        property string current: edges ? "edgeLeft" : ""
        width: parent.width
        height: spatial ? 3 * cellHeight + 4 * spacing : keys.length * rowHeight
        Repeater {
            model: directions.keys
            delegate: Choice {
                id: direction
                required property string modelData
                required property int index
                readonly property int position: directions.edges && index >= 4 ? index + 1 : index
                key: modelData
                stacked: directions.spatial
                width: stacked ? directions.cellWidth : directions.width
                height: stacked ? directions.cellHeight : directions.rowHeight
                x: stacked ? position % 3 * (width + directions.spacing) : 0
                y: stacked ? directions.spacing + Math.floor(position / 3) * (height + directions.spacing) : index * height
                highlighted: directions.edges ? directions.current === key : hover.hovered
                onFocusedChanged: if (focused) directions.current = key
                onChosen: directions.current = key
                HoverHandler {
                    id: hover
                    onHoveredChanged: if (hovered) directions.current = direction.key
                }
            }
        }
    }

    component SettingSlider: Item {
        id: range
        required property string key
        required property int minimum
        required property int maximum
        required property int current
        required property string display
        readonly property int preview: slider.liveValue
        signal picked(int value)
        width: parent.width
        height: Style.space(26)
        LabelText {
            height: parent.height
            width: slider.x
            Accessible.ignored: true
            text: dialog.strings.t(range.key)
            elide: Text.ElideRight
        }
        SettingsSlider {
            id: slider
            Accessible.name: dialog.strings.t(range.key)
            Accessible.description: amount.text
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: amount.left
            width: Math.max(Style.space(70), Math.round(parent.width * 0.55) - amount.width)
            current: range.current
            minimum: range.minimum
            maximum: range.maximum
            onReleased: value => range.picked(value)
        }
        LabelText {
            id: amount
            Accessible.ignored: true
            anchors.right: parent.right
            width: Math.max(Style.space(64), implicitWidth + Style.space(6))
            height: parent.height
            horizontalAlignment: Text.AlignRight
            text: range.display
        }
    }

    component Range: SettingSlider {
        property string unit: dialog.strings.t("unit.pixels")
        current: dialog.windows[key]
        minimum: WindowOptions.ranges[key][0]
        maximum: WindowOptions.ranges[key][1]
        display: unit.arg(I18n.formatNumber(preview))
        onPicked: value => dialog.preferences.setWindowOption(key, value)
    }

    Rectangle {
        id: pane
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            bottom: closeButton.top
            bottomMargin: Style.space(10) + (prompt.visible ? Math.max(0, prompt.height - closeButton.height) : 0)
        }
        color: "#fbfbfa"
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#aca899"
        }
    }

    SettingsNavigation {
        id: navigation
        anchors { top: pane.top; bottom: pane.bottom; left: pane.left }
        width: dialog.compact ? pane.width : Style.space(212)
        visible: !dialog.compact || dialog.browsing
        compact: dialog.compact
        strings: dialog.strings
        page: dialog.page
        modifiedTabs: dialog.modifiedTabs
        onPicked: (page, match) => {
            // Direct matches for the quick controls still reveal the exact setting.
            if (page === "logiTab" && !logi.changed)
                dialog.quickLogi = match.startsWith("logi.") || ["touchMouse", "touchKeyboard"].includes(match)
            const readingDevice = page === "logiTab" && dialog.quickLogi && (!logi.active || logi.busy) && !logi.changed
            dialog.page = page
            dialog.browsing = false
            dialog.focusPage()
            logi.pendingMatch = readingDevice ? match : ""
            if (page === "abcmTab") abcm.item?.reveal(match)
            else if (match && !readingDevice) Qt.callLater(scroll.revealMatch, match)
        }
    }

    Item {
        id: header
        visible: !dialog.browsing
        anchors {
            top: pane.top
            left: dialog.compact ? pane.left : navigation.right
            right: pane.right
            leftMargin: Style.space(16)
            rightMargin: Style.space(16)
        }
        height: Style.space(55)
        Image {
            id: emblem
            width: Style.space(32)
            height: width
            source: "art/" + navigation.current.icon + ".png"
            anchors.verticalCenter: parent.verticalCenter
            mipmap: true
        }
        LabelText {
            anchors {
                left: emblem.right
                leftMargin: Style.space(10)
                right: logiSwitch.visible ? logiSwitch.left : menuButton.visible ? menuButton.left : parent.right
                rightMargin: Style.space(6)
                verticalCenter: parent.verticalCenter
            }
            text: dialog.strings.t(navigation.current.id)
            Accessible.ignored: true
            wrapMode: dialog.compact && about.visible ? Text.Wrap : Text.NoWrap
            maximumLineCount: 2
            font.bold: true
            font.pixelSize: Style.space(18)
            color: "#153f91"
            elide: Text.ElideRight
        }
        LunaButton {
            id: logiSwitch
            visible: dialog.logiTab
            enabled: !logi.changed && !logi.busy
            anchors {
                right: menuButton.visible ? menuButton.left : parent.right
                rightMargin: menuButton.visible ? Style.space(6) : 0
                verticalCenter: parent.verticalCenter
            }
            text: dialog.strings.t(dialog.fullLogi ? "logi.quick" : "logi.fullPanel")
            onClicked: {
                dialog.quickLogi = dialog.fullLogi
                scroll.reset()
            }
        }
        LunaButton {
            id: menuButton
            visible: dialog.compact
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: dialog.strings.t("settingsAll")
            onClicked: dialog.openNavigation()
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: Style.space(2)
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#ff9c17" }
                GradientStop { position: 0.44; color: "#ffdb8b" }
                GradientStop { position: 1; color: "#fbfbfa" }
            }
        }
    }

    Loader {
        id: logiDesktop
        anchors.fill: scroll
        anchors.rightMargin: Style.space(12)
        active: dialog.fullLogi && !dialog.browsing && dialog.visible && dialog.Window.visibility !== Window.Hidden
        sourceComponent: OpenLogiDesktop {
            strings: dialog.strings
            onOpenPackages: dialog.configure("updates")
        }
    }

    SettingsForm {
        id: scroll
        Accessible.name: dialog.strings.t(navigation.current.id)
        visible: !dialog.browsing && !dialog.fullLogi
        anchors {
            top: header.bottom
            left: header.left
            right: pane.right
            bottom: pane.bottom
            topMargin: Style.space(10)
            bottomMargin: Style.space(10)
            rightMargin: Style.space(4)
        }
        form: sections
        onHeightChanged: if (prompt.action === "uninstall") keepInView(uninstallSection)

        function revealMatch(key) {
            let target = findLabel(dialog.strings.t(key, key))
            if (resources.item && key.startsWith("resource.")) {
                target = resources.item.reveal(key.slice("resource.".length)) ?? target
            }
            if (target instanceof Text && (target.parent instanceof PreferenceChoice
                       || target.parent instanceof Choice || target.parent instanceof SettingSlider)) {
                target = target.parent
                if (target.enabled && !target.fixedCell)
                    target.nextItemInFocusChain(true)?.forceActiveFocus(Qt.TabFocusReason)
            } else if (target?.activeFocusOnTab && target.enabled) {
                target.forceActiveFocus(Qt.TabFocusReason)
            }
            reveal(target)
        }

        Column {
            id: sections
            width: scroll.formWidth
            spacing: Style.space(12)
            Loader {
                active: dialog.page === "widget.tab"
                visible: active
                width: sections.width
                sourceComponent: WidgetSettings {
                    service: dialog.widgets
                    outputName: dialog.outputName
                }
            }
            Section {
                visible: dialog.page === "desktop"
                title: dialog.strings.t("wallpaper")
                contentItem: Loader {
                    active: dialog.page === "desktop"
                    sourceComponent: WallpaperSettings {
                        strings: dialog.strings
                        desktop: dialog.desktopGrid
                        onBrowse: dialog.configure("wallpaper")
                        onChoose: path => dialog.chooseWallpaper(path)
                    }
                }
            }
            Loader {
                width: sections.width
                active: dialog.page === "shelfTab"
                visible: active
                sourceComponent: ShelfSettings { host: dialog.preferences }
            }
            Loader {
                width: sections.width
                active: dialog.page === "clipTab"
                visible: active
                sourceComponent: SelectionSettings { host: dialog.preferences }
            }
            Loader {
                width: sections.width
                active: dialog.page === "calendarSettings"
                visible: active
                sourceComponent: CalendarSettings { host: dialog.preferences }
            }
            Section {
                visible: dialog.page === "desktop"
                title: dialog.strings.t("desktopIcons")
                contentItem: Column {
                    spacing: Style.space(6)
                    Grid {
                        id: iconOptions
                        width: parent.width
                        columns: width < Style.space(345) ? 1 : 2
                        columnSpacing: Style.space(12)
                        readonly property int fieldWidth: Math.floor((width + columnSpacing) / columns) - columnSpacing
                        Option { width: iconOptions.fieldWidth; key: "showIcons" }
                        Option { width: iconOptions.fieldWidth; key: "largeIcons" }
                        Option { width: iconOptions.fieldWidth; key: "autoArrange" }
                        Option { width: iconOptions.fieldWidth; key: "alignToGrid"; enabled: !dialog.preferences.autoArrange }
                        GridCount { width: iconOptions.fieldWidth; key: "iconColumns"; axis: dialog.desktopGrid.horizontal }
                        GridCount { width: iconOptions.fieldWidth; key: "iconRows"; axis: dialog.desktopGrid.vertical }
                        PreferenceChoice {
                            width: iconOptions.fieldWidth
                            caption: dialog.strings.t("settingsSort")
                            selection: dialog.preferences.sortMode
                            choices: ["", ...dialog.preferences.sortModes].map(id => ({
                                value: id, label: dialog.strings.t(id || "manualOrder").replace(/\([A-Z]\)$/, "")
                            }))
                            onPicked: value => {
                                if (value !== selection) dialog.sortIcons(value, false)
                            }
                        }
                        LunaCheck {
                            width: iconOptions.fieldWidth
                            height: Style.space(30)
                            enabled: !!dialog.preferences.sortMode
                            text: dialog.strings.t("descending")
                            checked: enabled && dialog.preferences.descending
                            onPicked: next => dialog.sortIcons(dialog.preferences.sortMode, next)
                        }
                    }
                    LunaButton {
                        text: dialog.strings.t("shortcuts")
                        onClicked: dialog.configure("add")
                    }
                }
            }
            Section {
                id: languageSection
                visible: dialog.page === "desktop"
                title: dialog.strings.t("displayLanguage")
                contentItem: Flow {
                    spacing: Style.space(10)
                    LunaButton {
                        id: languageButton
                        width: Math.min(implicitWidth, parent.width)
                        text: dialog.strings.t("changeLanguage")
                        enabled: !dialog.savingDevice
                        Accessible.description: languageHint.text
                        onClicked: dialog.configure("language")
                    }
                    LabelText {
                        id: languageHint
                        width: parent.width - languageButton.width >= Style.space(210)
                            ? parent.width - languageButton.width - parent.spacing : parent.width
                        height: Math.max(implicitHeight, languageButton.height)
                        text: dialog.strings.t("displayLanguageHint").arg(I18n.localeSettings.name ?? I18n.language)
                        wrapMode: Text.Wrap
                    }
                }
            }
            Section {
                id: uninstallSection
                visible: dialog.page === "desktop"
                title: "Omarchy XP"
                art: "remove"
                contentItem: Flow {
                    id: uninstallRow
                    spacing: Style.space(10)
                    readonly property bool stacked: width - uninstallButton.implicitWidth < Style.space(210)
                    LabelText {
                        id: uninstallHint
                        width: uninstallRow.stacked ? parent.width : parent.width - uninstallButton.width - parent.spacing
                        height: Math.max(implicitHeight, uninstallButton.height)
                        text: dialog.strings.t("settingsUninstallHint")
                        wrapMode: Text.Wrap
                    }
                    LunaButton {
                        id: uninstallButton
                        width: Math.min(implicitWidth, parent.width)
                        enabled: !dialog.savingDevice
                        text: dialog.strings.t("settingsUninstall")
                        Accessible.description: uninstallHint.text
                        onClicked: prompt.request("uninstall")
                    }
                }
            }
            Section {
                visible: dialog.page === "settingsStart"
                title: dialog.strings.t("settingsAvatar")
                contentItem: Column {
                    spacing: Style.space(12)
                    BorderImage {
                        width: parent.width
                        height: Style.space(68)
                        source: "art/header.png"
                        border { left: 59; right: 60 }
                        Rectangle {
                            id: picture
                            x: Style.space(10)
                            anchors.verticalCenter: parent.verticalCenter
                            width: Style.space(49)
                            height: width
                            radius: Style.space(4)
                            border.color: "#b7d1f3"
                            Avatar { anchors.fill: parent; anchors.margins: Style.space(2) }
                        }
                        LabelText {
                            anchors {
                                left: picture.right
                                leftMargin: Style.space(10)
                                right: parent.right
                                rightMargin: Style.space(10)
                                verticalCenter: parent.verticalCenter
                            }
                            text: Quickshell.env("USER") || "Omarchy"
                            elide: Text.ElideRight
                            color: "white"
                            style: Text.Raised
                            styleColor: "#09428b"
                            font.bold: true
                            font.pixelSize: Style.space(18)
                        }
                    }
                    LunaButton {
                        text: dialog.strings.t("changePicture")
                        onClicked: dialog.configure("avatar")
                    }
                }
            }
            Section {
                visible: dialog.page === "settingsStart"
                title: dialog.strings.t("startAndTray")
                art: "apps"
                contentItem: Column {
                    Option { key: "hoverMenus" }
                    Option { key: "autoHideTray" }
                }
            }
            Section {
                visible: dialog.page === "settingsStart"
                title: dialog.strings.t("sounds")
                art: "audio"
                contentItem: Column {
                    spacing: Style.space(6)
                    Option { key: "eventSounds" }
                    LunaButton {
                        text: dialog.strings.t("soundPreview")
                        enabled: dialog.preferences.eventSounds
                        onClicked: dialog.preferences.previewSound()
                    }
                }
            }
            Section {
                id: releaseSettings
                visible: dialog.page === "settingsSystem"
                title: dialog.strings.t("themeUpdates")
                art: "omarchy"
                readonly property var updater: dialog.preferences.themeUpdater
                contentItem: Column {
                    spacing: Style.space(6)
                    LabelText {
                        width: parent.width
                        wrapMode: Text.Wrap
                        font.bold: true
                        Accessible.role: releaseSettings.updater.state === "failed" ? Accessible.AlertMessage : Accessible.StaticText
                        Accessible.name: text
                        color: releaseSettings.updater.state === "failed" ? "#993300" : "#164b94"
                        text: {
                            const service = releaseSettings.updater
                            const status = dialog.strings.t("release." + service.state)
                            return "Luna " + (service.version || "—") + " · "
                                + (service.state === "available" ? status.arg(service.report.latest) : status)
                        }
                    }
                    Flow {
                        width: parent.width
                        spacing: Style.space(6)
                        LunaButton {
                            text: dialog.strings.t("themeCheck")
                            enabled: releaseSettings.updater.active && !releaseSettings.updater.busy
                            onClicked: releaseSettings.updater.check(false)
                        }
                        LunaButton {
                            visible: releaseSettings.updater.available
                            enabled: !releaseSettings.updater.busy && !dialog.savingDevice
                            text: dialog.strings.t("themeInstall")
                            onClicked: prompt.request("installThemeUpdate")
                        }
                    }
                    UpdateFrequency { theme: true }
                    Option { key: "themeAutoInstall"; enabled: dialog.preferences.themeUpdateMinutes > 0 }
                    LabelText {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: dialog.strings.t("themeUpdateHint")
                    }
                }
            }
            Section {
                visible: dialog.page === "settingsSystem"
                title: dialog.strings.t("updatesTitle")
                art: "updates"
                contentItem: Column {
                    spacing: Style.space(8)
                    UpdateFrequency {}
                    Option { key: "autoUpdateAppImages"; enabled: dialog.preferences.updateInterval > 0 }
                    LunaButton {
                        text: dialog.strings.t("openUpdates")
                        onClicked: dialog.configure("updates")
                    }
                }
            }
            Section {
                visible: dialog.page === "settingsSystem"
                title: dialog.strings.t("cableViewer")
                art: "usb"
                contentItem: Column {
                    Option { key: "cablePeek" }
                    Option { key: "cableResident"; enabled: dialog.preferences.cablePeek }
                    Option { key: "cableEdge"; enabled: dialog.preferences.cablePeek }
                    Item { width: 1; height: Style.space(8) }
                    LunaButton {
                        enabled: dialog.preferences.cablePeek
                        text: dialog.strings.t("cableShow")
                        onClicked: dialog.configure("cables")
                    }
                }
            }
            OmarchySettings { host: dialog }
            OmarchyPlugins { host: dialog }
            Loader {
                width: sections.width
                visible: dialog.page === "nearbyTab"
                active: visible
                sourceComponent: NearbySettings { host: dialog.preferences }
            }
            HotCornerSettings {
                visible: dialog.page === "hotCorners"
                preferences: dialog.preferences
                strings: dialog.strings
            }
            Loader {
                width: sections.width
                active: dialog.page === "touchpadTab"
                visible: active
                sourceComponent: TouchpadSettings { host: dialog.preferences }
            }
            Section {
                visible: dialog.page === "settingsSnap"
                title: dialog.strings.t("edgeActions")
                contentItem: Column {
                    Option { key: "edgeSnap" }
                    Directions {
                        id: edgeMap
                        edges: true
                        enabled: dialog.windows.edgeSnap
                    }
                    Range { key: "distance"; enabled: dialog.windows.edgeSnap }
                    Range { key: "corner"; enabled: dialog.windows.edgeSnap }
                }
            }
            Section {
                id: snap
                visible: dialog.page === "settingsSnap"
                title: dialog.strings.t("previewTitle")
                readonly property string action: dialog.windows[edgeMap.current]
                contentItem: Column {
                    Option { key: "preview" }
                    Item {
                        id: snapBody
                        width: parent.width
                        height: snapControls.height + (edgeMap.spatial ? 0 : example.height + Style.space(6))
                        Loader {
                            id: example
                            active: dialog.page === "settingsSnap"
                            parent: edgeMap.spatial ? edgeMap : snapBody
                            width: Math.round(height * 1.7)
                            height: edgeMap.spatial ? edgeMap.cellHeight : Style.space(84)
                            y: edgeMap.spatial ? edgeMap.cellHeight + 2 * edgeMap.spacing : snapControls.height + Style.space(6)
                            anchors.horizontalCenter: parent.horizontalCenter
                            sourceComponent: DesktopPreview {
                                desktop: dialog.desktopGrid
                                showIcons: false
                                Rectangle {
                                    readonly property int borderSize: Math.min(thickness.preview, Math.floor(height / 2))
                                    readonly property color outline: ({blue: "#2689ff", green: "#5abb39",
                                        gold: "#ffbd28", white: "#ffffff"})[dialog.windows.outline]
                                    visible: dialog.windows.edgeSnap && dialog.windows.preview && snap.action !== "disabled"
                                    x: 2 + (/right/i.test(snap.action) ? width : 0)
                                    y: 2 + (/bottom/i.test(snap.action) ? height : 0)
                                    width: (parent.width - 4) / (/left|right/i.test(snap.action) ? 2 : 1)
                                    height: (parent.height - parent.taskbarHeight - 4) / (/top|bottom/i.test(snap.action) ? 2 : 1)
                                    color: "transparent"
                                    border.width: borderSize
                                    border.color: Qt.rgba(outline.r, outline.g, outline.b, opacitySetting.preview / 100)
                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.margins: parent.borderSize
                                        color: "#47000000"
                                    }
                                }
                            }
                        }
                        Column {
                            id: snapControls
                            enabled: dialog.windows.preview
                            width: parent.width
                            Choice { key: "outline" }
                            Range { id: thickness; key: "thickness" }
                            Range { id: opacitySetting; key: "opacity"; unit: "%1%" }
                        }
                    }
                }
            }
            Option {
                visible: dialog.page === "titleGestures" || dialog.page === "settingsBar" || dialog.page === "settingsLayout"
                key: "gestures"
            }
            Section {
                visible: dialog.page === "titleGestures"
                title: dialog.strings.t("touchpadTab")
                contentItem: Column {
                    enabled: dialog.windows.gestures
                    Choice { key: "grid" }
                    Directions { edges: false }
                    Choice { key: "pinchIn" }
                    Choice { key: "pinchOut" }
                }
            }
            // Compare the two actions for each gesture while both column
            // headings fit on screen. Keep the scope beside its controls
            // when scrolling through the compact version.
            Repeater {
                readonly property bool paired: scroll.width >= Style.space(514) && scroll.height >= Style.space(355)
                model: dialog.page !== "settingsBar" ? [] : paired ? ["both"] : ["button", "bar"]
                delegate: Section {
                    id: targets
                    required property string modelData
                    readonly property bool paired: modelData === "both"
                    readonly property int gap: Style.space(12)
                    readonly property int field: Math.floor((availableWidth - Style.space(174) - gap) / 2)
                    title: dialog.strings.t(paired ? "touchpadTab" : modelData + "Title")
                    art: paired ? "" : modelData === "button" ? "apps" : "desktop"
                    contentItem: Column {
                        enabled: dialog.windows.gestures
                        Option { key: "taskButtons"; visible: targets.modelData !== "bar" }
                        Option { key: "emptyBar"; visible: targets.modelData !== "button" }
                        Item {
                            visible: targets.paired
                            width: parent.width
                            height: Style.space(37)
                            Row {
                                anchors.bottom: parent.bottom
                                spacing: targets.gap
                                Repeater {
                                    model: ["touchInput", "buttonTitle", "barTitle"]
                                    delegate: LabelText {
                                        required property string modelData
                                        required property int index
                                        text: dialog.strings.t(modelData)
                                        color: "#164b94"
                                        font.bold: true
                                        width: index ? targets.field : targets.availableWidth - 2 * (targets.field + targets.gap)
                                        height: Style.space(28)
                                    }
                                }
                            }
                        }
                        Repeater {
                            model: ["Up", "Down", "Left", "Right", "In", "Out"]
                            delegate: Row {
                                id: mapping
                                required property string modelData
                                property bool secondFocused: false
                                width: targets.availableWidth
                                spacing: targets.gap
                                HoverHandler { id: mappingHover }
                                Repeater {
                                    model: targets.paired ? ["button", "bar"] : [targets.modelData]
                                    delegate: Choice {
                                        required property string modelData
                                        required property int index
                                        width: !targets.paired ? mapping.width : index ? targets.field
                                            : mapping.width - targets.field - targets.gap
                                        highlighted: mappingHover.hovered || mapping.secondFocused
                                        onFocusedChanged: if (index === 1) mapping.secondFocused = focused
                                        fieldWidth: targets.paired ? targets.field : Math.round(width * 0.55)
                                        key: modelData + mapping.modelData
                                        scope: dialog.strings.t(modelData + "Title")
                                        fieldEnabled: modelData === "bar" ? dialog.windows.emptyBar : dialog.windows.taskButtons
                                        enabled: fieldEnabled || (targets.paired && dialog.windows.emptyBar)
                                    }
                                }
                            }
                        }
                    }
                }
            }
            DraftEditor {
                id: touchEditor
                tab: "touchTab"
                sourceComponent: TouchOperations {
                    strings: dialog.strings
                    preferences: dialog.preferences
                    viewport: scroll
                }
            }
            Section {
                visible: dialog.page === "sensitivity"
                title: dialog.strings.t("touchTab")
                art: "trigger"
                contentItem: Column {
                    Range { key: "holdTime"; unit: dialog.strings.t("unit.milliseconds") }
                    Range { key: "turnAngle"; unit: "%1°" }
                    Option { key: "touchPreview" }
                }
            }
            Section {
                visible: dialog.page === "sensitivity"
                title: dialog.strings.t("sharedGestures")
                art: "settings"
                contentItem: Column {
                    Range { key: "threshold" }
                    Range { key: "pinch"; unit: "%1%" }
                    Range { key: "timeout"; unit: dialog.strings.t("unit.milliseconds") }
                    Option { key: "invert" }
                }
            }
            Section {
                visible: dialog.inputGeneral
                title: dialog.strings.t("inputSource")
                art: "editor"
                contentItem: Column {
                    InputCheck { option: "enabled" }
                    InputChoice {
                        option: "fallback"
                        choices: Inputs.sourceChoices(dialog.preferences.inputStatus.sources, dialog.strings,
                                                      false, dialog.inputOptions.fallback)
                    }
                    InputCheck { option: "taskbar" }
                    LabelText {
                        width: parent.width
                        topPadding: Style.space(6)
                        wrapMode: Text.Wrap
                        color: "#464638"
                        text: dialog.strings.t("inputFallbackHint")
                    }
                }
            }
            Section {
                visible: dialog.inputGeneral
                title: dialog.strings.t("inputIndicator")
                art: "appearance"
                contentItem: Column {
                    InputCheck { option: "onSwitch" }
                    InputCheck { option: "onFocus" }
                    InputCheck { option: "onHold" }
                    InputChoice { option: "position"; choices: Inputs.choices(Inputs.positions, dialog.strings) }
                    InputChoice {
                        option: "duration"
                        choices: Inputs.durations.map(ms => ({
                            value: String(ms), label: dialog.strings.t("inputSeconds").arg(I18n.formatNumber(ms / 1000))
                        }))
                    }
                    Row {
                        topPadding: Style.space(7)
                        spacing: Style.space(10)
                        LunaButton {
                            id: previewInput
                            enabled: !!dialog.preferences.inputSource
                            text: dialog.strings.t("inputPreview")
                            onClicked: dialog.preferences.inputCommand("show")
                        }
                        LabelText {
                            width: parent.parent.width - previewInput.width - parent.spacing
                            height: previewInput.height
                            elide: Text.ElideRight
                            text: dialog.preferences.inputSource?.label ?? dialog.strings.t("inputEmpty")
                        }
                    }
                }
            }
            LabelText {
                visible: dialog.inputGeneral && !!dialog.preferences.inputStatus.warning
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
                width: sections.width
                wrapMode: Text.Wrap
                color: "#aa1500"
                text: dialog.preferences.inputStatus.warning ? dialog.strings.t(dialog.preferences.inputStatus.warning) : ""
            }
            DraftEditor {
                id: abcm
                tab: "abcmTab"
                sourceComponent: AbcmSettings {
                    strings: dialog.strings
                    availableHeight: scroll.height
                    onNotice: scroll.contentY = 0
                    onReady: key => Qt.callLater(() => {
                        if (abcm.visible && !navigation.searching) scroll.revealMatch(key)
                    })
                }
            }
            InputEditor { id: ruleEditor; tab: "inputRules" }
            InputEditor { id: keyEditor; tab: "settingsKeys" }
            Loader {
                id: resources
                width: sections.width
                active: dialog.page === "resourceTab"
                visible: active
                sourceComponent: ResourceSettings {
                    preferences: dialog.preferences
                    strings: dialog.strings
                }
            }
            Loader {
                width: sections.width
                active: dialog.page === "settingsMcp"
                visible: active
                sourceComponent: McpSettings {
                    preferences: dialog.preferences
                    strings: dialog.strings
                }
            }
            Loader {
                id: about
                width: sections.width
                visible: dialog.page === "settingsAbout"
                active: visible && dialog.Window.visibility !== Window.Hidden
                sourceComponent: AboutSettings {
                    strings: dialog.strings
                }
            }
            Section {
                visible: dialog.logiTab
                title: "OpenLogi"
                art: "computer"
                contentItem: OpenLogi {
                    id: logi
                    active: dialog.logiTab && scroll.visible && dialog.Window.visibility !== Window.Hidden
                    strings: dialog.strings
                    property string pendingMatch: ""
                    onActiveChanged: if (!active) pendingMatch = ""
                    onSnapshotChanged: {
                        if (!pendingMatch) return
                        if (active && !navigation.searching) Qt.callLater(scroll.revealMatch, pendingMatch)
                        pendingMatch = ""
                    }
                    onOpenPackages: dialog.configure("updates")
                }
            }
            Section {
                visible: dialog.logiTab && (logi.dpi.length > 0 || logi.rates.length > 0)
                title: dialog.strings.t(logi.dpi.length ? "logi.motion" : "logi.connection")
                art: logi.dpi.length ? "pointer" : "config"
                contentItem: Column {
                    spacing: Style.space(6)
                    enabled: !logi.busy
                    SettingSlider {
                        visible: logi.dpi.length > 0
                        key: "logi.speed"
                        minimum: 0
                        maximum: Math.max(0, logi.dpi.length - 1)
                        current: Math.max(0, logi.dpi.indexOf(logi.draft.dpi))
                        display: dialog.strings.t("unit.dpi").arg(I18n.formatNumber(logi.dpi[preview] ?? 0))
                        onPicked: value => logi.edit("dpi", logi.dpi[value])
                    }
                    PreferenceChoice {
                        visible: logi.rates.length > 0
                        caption: dialog.strings.t("logi.rate")
                        selection: String(logi.draft["report-rate"] ?? "")
                        choices: logi.rates.map(hz => ({value: String(hz), label: dialog.strings.t("unit.hertz").arg(I18n.formatNumber(hz))}))
                        onPicked: value => logi.edit("report-rate", Number(value))
                    }
                }
            }
            Section {
                visible: dialog.logiTab && !!logi.draft.wheel
                title: dialog.strings.t("logi.wheel")
                art: "mouse"
                contentItem: Column {
                    spacing: Style.space(6)
                    enabled: !logi.busy
                    PreferenceChoice {
                        caption: dialog.strings.t("logi.mode")
                        selection: logi.draft.wheel ?? ""
                        choices: ["auto", "fixed", "free"].map(mode => ({
                            value: mode, label: dialog.strings.t("logi." + mode)
                        }))
                        onPicked: value => {
                            if (value === "auto" && logi.draft.threshold < 8) logi.edit("threshold", 8)
                            logi.edit("wheel", value)
                        }
                    }
                    SettingSlider {
                        visible: logi.draft.wheel === "auto"
                        key: "logi.threshold"
                        minimum: 8
                        maximum: Math.max(50, logi.snapshot.values?.threshold ?? 0)
                        current: logi.draft.threshold ?? 16
                        display: dialog.strings.t("logi.rps").arg(I18n.formatNumber(preview / 4))
                        onPicked: value => logi.edit("threshold", value)
                    }
                    LabelText {
                        visible: logi.draft.wheel === "auto"
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: dialog.strings.t("logi.autoHint")
                    }
                }
            }
            Section {
                visible: dialog.logiTab && !logi.device?.problem && ["mouse", "trackball"].includes(logi.device?.kind)
                title: dialog.strings.t("logi.buttons")
                art: "settings"
                contentItem: Column {
                    spacing: Style.space(7)
                    LabelText {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: dialog.strings.t("logi.buttonsHint")
                    }
                    LunaButton {
                        text: dialog.strings.t("logi.assign")
                        enabled: !logi.busy
                        onClicked: {
                            const editing = touchEditor.item?.changed
                            navigation.clearSearch()
                            dialog.page = "touchTab"
                            dialog.focusPage()
                            if (!editing) touchEditor.item.selectMouse()
                        }
                    }
                }
            }
            Section {
                visible: dialog.logiTab && "fn" in logi.draft
                title: dialog.strings.t("touchKeyboard")
                art: "keyboard"
                contentItem: Column {
                    enabled: !logi.busy
                    spacing: Style.space(4)
                    LunaCheck {
                        width: parent.width
                        text: dialog.strings.t("logi.fn")
                        checked: logi.draft.fn === true
                        onPicked: next => logi.edit("fn", next)
                    }
                    LabelText {
                        width: parent.width
                        leftPadding: Style.space(19)
                        wrapMode: Text.Wrap
                        text: dialog.strings.t(logi.draft.fn ? "logi.mediaWithFn" : "logi.keysWithFn")
                    }
                }
            }
            Section {
                visible: dialog.page === "settingsLayout"
                title: dialog.strings.t("gridTitle")
                art: "computer"
                contentItem: Column {
                    Range { key: "gap" }
                    Option { key: "dragRestore" }
                    Option { key: "resizeAdjacent" }
                    Option { key: "focusAfterSnap" }
                    Option { key: "movePointer" }
                }
            }
            Section {
                visible: dialog.page === "settingsLayout"
                title: dialog.strings.t("modifiers")
                art: "config"
                contentItem: Column {
                    enabled: dialog.windows.gestures
                    Choice { key: "anywhere" }
                    Choice { key: "displays" }
                    Choice { key: "spaces" }
                    Choice { key: "thirds" }
                    Option { key: "wheel" }
                    Option { key: "hotkeys" }
                    Choice { key: "keyboard"; enabled: dialog.windows.hotkeys }
                }
            }
        }
    }

    LunaButton {
        id: reset
        visible: dialog.windowPage && !dialog.browsing && !prompt.visible
        anchors.left: parent.left
        anchors.leftMargin: Style.space(13)
        anchors.bottom: closeButton.bottom
        text: dialog.strings.t("resetWindows")
        onClicked: prompt.request("reset")
    }
    SettingsConfirmation {
        id: prompt
        anchors {
            left: parent.left
            leftMargin: Style.space(13)
            right: closeButton.right
            bottom: closeButton.bottom
        }
        strings: dialog.strings
        modified: dialog.modified
        saving: dialog.savingDevice
        onActionChanged: if (action) dialog.browsing = false
        onRestorePageFocus: dialog.focusPage()
        onLeave: action => dialog.configure(action)
        onResetRequested: if (dialog.preferences.resetWindowOptions()) cancel()
        onUninstallRequested: {
            // The terminal wrapper evaluates this fixed command in its own shell.
            Util.execArgv(["omarchy-launch-floating-terminal-with-presentation",
                           '"$HOME/.config/omarchy/themes/omarchy-xp/luna" uninstall'])
            dialog.configure("close")
        }
    }
    LabelText {
        visible: !prompt.visible && !dialog.logiTab && !about.visible && !abcm.visible && !dialog.browsing && !reset.visible
        anchors {
            left: parent.left
            leftMargin: Style.space(14)
            right: closeButton.left
            rightMargin: Style.space(8)
            verticalCenter: closeButton.verticalCenter
        }
        text: dialog.strings.t(["touchTab", "inputRules", "settingsKeys"].includes(dialog.page)
                                ? "settingsSaveRules" : "settingsInstant")
        color: "#464638"
        wrapMode: Text.Wrap
    }
    Row {
        id: logiControls
        visible: logiDesktop.active && !prompt.visible
        anchors.left: parent.left
        anchors.leftMargin: Style.space(13)
        anchors.bottom: closeButton.bottom
        spacing: Style.space(7)
        LunaButton {
            visible: logiDesktop.item?.hasDialog ?? false
            text: dialog.strings.t("back")
            onClicked: logiDesktop.item.closeDialog()
        }
        LunaButton {
            visible: logiDesktop.item?.canEnlarge ?? false
            text: dialog.strings.t(logiDesktop.item?.enlarged ? "logi.fit" : "logi.enlarge")
            onClicked: logiDesktop.item.enlarged = !logiDesktop.item.enlarged
        }
    }
    LunaCheck {
        id: shortcutCheck
        visible: logiControls.visible && !!logiDesktop.item?.ready
        anchors.left: logiControls.right
        anchors.leftMargin: logiControls.width > 0 ? Style.space(10) : 0
        anchors.verticalCenter: closeButton.verticalCenter
        // Measure the full text independently of the elided label's layout.
        TextMetrics {
            id: shortcutLabel
            font: shortcutCheck.contentItem.font
            text: shortcutCheck.text
        }
        implicitWidth: indicator.width + spacing + Math.ceil(shortcutLabel.advanceWidth)
        width: Math.min(implicitWidth, Math.max(0, closeButton.x - x - Style.space(8)))
        text: dialog.strings.t("logi.sendShortcuts")
        checked: logiDesktop.item?.sendShortcuts ?? false
        onPicked: next => logiDesktop.item.setSendShortcuts(next)
    }
    Row {
        visible: ((logi.active && logi.hasSettings) || abcm.visible) && !prompt.visible && !dialog.browsing
        enabled: abcm.visible ? !!abcm.item?.hasDrafts && !abcm.item.busy : logi.changed && !logi.busy
        anchors.right: closeButton.left
        anchors.rightMargin: Style.space(7)
        anchors.bottom: closeButton.bottom
        spacing: Style.space(7)
        LunaButton {
            text: dialog.strings.t("logi.apply")
            primary: enabled
            onClicked: abcm.visible ? abcm.item.save() : logi.apply()
        }
        LunaButton {
            text: dialog.strings.t(dialog.width < Style.space(330) ? "touchUndo" : "logi.undo")
            onClicked: {
                if (abcm.visible) abcm.item.undo()
                else logi.draft = logi.snapshot.values
            }
        }
    }
    LunaButton {
        id: closeButton
        visible: !prompt.visible
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Style.space(13)
        primary: abcm.visible ? !abcm.item?.hasDrafts : !logi.active || !logi.changed
        text: dialog.strings.t(dialog.browsing ? "back" : "close")
        onClicked: {
            if (dialog.browsing) {
                navigation.clearSearch()
                dialog.browsing = false
                dialog.focusPage()
            } else dialog.dismiss()
        }
    }
}
