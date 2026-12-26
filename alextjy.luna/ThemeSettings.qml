pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons
import "../k1/qml" as Kit
import "../k1/qml/Tokens.js" as K1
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
    readonly property int preferredWidth: Style.space(fullLogi ? 1532 : 896)
    readonly property int preferredHeight: Style.space(fullLogi ? 968 : 612)
    readonly property bool compact: width < Style.space(fullLogi ? 1330 : 510)
    readonly property int inset: pane.inset
    property string page: "desktop"
    readonly property bool logiTab: page === "logiTab"
    property bool quickLogi: false
    readonly property bool fullLogi: logiTab && !quickLogi && !logi.changed
    readonly property bool windowPage: navRail.current.section === "windowTab" && page !== "hotCorners"
    readonly property bool inputGeneral: page === "inputTab"
    readonly property bool inputTab: inputGeneral || page === "inputRules" || page === "settingsKeys"
    readonly property bool configuringInput: inputTab && visible && enabled && Window.active
    readonly property var inputOptions: preferences.inputOptions
    readonly property var windows: preferences.windows
    property bool browsing: false
    readonly property bool showingPage: !browsing && !navRail.searching
    readonly property var ruleEditorItem: touchEditor.visible ? touchEditor.item
        : ruleEditor.visible ? ruleEditor.item : keyEditor.visible ? keyEditor.item : null
    readonly property var editors: [touchEditor, ruleEditor, keyEditor, abcm]
    readonly property var modifiedTabs: editors.filter(loader => loader.item?.hasDrafts)
        .map(loader => loader.tab).concat(logi.changed ? ["logiTab"] : [])
    readonly property bool modified: modifiedTabs.length > 0
    readonly property bool savingDevice: (logi.busy && logi.changed) || !!abcm.item?.saving
    signal configure(string action)
    signal pick(string action, Item source)
    signal dismiss()
    signal sortIcons(string key, bool descending)
    signal chooseWallpaper(string path)
    focus: true
    onDismiss: prompt.request("close")
    onConfiguringInputChanged: {
        if (configuringInput) preferences.inputEditor = dialog
        else if (preferences.inputEditor === dialog) preferences.inputEditor = null
    }
    onCompactChanged: {
        browsing = false
        if (activeFocus && !filter.activeFocus && !prompt.visible) Qt.callLater(focusPage)
    }
    onPageChanged: {
        prompt.clear()
        scroll.reset()
    }
    Component.onCompleted: Qt.callLater(focusPage, Qt.OtherFocusReason)

    function focusPage(reason = Qt.TabFocusReason) {
        if (compact && !browsing) menuButton.forceActiveFocus(reason)
        else navRail.focusList(reason)
    }

    function showPage(next) {
        if (!navRail.pages.some(item => item.id === next)) return false
        filter.clear()
        navRail.picked(next, "", Qt.ShortcutFocusReason)
        return true
    }

    function openNavigation() {
        prompt.clear()
        browsing = compact
        filter.forceActiveFocus(Qt.ShortcutFocusReason)
        filter.selectAll()
    }

    function clearSearch() {
        filter.clear()
        focusPage()
    }

    function handleEscape() {
        if (prompt.action) prompt.cancel()
        else if (navRail.searching) dialog.clearSearch()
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
        if (event.matches(StandardKey.Save) && showingPage && !prompt.action) {
            const editor = editors.find(loader => loader.visible)?.item
            if (editor && !event.isAutoRepeat) editor.save()
            event.accepted = true
            return
        }
        if (showingPage && about.item && about.item.handleKey(event, scroll)) {
            event.accepted = true
            return
        }
        if (logiTab && showingPage && event.key === Qt.Key_F5) {
            if (fullLogi) logiDesktop.item?.refresh()
            else logi.refresh()
            event.accepted = true
            return
        }
        if (event.key === Qt.Key_Slash && !event.modifiers && Window.activeFocusItem?.inputMethodComposing === undefined) {
            openNavigation()
            event.accepted = true
            return
        }
        if (!(event.modifiers & Qt.ControlModifier)) return
        if (event.key === Qt.Key_F || event.key === Qt.Key_K) {
            openNavigation()
            event.accepted = true
            return
        }
        if (![Qt.Key_Tab, Qt.Key_Backtab, Qt.Key_PageUp, Qt.Key_PageDown].includes(event.key)) return
        const back = event.key === Qt.Key_PageUp || event.key === Qt.Key_Backtab
            || (event.key === Qt.Key_Tab && (event.modifiers & Qt.ShiftModifier))
        navRail.cycle(back ? -1 : 1)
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
                if (owner === navRail || owner === sections || owner === header) prompt.clear()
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
        color: enabled ? K1.text : K1.disabled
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
            spacing: Style.space(K1.gap)
            strings: dialog.strings
            preferences: dialog.preferences
            shortcut: editor.tab === "settingsKeys"
            availableHeight: scroll.height
        }
    }

    component Option: SettingsCheck {
        required property string key
        readonly property bool windowSetting: key in WindowOptions.defaults
        width: parent.width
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

    component InputCheck: SettingsCheck {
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
        height: Style.space(narrow ? 68 : gesture ? 52 : K1.row)
        signal chosen()
        LunaSelection {
            anchors.fill: parent
            selected: row.stacked && row.enabled && (row.highlighted || row.focused || chooser.popupOpen)
            hovered: row.enabled && (row.highlighted || gestureHover.hovered)
            Rectangle {
                visible: !row.stacked
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: K1.rule
            }
        }
        HoverHandler { id: gestureHover; enabled: row.gesture && !row.scope }
        Loader {
            id: illustration
            active: row.visible && row.gesture && choiceLabel.visible
            x: row.stacked ? Math.round((parent.width - width) / 2) : 0
            y: row.stacked ? Style.space(K1.tight) : Math.round((parent.height - height) / 2)
            width: Style.space(60)
            height: Style.space(K1.navHeight)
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
            x: illustration.active && !row.stacked ? illustration.width + Style.space(K1.gap) : 0
            y: illustration.active && row.stacked ? illustration.y + illustration.height : 0
            height: row.stacked || row.narrow ? chooser.y - y : parent.height
            width: row.stacked || row.narrow ? parent.width - x
                : Math.max(0, parent.width - row.fieldWidth - x - Style.space(K1.gap))
            horizontalAlignment: row.stacked ? Text.AlignHCenter : Text.AlignLeft
            color: !row.enabled ? K1.disabled : row.stacked ? K1.activeText : K1.text
            font.pixelSize: row.stacked ? Style.space(K1.small) : Style.font.body
            text: dialog.strings.t(row.captionKey)
            wrapMode: row.stacked ? Text.NoWrap : Text.Wrap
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
            anchors.rightMargin: row.stacked ? Style.space(K1.gap) : 0
            y: row.stacked ? parent.height - height - Style.space(K1.gap)
                : row.narrow ? parent.height - height - Style.space(K1.tight) : Math.round((parent.height - height) / 2)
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
            rowHeight: Style.space(K1.buttonHeight)
            foreground: enabled ? K1.text : K1.disabled
            background: K1.paper
            accent: K1.blue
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
                    border.color: K1.line
                    color: index % 3 === cells.column && (cells.fullColumn || Math.floor(index / 3) === cells.line)
                        ? K1.blue : K1.paper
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
        readonly property int spacing: Style.space(K1.gap)
        readonly property int cellWidth: Math.floor((width - 2 * spacing) / 3)
        readonly property int cellHeight: Style.space(edges ? 72 : 108)
        readonly property int rowHeight: Style.space(edges ? K1.row : width < Style.space(360) ? 68 : 52)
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

    component SettingSlider: SettingsField {
        id: range
        required property string key
        required property int minimum
        required property int maximum
        required property int current
        required property string display
        readonly property int preview: slider.liveValue
        signal picked(int value)
        caption: dialog.strings.t(key)
        SettingsSlider {
            id: slider
            x: range.fieldX
            y: range.fieldY
            width: Math.max(1, range.fieldWidth - amount.width)
            height: Style.space(K1.buttonHeight)
            Accessible.name: range.caption
            Accessible.description: amount.text
            current: range.current
            minimum: range.minimum
            maximum: range.maximum
            onReleased: value => range.picked(value)
        }
        LabelText {
            id: amount
            Accessible.ignored: true
            anchors.right: parent.right
            anchors.rightMargin: range.inset
            anchors.verticalCenter: slider.verticalCenter
            width: Math.min(range.fieldWidth * 0.65, Math.max(Style.space(64), implicitWidth + Style.space(8)))
            font.family: K1.mono
            font.pixelSize: Style.space(K1.small)
            horizontalAlignment: Text.AlignRight
            text: range.display
            elide: Text.ElideRight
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

    Kit.Page {
        id: pane
        metrics: Style
        navigation: navRail
        overlay: dialog.compact
    }

    SettingsNavigation {
        id: navRail
        anchors {
            left: parent.left
            top: dialog.compact ? header.bottom : parent.top
            bottom: dialog.compact ? footer.top : parent.bottom
        }
        width: dialog.compact ? dialog.width : Math.min(Style.space(K1.rail), Math.round(dialog.width * 0.26))
        visible: !dialog.compact || (dialog.browsing && !searching)
        compact: dialog.compact
        strings: dialog.strings
        page: dialog.page
        filter: filter
        modifiedTabs: dialog.modifiedTabs
        onPicked: (page, match, reason) => {
            // Direct matches for the quick controls still reveal the exact setting.
            if (page === "logiTab" && !logi.changed)
                dialog.quickLogi = match.startsWith("logi.") || ["touchMouse", "touchKeyboard"].includes(match)
            const readingDevice = page === "logiTab" && dialog.quickLogi && (!logi.active || logi.busy) && !logi.changed
            dialog.page = page
            dialog.browsing = false
            dialog.focusPage(reason)
            logi.pendingMatch = readingDevice ? match : ""
            if (page === "abcmTab") abcm.item?.reveal(match)
            else if (match && !readingDevice) Qt.callLater(scroll.revealMatch, match, page)
        }
    }

    Kit.PageHeader {
        id: header
        page: pane
        metrics: Style
        compact: dialog.compact
        readonly property bool stacked: innerWidth < title.implicitWidth + actions.width + gap * 2 + Style.space(160)
        readonly property int lineHeight: Math.max(title.implicitHeight, actions.height, stacked ? 0 : filter.height)
        height: 2 * padding + lineHeight + (stacked ? filter.height + gap : 0) + 1
        Kit.Heading {
            id: title
            metrics: Style
            compact: dialog.compact
            x: dialog.inset
            y: header.padding
            width: Math.max(1, (header.stacked ? actions.x : Math.min(filter.x, actions.x)) - x - header.gap)
            height: header.lineHeight
            text: dialog.strings.t(dialog.browsing ? "settingsAll" : navRail.current.id)
        }
        Row {
            id: actions
            spacing: header.gap
            x: (header.stacked ? header.width - dialog.inset : filter.x - header.gap) - width
            y: header.padding + Math.round((header.lineHeight - height) / 2)
            LunaButton {
                id: logiSwitch
                visible: dialog.logiTab && dialog.showingPage
                enabled: !logi.changed && !logi.busy
                width: Math.min(implicitWidth, header.innerWidth * 0.36)
                text: dialog.strings.t(dialog.fullLogi ? "logi.quick" : "logi.fullPanel")
                onClicked: {
                    dialog.quickLogi = dialog.fullLogi
                    scroll.reset()
                }
            }
            LunaButton {
                id: menuButton
                visible: dialog.compact && !dialog.browsing
                width: Math.min(implicitWidth, header.innerWidth * 0.35)
                text: dialog.strings.t("settingsAll")
                onClicked: dialog.openNavigation()
            }
        }
        LunaSearchField {
            id: filter
            strings: dialog.strings
            placeholderText: dialog.strings.t("settingsSearch")
            font.pixelSize: Style.space(K1.caption)
            height: Style.space(K1.buttonHeight + 2)
            width: header.stacked ? header.innerWidth : Math.min(Style.space(192), header.innerWidth * 0.44)
            x: header.width - dialog.inset - width
            y: header.padding + (header.stacked ? header.lineHeight + header.gap : Math.round((header.lineHeight - height) / 2))
            onClearRequested: dialog.clearSearch()
            Keys.onPressed: event => {
                if (inputMethodComposing) return
                if (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
                    navRail.moveBy(event.key === Qt.Key_Up ? -1 : 1)
                else if (event.key === Qt.Key_Escape && text.length) dialog.clearSearch()
                else return
                event.accepted = true
            }
            onAccepted: navRail.choose(navRail.searching ? navRail.results[navRail.resultIndex]
                                                                : navRail.pages[navRail.selected])
        }
    }

    SettingsResults {
        anchors.fill: scroll
        navigation: navRail
        rightInset: scroll.rightInset
    }

    Loader {
        id: logiDesktop
        anchors.fill: scroll
        anchors.rightMargin: dialog.inset
        visible: dialog.showingPage
        active: dialog.fullLogi && !dialog.browsing && dialog.visible && dialog.Window.visibility !== Window.Hidden
        sourceComponent: OpenLogiDesktop {
            strings: dialog.strings
            onOpenPackages: dialog.configure("updates")
        }
    }

    SettingsForm {
        id: scroll
        Accessible.name: dialog.strings.t(navRail.current.id)
        visible: dialog.showingPage && !dialog.fullLogi
        anchors {
            top: header.bottom
            left: header.left
            right: pane.right
            bottom: footer.top
            topMargin: Style.space(K1.gap)
            leftMargin: dialog.inset
        }
        rightInset: dialog.inset
        form: sections
        onHeightChanged: if (prompt.action === "uninstall") keepInView(uninstallSection)

        function revealMatch(key, page = dialog.page) {
            if (!visible || page !== dialog.page || prompt.action) return
            const label = dialog.strings.t(key, key)
            const button = buttons.visibleButtons.find(item => item.text === label)
            if (button) {
                if (button.enabled) button.forceActiveFocus(Qt.TabFocusReason)
                return
            }
            let target = findLabel(label)
            if (resources.item && key.startsWith("resource.")) {
                target = resources.item.reveal(key.slice("resource.".length)) ?? target
            }
            if (target instanceof Text && target.parent instanceof Choice) target = target.parent
            if (target instanceof SettingsField || target instanceof Choice) {
                if (target.enabled && !target.fixedCell) {
                    const control = target.nextItemInFocusChain(true)
                    for (let owner = control?.parent; owner; owner = owner.parent) {
                        if (owner === target) {
                            control.forceActiveFocus(Qt.TabFocusReason)
                            break
                        }
                    }
                }
            } else if (target?.activeFocusOnTab && target.enabled) {
                target.forceActiveFocus(Qt.TabFocusReason)
            }
            reveal(target)
        }

        Column {
            id: sections
            width: scroll.formWidth
            spacing: Style.space(K1.group)
            Loader {
                active: dialog.page === "widget.tab"
                visible: active
                width: sections.width
                sourceComponent: WidgetSettings {
                    service: dialog.widgets
                    outputName: dialog.outputName
                }
            }
            Loader {
                width: sections.width
                active: dialog.page === "desktop"
                visible: active
                sourceComponent: Column {
                    spacing: Style.space(K1.group)
                    WallpaperSettings {
                        id: wallpaper
                        width: parent.width
                        strings: dialog.strings
                        preview: desktopPreview
                        onChoose: path => dialog.chooseWallpaper(path)
                    }
                    SettingsSection {
                        title: dialog.strings.t("desktopIcons")
                        contentItem: Column {
                            Option { key: "showIcons" }
                            Option { key: "largeIcons" }
                            Option { key: "autoArrange" }
                            Option { key: "alignToGrid"; enabled: !dialog.preferences.autoArrange }
                            PreferenceChoice {
                                caption: dialog.strings.t("settingsSort")
                                selection: dialog.preferences.sortMode
                                choices: ["", ...dialog.preferences.sortModes].map(id => ({
                                    value: id, label: dialog.strings.t(id || "manualOrder").replace(/\([A-Z]\)$/, "")
                                }))
                                onPicked: value => {
                                    if (value !== selection) dialog.sortIcons(value, false)
                                }
                            }
                            SettingsCheck {
                                enabled: !!dialog.preferences.sortMode
                                text: dialog.strings.t("descending")
                                checked: enabled && dialog.preferences.descending
                                onPicked: next => dialog.sortIcons(dialog.preferences.sortMode, next)
                            }
                            GridCount { key: "iconColumns"; axis: dialog.desktopGrid.horizontal }
                            GridCount { key: "iconRows"; axis: dialog.desktopGrid.vertical }
                        }
                    }
                    SettingsSection {
                        title: dialog.strings.t("wallpaper")
                        contentItem: Flow {
                            id: previewRow
                            readonly property bool stacked: width < Style.space(395)
                            spacing: Style.space(K1.inset)
                            DesktopPreview {
                                id: desktopPreview
                                desktop: dialog.desktopGrid
                                width: previewRow.stacked ? parent.width : Math.round(parent.width * 0.43)
                                height: Math.round(width * 0.59)
                            }
                            Column {
                                width: previewRow.stacked ? parent.width : parent.width - desktopPreview.width - parent.spacing
                                spacing: Style.space(K1.gap)
                                LabelText {
                                    width: parent.width
                                    text: wallpaper.nameFor(desktopPreview.photo)
                                    color: K1.activeText
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.Wrap
                                }
                                Flow {
                                    width: parent.width
                                    spacing: Style.space(K1.gap)
                                    LunaButton {
                                        width: Math.min(implicitWidth, parent.width)
                                        text: dialog.strings.t("background")
                                        onClicked: dialog.configure("wallpaper")
                                    }
                                    LunaButton {
                                        width: Math.min(implicitWidth, parent.width)
                                        text: dialog.strings.t("shortcuts")
                                        onClicked: dialog.pick("add", this)
                                    }
                                }
                            }
                        }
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
                id: languageSection
                visible: dialog.page === "desktop"
                title: dialog.strings.t("displayLanguage")
                contentItem: Flow {
                    spacing: Style.space(K1.gap)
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
                contentItem: Flow {
                    id: uninstallRow
                    spacing: Style.space(K1.gap)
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
                    spacing: Style.space(K1.inset)
                    BorderImage {
                        width: parent.width
                        height: Style.space(68)
                        source: "../k1/controls/header.png"
                        border { left: 59; right: 60 }
                        Rectangle {
                            id: picture
                            x: Style.space(K1.inset)
                            anchors.verticalCenter: parent.verticalCenter
                            width: Style.space(K1.touch)
                            height: width
                            radius: Style.space(4)
                            border.color: K1.line
                            Avatar { anchors.fill: parent; anchors.margins: Style.space(2) }
                        }
                        LabelText {
                            anchors {
                                left: picture.right
                                leftMargin: Style.space(K1.inset)
                                right: parent.right
                                rightMargin: Style.space(K1.inset)
                                verticalCenter: parent.verticalCenter
                            }
                            text: Quickshell.env("USER") || "Omarchy"
                            elide: Text.ElideRight
                            color: K1.paper
                            style: Text.Raised
                            styleColor: K1.shadow
                            font.bold: true
                            font.pixelSize: Style.space(K1.heading)
                        }
                    }
                    LunaButton {
                        text: dialog.strings.t("changePicture")
                        onClicked: dialog.pick("avatar", this)
                    }
                }
            }
            Section {
                visible: dialog.page === "settingsStart"
                title: dialog.strings.t("startAndTray")
                contentItem: Column {
                    Option { key: "hoverMenus" }
                    Option { key: "autoHideTray" }
                }
            }
            Section {
                visible: dialog.page === "settingsStart"
                title: dialog.strings.t("sounds")
                contentItem: Column {
                    Option { key: "eventSounds" }
                }
            }
            Section {
                id: releaseSettings
                visible: dialog.page === "settingsSystem"
                title: dialog.strings.t("themeUpdates")
                readonly property var updater: dialog.preferences.themeUpdater
                contentItem: Column {
                    spacing: Style.space(K1.gap)
                    LabelText {
                        width: parent.width
                        wrapMode: Text.Wrap
                        font.bold: true
                        Accessible.role: releaseSettings.updater.state === "failed" ? Accessible.AlertMessage : Accessible.StaticText
                        Accessible.name: text
                        color: releaseSettings.updater.state === "failed" ? K1.danger : K1.activeText
                        text: {
                            const service = releaseSettings.updater
                            const status = dialog.strings.t("release." + service.state)
                            return "Luna " + (service.version || "—") + " · "
                                + (service.state === "available" ? status.arg(service.report.latest) : status)
                        }
                    }
                    Flow {
                        width: parent.width
                        spacing: Style.space(K1.gap)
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
                contentItem: Column {
                    spacing: Style.space(K1.gap)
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
                contentItem: Column {
                    Option { key: "cablePeek" }
                    Option { key: "cableResident"; enabled: dialog.preferences.cablePeek }
                    Option { key: "cableEdge"; enabled: dialog.preferences.cablePeek }
                    Item { width: 1; height: Style.space(K1.gap) }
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
                        height: snapControls.height + (edgeMap.spatial ? 0 : example.height + Style.space(K1.gap))
                        Loader {
                            id: example
                            active: dialog.page === "settingsSnap"
                            parent: edgeMap.spatial ? edgeMap : snapBody
                            width: Math.round(height * 1.7)
                            height: edgeMap.spatial ? edgeMap.cellHeight : Style.space(84)
                            y: edgeMap.spatial ? edgeMap.cellHeight + 2 * edgeMap.spacing : snapControls.height + Style.space(K1.gap)
                            anchors.horizontalCenter: parent.horizontalCenter
                            sourceComponent: DesktopPreview {
                                desktop: dialog.desktopGrid
                                showIcons: false
                                Rectangle {
                                    readonly property int borderSize: Math.min(thickness.preview, Math.floor(height / 2))
                                    readonly property color outline: ({blue: K1.outlineBlue, green: K1.outlineGreen,
                                        gold: K1.outlineGold, white: K1.paper})[dialog.windows.outline]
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
                                        color: Qt.alpha(K1.black, 0.28)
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
                    readonly property int gap: Style.space(K1.inset)
                    readonly property int field: Math.floor((availableWidth - Style.space(174) - gap) / 2)
                    title: dialog.strings.t(paired ? "touchpadTab" : modelData + "Title")
                    contentItem: Column {
                        enabled: dialog.windows.gestures
                        Option { key: "taskButtons"; visible: targets.modelData !== "bar" }
                        Option { key: "emptyBar"; visible: targets.modelData !== "button" }
                        Item {
                            visible: targets.paired
                            width: parent.width
                            height: Style.space(K1.navHeight)
                            Row {
                                anchors.bottom: parent.bottom
                                spacing: targets.gap
                                Repeater {
                                    model: ["touchInput", "buttonTitle", "barTitle"]
                                    delegate: LabelText {
                                        required property string modelData
                                        required property int index
                                        text: dialog.strings.t(modelData)
                                        color: K1.activeText
                                        font.bold: true
                                        width: index ? targets.field : targets.availableWidth - 2 * (targets.field + targets.gap)
                                        height: Style.space(K1.buttonHeight)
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
                    spacing: Style.space(K1.gap)
                    strings: dialog.strings
                    preferences: dialog.preferences
                    viewport: scroll
                }
            }
            Section {
                visible: dialog.page === "sensitivity"
                title: dialog.strings.t("touchTab")
                contentItem: Column {
                    Range { key: "holdTime"; unit: dialog.strings.t("unit.milliseconds") }
                    Range { key: "turnAngle"; unit: "%1°" }
                    Option { key: "touchPreview" }
                }
            }
            Section {
                visible: dialog.page === "sensitivity"
                title: dialog.strings.t("sharedGestures")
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
                        topPadding: Style.space(K1.gap)
                        wrapMode: Text.Wrap
                        color: K1.muted
                        text: dialog.strings.t("inputFallbackHint")
                    }
                }
            }
            Section {
                visible: dialog.inputGeneral
                title: dialog.strings.t("inputIndicator")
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
                }
            }
            LabelText {
                visible: dialog.inputGeneral && !!dialog.preferences.inputStatus.warning
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
                width: sections.width
                wrapMode: Text.Wrap
                color: K1.danger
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
                        if (abcm.visible && !navRail.searching) scroll.revealMatch(key)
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
                id: mcp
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
                contentItem: OpenLogi {
                    id: logi
                    active: dialog.logiTab && scroll.visible && dialog.Window.visibility !== Window.Hidden
                    strings: dialog.strings
                    property string pendingMatch: ""
                    onActiveChanged: if (!active) pendingMatch = ""
                    onSnapshotChanged: {
                        if (!pendingMatch) return
                        if (active && !navRail.searching) Qt.callLater(scroll.revealMatch, pendingMatch)
                        pendingMatch = ""
                    }
                    onOpenPackages: dialog.configure("updates")
                }
            }
            Section {
                visible: dialog.logiTab && (logi.dpi.length > 0 || logi.rates.length > 0)
                title: dialog.strings.t(logi.dpi.length ? "logi.motion" : "logi.connection")
                contentItem: Column {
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
                contentItem: Column {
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
                contentItem: Column {
                    spacing: Style.space(K1.gap)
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
                            dialog.clearSearch()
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
                contentItem: Column {
                    enabled: !logi.busy
                    spacing: Style.space(K1.tight)
                    SettingsCheck {
                        width: parent.width
                        text: dialog.strings.t("logi.fn")
                        checked: logi.draft.fn === true
                        onPicked: next => logi.edit("fn", next)
                    }
                    LabelText {
                        width: parent.width
                        leftPadding: Style.space(K1.tight)
                        wrapMode: Text.Wrap
                        text: dialog.strings.t(logi.draft.fn ? "logi.mediaWithFn" : "logi.keysWithFn")
                    }
                }
            }
            Section {
                visible: dialog.page === "settingsLayout"
                title: dialog.strings.t("gridTitle")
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

    Kit.ActionBar {
        id: footer
        metrics: Style
        page: pane
        emphasized: prompt.visible || applying || editRule
        readonly property bool applying: (logi.active && logi.hasSettings) || abcm.visible
        readonly property bool editRule: !!dialog.ruleEditorItem?.pending
        readonly property bool stacked: leftControls.visible && available - buttons.width < Style.space(195)
        readonly property int controlsHeight: stacked ? leftControls.height + gap + buttons.height
            : Math.max(buttons.height, leftControls.visible ? leftControls.height : 0)
        height: Math.max(implicitHeight, (prompt.visible ? prompt.height : controlsHeight) + 2 * gap)

        SettingsConfirmation {
            id: prompt
            anchors.centerIn: parent
            width: footer.available
            strings: dialog.strings
            modified: dialog.modified
            saving: dialog.savingDevice
            onActionChanged: if (action) {
                dialog.browsing = false
                filter.clear()
            }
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

        Item {
            id: leftControls
            visible: !prompt.visible && dialog.showingPage && (!about.visible || !!about.item?.report) && !reset.visible
                && !footer.applying && (logiDesktop.active || !dialog.logiTab)
            x: footer.margin
            y: footer.stacked ? footer.gap : Math.round((footer.height - height) / 2)
            width: footer.stacked ? footer.available : Math.max(0, footer.available - buttons.width - footer.gap)
            height: logiDesktop.active ? deviceControls.height : hint.height
            LabelText {
                id: hint
                width: parent.width
                visible: !logiDesktop.active
                text: {
                    if (about.visible) return about.item?.feedback ?? ""
                    if (mcp.item?.feedback) return mcp.item.feedback
                    if (dialog.inputGeneral) return dialog.preferences.inputSource?.label ?? dialog.strings.t("inputEmpty")
                    return dialog.strings.t(dialog.ruleEditorItem ? "settingsSaveRules" : "settingsInstant")
                }
                color: about.item?.warning ? K1.danger : about.visible || mcp.item?.feedback ? K1.activeText : K1.muted
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                font.pixelSize: Style.space(K1.caption)
                wrapMode: Text.Wrap
            }
            Flow {
                id: deviceControls
                visible: logiDesktop.active
                width: parent.width
                spacing: footer.gap
                LunaButton {
                    id: back
                    visible: logiDesktop.item?.hasDialog ?? false
                    text: dialog.strings.t("back")
                    onClicked: logiDesktop.item.closeDialog()
                }
                LunaButton {
                    id: zoom
                    visible: logiDesktop.item?.canEnlarge ?? false
                    text: dialog.strings.t(logiDesktop.item?.enlarged ? "logi.fit" : "logi.enlarge")
                    onClicked: logiDesktop.item.enlarged = !logiDesktop.item.enlarged
                }
                LunaCheck {
                    visible: !!logiDesktop.item?.ready
                    readonly property int remaining: parent.width - (back.visible ? back.width + footer.gap : 0)
                        - (zoom.visible ? zoom.width + footer.gap : 0)
                    width: remaining >= Style.space(160) ? remaining : parent.width
                    wrapLabel: true
                    height: Math.max(Style.space(K1.buttonHeight), implicitHeight)
                    text: dialog.strings.t("logi.sendShortcuts")
                    checked: logiDesktop.item?.sendShortcuts ?? false
                    onPicked: next => logiDesktop.item.setSendShortcuts(next)
                }
            }
        }
        Kit.ActionRow {
            id: buttons
            metrics: Style
            availableWidth: footer.available
            visible: !prompt.visible
            anchors.right: parent.right
            anchors.rightMargin: footer.margin
            y: footer.stacked ? footer.height - height - footer.gap : Math.round((footer.height - height) / 2)
            Repeater {
                model: dialog.showingPage ? mcp.item?.actions ?? about.item?.actions ?? null : null
                LunaButton {
                    required property var modelData
                    action: modelData
                    Accessible.description: modelData?.keyHint ?? ""
                }
            }
            LunaButton {
                visible: dialog.showingPage && dialog.page === "settingsStart"
                enabled: dialog.preferences.eventSounds
                text: dialog.strings.t("soundPreview")
                onClicked: dialog.preferences.previewSound()
            }
            LunaButton {
                visible: dialog.showingPage && dialog.inputGeneral
                enabled: !!dialog.preferences.inputSource
                text: dialog.strings.t("inputPreview")
                onClicked: dialog.preferences.inputCommand("show")
            }
            LunaButton {
                id: reset
                visible: dialog.showingPage && dialog.windowPage
                text: dialog.strings.t("resetWindows")
                onClicked: prompt.request("reset")
            }
            LunaButton {
                visible: dialog.showingPage && (footer.applying || footer.editRule)
                enabled: footer.editRule ? dialog.ruleEditorItem.canCancel
                    : abcm.visible ? !!abcm.item?.hasDrafts && !abcm.item.busy : logi.changed && !logi.busy
                text: dialog.strings.t(footer.editRule ? "cancel" : footer.available < Style.space(344) ? "touchUndo" : "logi.undo")
                onClicked: {
                    if (footer.editRule) dialog.ruleEditorItem.cancel()
                    else if (abcm.visible) abcm.item.undo()
                    else logi.draft = logi.snapshot.values
                }
            }
            LunaButton {
                id: apply
                visible: dialog.showingPage && (footer.applying || footer.editRule)
                enabled: footer.editRule ? dialog.ruleEditorItem.canSave
                    : abcm.visible ? !!abcm.item?.hasDrafts && !abcm.item.busy : logi.changed && !logi.busy
                text: dialog.strings.t(footer.editRule ? "saveTouch" : "logi.apply")
                primary: enabled
                onClicked: {
                    if (footer.editRule) dialog.ruleEditorItem.save()
                    else if (abcm.visible) abcm.item.save()
                    else logi.apply()
                }
            }
            LunaButton {
                primary: !apply.visible || !apply.enabled
                text: dialog.strings.t(dialog.showingPage ? "close" : "back")
                onClicked: {
                    if (dialog.showingPage) dialog.dismiss()
                    else {
                        dialog.browsing = false
                        dialog.clearSearch()
                    }
                }
            }
        }
    }
}
