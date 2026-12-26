pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ApplicationSearch.js" as Applications
import "Artwork.js" as Artwork
import "../k1/qml" as Kit
import "../k1/qml/Tokens.js" as K1
import "StartNavigation.js" as Navigation
import "WindowAnchor.js" as WindowAnchor
import Quickshell
import qs.Commons
import qs.plugins.menu as Native
import "/usr/share/omarchy/shell/plugins/menu/MenuModel.js" as MenuModel

Item {
    id: menu
    Accessible.role: Accessible.PopupMenu
    Accessible.name: strings.t("start")
    required property var strings
    required property var appLibrary
    required property string headingFont
    required property var favorites
    required property bool hoverMenus
    required property var updates
    required property var clamav
    signal openPlace(string path)
    signal openSettings()
    signal openUpdates()
    signal openClamAV()
    signal launch(string command)
    signal launchApp(var entry)
    signal dismiss()
    signal changePicture(rect bounds)
    signal selected(var row, rect bounds, bool large)
    property var cursor: null
    property var submenuOwner: null
    property bool opened: Window.window?.visible ?? false
    property bool fromBottom: true
    property int barHeight: 0
    readonly property bool presenting: opened || slide.progress > 0
    readonly property bool narrow: width <= Style.space(398)
    readonly property bool shortMenu: height <= Style.space(355)
    readonly property int rowHeight: Style.space(shortMenu ? K1.buttonHeight : narrow ? 40 : K1.menuRow)
    readonly property int labelSize: narrow ? Style.space(K1.caption) : Style.font.body
    readonly property int iconSize: Style.space(narrow || shortMenu ? 20 : 28)
    readonly property string home: Quickshell.env("HOME") || ""
    readonly property bool searching: search.text.trim().length > 0
    readonly property var applications: Applications.buildIndex(
        DesktopEntries.applications.values.filter(app => !app.noDisplay && app.name), strings)
        .sort((a, b) => a.label.localeCompare(b.label))

    implicitWidth: Style.space(K1.menuWidth)
    implicitHeight: Style.space(K1.menuHeight)
    enabled: opened
    onOpenedChanged: {
        if (opened) open()
        else branches.trim(0)
    }
    PanelSlide { id: slide; opened: menu.opened }
    transform: Translate {
        id: offset
        y: (menu.fromBottom ? 1 : -1) * (menu.height + menu.barHeight) * (1 - slide.progress)
    }

    TextMetrics {
        id: powerText
        text: menu.strings.t("lock") + menu.strings.t("power")
        font.family: Style.font.family
        font.pixelSize: Style.space(K1.caption)
    }

    function open() {
        branches.trim(0)
        branches.keyboard = false
        search.clear()
        programsView.contentY = 0
        placesView.contentY = 0
        cursor = null
        submenuOwner = null
        altHeld = false
        nativeMenu.evaluateGuards()
        search.forceActiveFocus()
    }

    function sections() {
        function buttons(repeater) {
            return Array.from({length: repeater.count}, (_, i) => repeater.itemAt(i))
                .filter(entry => entry?.enabled && entry.visible)
        }
        return [buttons(programsList), buttons(placesList).concat(settings),
                [security, pending, lock, power].filter(item => item.visible), [account]].filter(group => group.length)
    }

    function select(entry) {
        cursor = entry
        const view = entry?.viewport
        if (!view) return
        view.cancelFlick()
        const top = entry.mapToItem(view.contentItem, 0, 0).y
        if (top < view.contentY) view.contentY = top
        else if (top + entry.height > view.contentY + view.height)
            view.contentY = top + entry.height - view.height
    }

    function navigate(event) {
        if (event.modifiers & (Qt.ControlModifier | Qt.MetaModifier)) return false
        const next = Navigation.resolve(event, sections(), cursor, settings, power)
        if (!next) return false
        if (next.trim) branches.trim(0)
        if (next.click) next.target.click()
        else if (next.target) {
            select(next.target)
            if (next.expand) next.target.expand(true)
        }
        return true
    }

    function handleKey(event) {
        if (event.key === Qt.Key_F4 && (event.modifiers & Qt.AltModifier)) {
            dismiss()
            event.accepted = true
        } else if (event.matches(StandardKey.Find)) {
            branches.trim(0)
            cursor = null
            search.forceActiveFocus(Qt.ShortcutFocusReason)
            search.selectAll()
            event.accepted = true
        } else if (event.key === Qt.Key_Alt) altHeld = true
        else if (branches.handleKey(event)) event.accepted = true
        else if (event.key === Qt.Key_Escape) {
            if (search.text.length) search.clear()
            else dismiss()
            event.accepted = true
        } else if (!searching && navigate(event)) event.accepted = true
    }
    Keys.onPressed: event => handleKey(event)
    Keys.onShortcutOverride: event => event.accepted = event.key === Qt.Key_Escape
    HoverHandler {
        // Qt re-evaluates hover when a highlight repaints under a still pointer.
        parent: menu.parent
        blocking: false
        readonly property point position: point.position
        onPositionChanged: if (hovered) {
            menu.cursor = null
            results.fromKeys = false
        }
    }

    // Use the installed menu's data model, file watchers, visibility checks
    // and dynamic providers. Its own overlay stays closed.
    Native.Menu {
        id: nativeMenu
        visible: false
    }
    // A provider completing below the root updates nativeMenu.items too.
    // Retain the hovered root buttons and their focus across that update.
    readonly property var rootRows: rowsFor("root")
    property var routes: []
    onRootRowsChanged: if (!branches.sameRows(routes, rootRows)) routes = rootRows
    property var provider: null
    Component.onCompleted: {
        provider = nativeMenu.data.find(item => "providerKey" in item && "menuId" in item) ?? null
    }
    readonly property var variants: MenuModel.altVariantIds(nativeMenu.items, nativeMenu.itemOrder)
    property bool altHeld: false
    Keys.onReleased: event => { if (event.key === Qt.Key_Alt) altHeld = false }

    // Omarchy translates its own bindings before returning the records.
    // Keep the physical chord and dispatcher separate from Luna's caption.
    function bindingLabel(label) {
        const split = label.indexOf(" → ")
        if (split < 0) return label
        const action = label.slice(split + 3)
        return label.slice(0, split + 3) + strings.t("binding." + action, action)
    }

    function rowsFor(id, alternate = altHeld) {
        if (id === "learn.keybindings")
            return nativeMenu.keybindingsEntries.map(binding => ({
                label: bindingLabel(binding.label), binding, disabled: !binding.dispatcher, art: "settings"
            }))

        const rows = []
        for (const key of nativeMenu.itemOrder) {
            const item = nativeMenu.items[key]
            if (!item || item.parent !== id || variants[key] || !nativeMenu.isVisible(item)) continue
            const entry = (alternate && nativeMenu.altVariantFor(key)) || item
            const route = entry.target || entry.id
            const submenu = entry.kind === "menu" || entry.kind === "link"
                || entry.provider === "apps" || route === "learn.keybindings"
            rows.push({
                id: entry.id, label: nativeMenu.labelFor(entry), disabled: nativeMenu.isDisabled(entry),
                submenu: submenu ? route : "", action: entry.action,
                check: entry.icon === "✓" ? true : undefined,
                art: entry.icon === "✓" ? "" : iconFor(entry, submenu)
            })
        }
        if (nativeMenu.items[id]?.provider === "apps") {
            for (const entry of applications)
                rows.push({id: entry.app.id, label: entry.label, app: entry.app})
        }
        return rows
    }

    function prepareRows(id) {
        if (id === "learn.keybindings") nativeMenu.refreshKeybindings()
        else if (nativeMenu.items[id]?.provider !== "apps") {
            nativeMenu.invalidateVolatileProvider(id)
            nativeMenu.loadProviderForMenu(id)
        }
    }

    function waitingFor(id) {
        return nativeMenu.providerQueue.includes(id) || (provider?.menuId === id && provider.running)
    }

    // Resolve the selected row again after refreshing guards and providers.
    // The caller can identify a row but cannot supply a command to execute.
    property var pendingGuards: null
    function control(data) {
        if (data.menu === "search") {
            const matches = Applications.search(applications, data.search ?? "")
            return {items: matches.map(app => ({id: app.id, name: Applications.displayName(app, strings)}))}
        }
        const parent = data.parent ?? "root"
        const entry = nativeMenu.items[parent]
        if (parent !== "root" && !entry) return {error: "unknown"}
        if (data.refresh) {
            pendingGuards = nativeMenu.whenResults
            nativeMenu.evaluateGuards()
            prepareRows(parent)
        }
        if (pendingGuards === nativeMenu.whenResults || nativeMenu.guardsPending || waitingFor(parent)
            || (parent === "learn.keybindings" && !nativeMenu.keybindingsLoaded))
            return {pending: true}
        if (entry && (!nativeMenu.isVisible(entry) || nativeMenu.isDisabled(entry))) return {error: "unavailable"}
        const rows = rowsFor(parent, !!data.alternate)
        const items = rows.map((row, index) => ({
            id: row.id ?? "binding." + index, label: row.label, submenu: row.submenu || "",
            disabled: !!row.disabled, checked: !!row.check,
            revision: Qt.md5(JSON.stringify([parent, row.id, row.label, row.action, row.binding, row.app?.id]))
        }))
        if (data.menu === "list") return {items}
        const index = items.findIndex(item => item.id === data.id && item.revision === data.revision)
        if (index < 0) return {error: "conflict"}
        const row = rows[index]
        if (data.menu !== "activate" || data.confirm !== true || row.disabled || row.submenu
            || !(row.app || row.binding?.dispatcher || row.action)) return {error: "invalid"}
        activate(row)
        return {requested: data.id}
    }

    function iconFor(entry, submenu) {
        const part = entry.id.split(".").pop()
        const special = {
            background: "wallpaper", theme: "appearance", about: "help", screensaver: "wallpaper",
            shutdown: "power", logout: "power", suspend: "power", reboot: "update", icons: "apps",
            browser: "internet", network: "internet", webapp: "internet", lock: "lock",
            capture: "capture", editor: "editor", clipboard: "clipboard", "clipboard-history": "clipboard",
            windows: "computer", hardware: "computer", folder: "folder", keybindings: "settings"
        }
        return routeIcons[part] || special[part] || (submenu ? "folder" : routeIcons[entry.id.split(".")[0]]) || "menu"
    }

    function activate(row) {
        if (row.app) launchApp(row.app)
        else if (row.id === "update.omarchy" && row.action === "omarchy-launch-floating-terminal-with-presentation omarchy-update")
            openUpdates()
        else if (row.binding) {
            dismiss()
            Util.execArgv(["omarchy-menu-keybindings", "--dispatch", row.binding.dispatcher, row.binding.arg])
        } else if (row.action) launch(row.action)
    }

    function reportOrigin(item, appId) {
        WindowAnchor.report(menu.QsWindow.window?.screen,
            item.mapToItem(null, 0, 0, item.width, item.height), appId)
    }

    readonly property var routeIcons: ({
        apps: "apps", appearance: "appearance", trigger: "trigger", setup: "settings",
        install: "install", remove: "remove", update: "updates", learn: "help", system: "system"
    })

    component Entry: Kit.MenuEntry {
        metrics: Style
        id: entry
        required property string key
        property var app: null
        property string command: ""
        property string path: ""
        property bool place: false
        property string submenu: ""
        property Flickable viewport: null
        signal invoked()
        selected: (app ? ListView.isCurrentItem : menu.cursor === entry)
            || down || (branches.depth > 0 && menu.submenuOwner === entry)
        hot: selected || (hovered && !menu.cursor && !app)
        iconWidth: footer ? Style.space(menu.narrow ? 19 : 22) : menu.iconSize
        iconOnly: footer && powerActions.compact
        compact: menu.narrow
        labelSize: menu.labelSize
        branch: !!submenu
        rightToLeft: I18n.rightToLeft
        accented: place
        wrapLabel: place && !menu.shortMenu
        detail: menu.home && path.startsWith(menu.home + "/") ? "~" + path.slice(menu.home.length) : path
        hint: path || text
        hintsEnabled: !menu.cursor && !viewport?.moving
        artwork: app ? "" : Qt.resolvedUrl(Artwork.source(key))
        customIcon: AppIcon {
            anchors.fill: parent
            visible: !!entry.app
            appLibrary: menu.appLibrary
            entry: entry.app
        }
        Layout.fillHeight: true
        text: menu.strings.t(key)
        Accessible.focused: menu.cursor === entry && !branches.depth
        Accessible.expanded: !!submenu && menu.submenuOwner === entry && branches.depth > 0
        Accessible.onPressAction: {
            if (!visible || !enabled) return
            if (submenu) {
                menu.select(entry)
                expand(true)
            } else click()
        }
        focusPolicy: Qt.NoFocus
        function expand(fromKeys = false) {
            if (search.text.length) search.clear()
            menu.forceActiveFocus()
            menu.submenuOwner = entry
            const anchor = mapToItem(branches, width - 1, 0)
            branches.show(0, submenu, anchor.x, anchor.y - 3, anchor.x - width, fromKeys)
        }
        onClicked: {
            if (submenu) expand()
            else {
                const point = mapToItem(null, 0, 0)
                menu.selected({label: text, art: app ? "" : key, app, bold: primary},
                    Qt.rect(point.x, point.y, width, height), true)
                if (key !== "lock")
                    menu.reportOrigin(entry.origin,
                        app?.startupClass || app?.id || (entry === settings ? "org.quickshell" : ""))
                if (app) menu.launchApp(app)
                else if (path) menu.openPlace(path)
                else if (command) menu.launch(command)
                else invoked()
            }
        }
        Timer {
            running: entry.enabled && menu.hoverMenus && entry.hovered && !entry.footer && !entry.app
                && !menu.cursor && !entry.viewport?.moving && !slide.running
            interval: 400
            onTriggered: {
                if (entry.submenu) entry.expand()
                else branches.trim(0)
            }
        }
    }

    component MenuColumn: Kit.MenuColumn {
        id: column
        metrics: Style
        Accessible.name: menu.Accessible.name
        onContentYChanged: branches.trim(0)
        onMovementStarted: menu.cursor = null
        LunaScrollInput { viewport: column }
    }

    // Consume presses in the menu chrome before they reach the outside dismiss area.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: {
            branches.trim(0)
            menu.cursor = null
            search.forceActiveFocus(Qt.MouseFocusReason)
        }
    }

    BorderImage {
        id: header
        anchors.top: parent.top
        width: parent.width
        height: Style.space(menu.shortMenu ? K1.navHeight : menu.narrow ? K1.menuRow : 56)
        source: "../k1/controls/header.png"
        border.left: 59
        border.right: 60

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: Style.space(2)
            color: K1.hot
        }
        Rectangle {
            id: avatar
            anchors.left: parent.left
            anchors.leftMargin: Style.space(menu.narrow ? K1.gap : K1.inset)
            anchors.verticalCenter: parent.verticalCenter
            width: Style.space(menu.shortMenu ? 28 : 40)
            height: width
            radius: Style.space(K1.radius)
            color: account.hot ? K1.hot : K1.paper

            Avatar {
                anchors.fill: parent
                anchors.margins: Style.space(2)
            }
            AbstractButton {
                id: account
                anchors.fill: parent
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                readonly property bool hot: menu.cursor ? menu.cursor === account : hovered
                Accessible.role: Accessible.Button
                Accessible.name: menu.strings.t("changePicture")
                Accessible.onPressAction: if (visible && enabled) click()
                Accessible.focused: menu.cursor === account && !branches.depth
                LunaTip {
                    visible: account.hovered && !menu.cursor
                    text: menu.strings.t("changePicture")
                }
                onClicked: menu.changePicture(avatar.mapToItem(null, 0, 0, avatar.width, avatar.height))
            }
        }
        Text {
            anchors.left: avatar.right
            anchors.leftMargin: Style.space(K1.gap)
            anchors.right: search.left
            anchors.rightMargin: Style.space(K1.inset)
            anchors.verticalCenter: parent.verticalCenter
            text: Quickshell.env("USER") || "Omarchy"
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: K1.paper
            style: Text.Raised
            styleColor: K1.sideShadow
            font.family: menu.headingFont
            font.pixelSize: Style.space(menu.narrow ? K1.small : K1.title)
            font.weight: Font.DemiBold
        }
        LunaSearchField {
            id: search
            strings: menu.strings
            placeholderText: menu.strings.t("find")
            anchors.right: parent.right
            anchors.rightMargin: Style.space(K1.inset)
            anchors.verticalCenter: parent.verticalCenter
            width: Math.round((parent.width - Style.space(K1.pad)) * (menu.narrow ? 0.57 : 0.44))
            height: Style.space(menu.shortMenu ? 28 : K1.buttonHeight)
            font.pixelSize: Style.space(K1.caption)
            onActiveFocusChanged: if (activeFocus) branches.trim(0)
            onClearRequested: {
                clear()
                forceActiveFocus()
            }
            onTextChanged: {
                branches.trim(0)
                menu.cursor = null
                results.fromKeys = true
            }
            Keys.priority: Keys.BeforeItem
            Keys.onPressed: event => {
                if (inputMethodComposing) return
                if (!text.length) {
                    // Retain the normal Start menu navigation until the
                    // user enters a query. Let the input method own typing.
                    if ([Qt.Key_Tab, Qt.Key_Backtab, Qt.Key_Up, Qt.Key_Down, Qt.Key_Left, Qt.Key_Right,
                            Qt.Key_PageUp, Qt.Key_PageDown, Qt.Key_Home, Qt.Key_End, Qt.Key_Return,
                            Qt.Key_Enter, Qt.Key_Space, Qt.Key_Escape].includes(event.key)) {
                        menu.forceActiveFocus()
                        menu.handleKey(event)
                    }
                } else if (event.key === Qt.Key_Escape) {
                    clear()
                    event.accepted = true
                } else if (menu.searching) results.navigate(event)
            }
            onAccepted: if (menu.searching && !results.moving) results.currentItem?.click()
        }
    }

    Rectangle {
        id: body
        anchors.top: header.bottom
        anchors.bottom: bottomBar.top
        width: parent.width
        color: K1.titleEdge
        readonly property int inset: Style.space(K1.tight)
        readonly property int padding: Style.space(K1.tight)

        Rectangle {
            id: programs
            visible: !menu.searching
            x: body.inset
            width: Math.round(parent.width / 2) - x
            height: parent.height
            color: K1.paper

            MenuColumn {
                id: programsView
                anchors.fill: parent
                anchors.margins: body.padding
                rowHeight: menu.rowHeight
                contentHeight: programsList.count * rowHeight
                Column {
                    width: programsView.usableWidth
                    Repeater {
                        id: programsList
                        model: menu.routes
                        delegate: Entry {
                            required property var modelData
                            viewport: programsView
                            width: programsView.usableWidth
                            height: programsView.rowHeight
                            key: modelData.art
                            text: modelData.label
                            primary: modelData.id === "apps"
                            enabled: !modelData.disabled
                            opacity: modelData.disabled ? 0.55 : 1
                            submenu: modelData.submenu
                            command: modelData.action
                        }
                    }
                }
            }
        }

        Rectangle {
            anchors.left: programs.right
            anchors.right: parent.right
            anchors.rightMargin: body.inset
            height: parent.height
            color: K1.sidePanel
            Rectangle { width: 1; height: parent.height; color: K1.railBorder }

            MenuColumn {
                id: placesView
                anchors { top: parent.top; left: parent.left; right: parent.right; bottom: rule.top; margins: body.padding }
                rowHeight: Math.max(menu.rowHeight, Style.space(menu.narrow ? K1.row : 52))
                contentHeight: links.height
                Column {
                    id: links
                    width: placesView.usableWidth
                    Repeater {
                        id: placesList
                        model: menu.favorites
                        delegate: Entry {
                            required property var modelData
                            viewport: placesView
                            width: links.width
                            height: placesView.rowHeight
                            key: modelData.icon
                            text: modelData.name
                            path: modelData.path
                            place: true
                            primary: true
                        }
                    }
                }
            }
            Text {
                visible: !placesList.count
                anchors.centerIn: placesView
                width: placesView.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: menu.strings.t("emptyMenu")
                textFormat: Text.PlainText
                font.family: Style.font.family
                font.pixelSize: menu.labelSize
                color: K1.muted
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
            Rectangle {
                id: rule
                anchors { left: settings.left; right: settings.right; bottom: settings.top }
                height: 1
                color: K1.sideEdge
            }
            Entry {
                id: settings
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: body.padding }
                height: Math.max(menu.rowHeight, 2 * menu.labelSize + Style.space(K1.gap))
                key: "appearance"
                text: menu.strings.t("themeSettings")
                place: true
                primary: true
                onInvoked: menu.openSettings()
            }
        }
        Rectangle {
            x: programs.x
            width: programs.width
            height: parent.height
            visible: menu.searching
            color: K1.paper
            ListView {
                id: results
                anchors.fill: parent
                anchors.margins: body.padding
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                keyNavigationEnabled: false
                highlightMoveDuration: 0
                snapMode: ListView.SnapToItem
                pixelAligned: true
                property bool fromKeys: true
                readonly property int rowHeight: menu.rowHeight
                model: menu.searching ? Applications.search(menu.applications, search.text) : []
                onModelChanged: {
                    currentIndex = model.length ? 0 : -1
                    positionViewAtBeginning()
                }
                onMovementStarted: fromKeys = false
                onMovementEnded: keepSelectionVisible()
                onContentYChanged: if (!moving && !resultBar.pressed && !fromKeys) Qt.callLater(keepSelectionVisible)
                ScrollBar.vertical: LunaScrollBar {
                    Accessible.name: search.Accessible.name
                    id: resultBar
                    lineHeight: results.rowHeight
                    onPressedChanged: if (!pressed) results.keepSelectionVisible()
                }
                function keepSelectionVisible() {
                    if (!count || moving || resultBar.pressed || fromKeys) return
                    const top = contentY - originY
                    const first = Math.max(0, Math.ceil(top / rowHeight))
                    const last = Math.min(count - 1, Math.floor((top + height) / rowHeight) - 1)
                    if (last >= first) currentIndex = Math.max(first, Math.min(last, currentIndex))
                }
                function navigate(event) {
                    const page = Math.max(1, Math.floor(height / rowHeight) - 1)
                    let step
                    if (event.key === Qt.Key_Tab) step = event.modifiers & Qt.ShiftModifier ? -1 : 1
                    else if (event.key === Qt.Key_Down) step = 1
                    else if (event.key === Qt.Key_Up || event.key === Qt.Key_Backtab) step = -1
                    else if (event.key === Qt.Key_PageUp) step = -page
                    else if (event.key === Qt.Key_PageDown) step = page
                    else return
                    event.accepted = true
                    if (!count) return
                    fromKeys = true
                    currentIndex = Math.max(0, Math.min(count - 1, currentIndex + step))
                    positionViewAtIndex(currentIndex, ListView.Contain)
                }
                delegate: Entry {
                    required property var modelData
                    required property int index
                    readonly property bool pointing: hovered && !results.fromKeys && !results.moving
                    onPointingChanged: if (pointing) results.currentIndex = index
                    viewport: results
                    width: results.width - (resultBar.visible ? resultBar.width : 0)
                    height: results.rowHeight
                    key: "apps"
                    app: modelData
                    text: Applications.displayName(app, menu.strings)
                    Accessible.focused: hot && results.fromKeys
                }
            }
            Text {
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                visible: !results.count
                anchors.centerIn: parent
                width: results.width
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                text: menu.strings.t("empty")
                font.family: Style.font.family
                font.pixelSize: menu.labelSize
                color: K1.muted
            }
        }
    }

    BorderImage {
        id: bottomBar
        anchors.bottom: parent.bottom
        width: parent.width
        height: Math.max(Style.space(menu.shortMenu ? K1.navHeight : 40), pending.height, security.height)
        source: "../k1/controls/footer.png"
        border.left: 49
        border.right: 47

        component StatusButton: AbstractButton {
            id: button
            readonly property bool footer: true
            readonly property bool hot: menu.cursor ? menu.cursor === button : hovered
            required property url artwork
            readonly property Item origin: statusIcon.visible ? statusIcon : button
            property string heading: ""
            property string detail: text
            property string tip: heading ? heading + "\n" + detail : detail
            property bool alert: false
            focusPolicy: Qt.NoFocus
            anchors.verticalCenter: parent.verticalCenter
            height: Math.max(Style.space(K1.buttonHeight), labels.implicitHeight + Style.space(K1.gap))
            hoverEnabled: true
            horizontalPadding: Style.space(K1.tight)
            verticalPadding: 0
            Accessible.role: Accessible.Button
            Accessible.name: tip
            Accessible.onPressAction: if (visible && enabled) click()
            Accessible.focused: menu.cursor === button && !branches.depth
            TextMetrics {
                id: sourceSize
                text: button.heading
                font.family: Style.font.family
                font.pixelSize: Style.space(K1.caption)
            }
            TextMetrics {
                id: detailSize
                text: button.detail
                font.family: Style.font.family
                font.pixelSize: Style.space(K1.caption)
                font.bold: true
            }
            background: Rectangle {
                radius: Style.space(K1.radius)
                color: button.alert ? (button.down ? K1.alertPressed : button.hot ? K1.alertHot : K1.alert)
                    : button.down ? K1.sideHover : button.hot ? Qt.alpha(K1.paper, 0.26) : "transparent"
            }
            contentItem: RowLayout {
                spacing: Style.space(K1.tight)
                Image {
                    id: statusIcon
                    visible: !menu.narrow && Math.max(sourceSize.advanceWidth, detailSize.advanceWidth) + Style.space(26) <= button.availableWidth
                    Layout.preferredWidth: Style.space(22)
                    Layout.preferredHeight: Layout.preferredWidth
                    source: button.artwork
                    mipmap: true
                }
                Column {
                    id: labels
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Text {
                        Accessible.ignored: true
                        visible: !!button.heading
                        width: parent.width
                        text: button.heading
                        textFormat: Text.PlainText
                        color: K1.paper
                        font.family: Style.font.family
                        font.pixelSize: Style.space(K1.caption)
                        wrapMode: Text.Wrap
                        elide: Text.ElideRight
                        maximumLineCount: 2
                    }
                    Text {
                        Accessible.ignored: true
                        readonly property bool wrapDetail: detailSize.advanceWidth > width
                        width: parent.width
                        text: button.detail
                        textFormat: Text.PlainText
                        color: K1.paper
                        font.family: Style.font.family
                        font.pixelSize: Style.space(wrapDetail ? K1.fine : K1.caption)
                        font.weight: Font.DemiBold
                        wrapMode: wrapDetail ? Text.Wrap : Text.NoWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        fontSizeMode: wrapDetail ? Text.FixedSize : Text.HorizontalFit
                        minimumPixelSize: Style.space(K1.minLabel)
                    }
                }
            }
            LunaTip {
                visible: button.hovered && !menu.cursor
                text: button.tip
            }
        }

        StatusButton {
            id: security
            anchors.left: parent.left
            anchors.leftMargin: Style.space(K1.tight)
            width: Math.min(Style.space(112), Math.round((powerActions.x - x) * 0.43))
            artwork: "files/art/clamav.png"
            text: "ClamAV"
            heading: text
            readonly property int detections: menu.clamav?.detections ?? 0
            readonly property string protection: {
                if (!menu.clamav) return menu.strings.t("clamavChecking")
                switch (menu.clamav.status) {
                case "running": return menu.strings.t("clamavRunning")
                case "inactive": return menu.strings.t("clamavInactive")
                case "missing": return menu.strings.t("clamavMissing")
                default: return menu.strings.t("clamavUnknown")
                }
            }
            alert: detections > 0
            detail: alert ? menu.strings.tn("clamavThreats", detections).arg(I18n.formatNumber(detections)) : protection
            tip: text + "\n" + protection + (alert ? "\n" + detail + "\n" + menu.strings.t("clamavThreatPeriod") : "")
            onClicked: {
                menu.reportOrigin(origin, "luna-clamav")
                menu.openClamAV()
            }
        }

        StatusButton {
            id: pending
            anchors.left: security.right
            anchors.leftMargin: Style.space(K1.tight)
            anchors.right: powerActions.left
            anchors.rightMargin: Style.space(K1.tight)
            artwork: "art/install.png"
            heading: menu.updates.sources.map(name => name === "Plugins" ? menu.strings.t("plugins") : name)
                .join(menu.strings.t("listSeparator"))
            text: menu.updates.count > 0
                ? menu.strings.tn("updatesPending", menu.updates.count).arg(I18n.formatNumber(menu.updates.count))
                : menu.strings.t("openUpdates")
            onClicked: {
                menu.reportOrigin(origin, "luna-updates")
                menu.openUpdates()
            }
        }

        RowLayout {
            id: powerActions
            readonly property bool compact: menu.width < Style.space(282) + powerText.advanceWidth
            anchors.right: parent.right
            anchors.rightMargin: Style.space(K1.gap)
            anchors.verticalCenter: parent.verticalCenter
            height: Style.space(K1.buttonHeight)
            spacing: Style.space(K1.tight)
            Entry { id: lock; key: "lock"; footer: true; command: "omarchy system lock" }
            Entry { id: power; key: "power"; footer: true; submenu: "system" }
        }
    }

    Cascade {
        id: branches
        strings: menu.strings
        appLibrary: menu.appLibrary
        parent: menu.parent
        anchors.fill: parent
        anchors.bottomMargin: menu.fromBottom ? bottomBar.height : 0
        enabled: menu.opened
        transform: Translate { y: offset.y }
        programs: true
        hoverMenus: menu.hoverMenus
        rowsFor: menu.rowsFor
        waitingFor: id => menu.waitingFor(id)
        onReturned: menu.select(menu.submenuOwner)
        onOpening: id => menu.prepareRows(id)
        onPicked: (row, bounds) => {
            menu.selected(row, bounds, false)
            if (row.app || row.action)
                WindowAnchor.report(menu.QsWindow.window?.screen, row.iconBounds ?? bounds,
                    row.app?.startupClass || row.app?.id || (row.id === "update.omarchy" ? "luna-updates" : ""))
            menu.activate(row)
        }
    }
}
