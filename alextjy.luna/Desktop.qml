pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.Commons
import "DesktopShortcuts.js" as Shortcuts

PanelWindow {
    id: desktop

    required property var strings
    required property var appLibrary
    required property bool locked
    required property bool covered
    property var backgroundService: null
    required property DesktopLocations locations
    signal openUpdates()
    required property var preferences
    required property bool primary
    property point menuPoint: Qt.point(-1, -1)
    property string mode: ""
    property var shelf
    property string settingsPicker: ""
    readonly property bool pickerBusy: !!shortcutsPicker.item?.modified || !!picturePicker.item?.modified
        || !!picturePicker.item?.saving
    property var target: null
    property var shortcuts: []
    readonly property string filePrefix: Shortcuts.filePrefix
    property var removed: []
    readonly property var icons: {
        const apps = DesktopEntries.applications.values
        // Track registry refreshes even when the pinned IDs stay the same.
        return Shortcuts.icons(shortcuts, files.items, files.directory, locations.full,
            strings, preferences, id => DesktopEntries.byId(id))
    }

    visible: !locked
    color: "transparent"
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Normal
    exclusiveZone: 0
    WlrLayershell.namespace: "luna-desktop"
    WlrLayershell.layer: WlrLayer.Bottom
    // Hyprland grants OnDemand to a layer on pointer entry, even with
    // click-to-focus. The Luna frame hands us the keyboard on a press.
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
    // Both surfaces are hidden while locked. Keep unfinished edits in
    // their loaders so the user can resume them after unlocking.
    onLockedChanged: if (locked && !pickerBusy && !settings.item?.modified) dismiss()

    FileView {
        id: file
        property bool ready: false
        property bool writeFailed: false
        path: I18n.configHome + "/omarchy/luna-shortcuts.json"
        printErrors: false
        watchChanges: true
        blockAllReads: true
        blockWrites: true
        atomicWrites: true
        onFileChanged: {
            writeFailed = false
            reload()
        }
        onLoadFailed: error => {
            ready = error === FileViewError.FileNotFound
            if (ready) desktop.shortcuts = []
        }
        onLoaded: {
            try {
                const values = JSON.parse(text())
                ready = Array.isArray(values)
                if (ready)
                    desktop.shortcuts = [...new Set(values.filter(id => typeof id === "string" && id.length > 0))]
            } catch (error) {
                ready = false
                console.warn("Luna: invalid shortcuts file", error)
            }
        }
        onSaveFailed: {
            writeFailed = true
            file.reload()
        }
    }

    function save(ids) {
        file.writeFailed = !file.ready
        if (file.ready) file.setText(JSON.stringify(ids, null, 2) + "\n")
        if (file.writeFailed) {
            if (!shortcutsPicker.active)
                Util.execArgv(["omarchy-notification-send", "Luna", strings.t("writeError")])
            return false
        }
        shortcuts = ids
        return true
    }

    function revealIcons() {
        if (!preferences.showIcons) preferences.update({showIcons: true})
    }

    function editShortcuts(additions, removals = [], position = null, sources = []) {
        const change = Shortcuts.edit(shortcuts, additions, removals, grid.layout.storedCells)
        if (!change) return true
        if (!save(change.ids)) return false
        if (change.deleted.length) removed = change.deleted
        const keys = change.keys
        if (keys.length) {
            revealIcons()
            if (position) grid.inserted(keys, position, sources)
            else grid.selectItems(keys)
        }
        return true
    }

    function activate(item) {
        if (item.system) locations.open(item.system)
        else if (item.art === "archive" && item.path)
            Util.execArgv([locations.explorer, "--desktop-action", "archiveOpen", "--", item.path])
        else if (["veracrypt", "age", "cryptomator"].includes(item.art) && item.path)
            Util.execArgv([locations.explorer, "--", item.path])
        else if (item.art === "folder" && item.path)
            Util.execArgv([locations.explorer, "--desktop-action", "openFolder", "--", item.path])
        else if (item.path || item.link) Util.execArgv(["xdg-open", item.path || item.link])
        else launch(item.entry)
    }

    function unlinkedFiles(paths = []) {
        if (!paths.length) return []
        const names = new Map(files.items.map(item => [item.path, item.name]))
        return [...new Set(paths)].map(path => names.get(path))
            .filter(name => name && !shortcuts.includes(filePrefix + name))
    }

    function availableShortcuts(ids = []) {
        return ids.filter(id => !shortcuts.includes(id) && id !== "luna-files" &&
            (id === "luna:trash" || (id.startsWith(filePrefix)
                ? files.items.some(item => filePrefix + item.name === id)
                : !!DesktopEntries.byId(id))))
    }

    function linkFiles(paths, position) {
        const names = unlinkedFiles(paths)
        if (!names.length) return
        editShortcuts(names.map(name => filePrefix + name), [], position, names.map(name => "file:" + name))
    }

    function launch(entry) {
        if (!entry) return
        if (entry.runInTerminal) {
            const command = entry.command.filter(word => !/^%[a-zA-Z]$/.test(word))
            if (command.length) {
                Util.execArgv(["omarchy-launch-tui"].concat(command))
                return
            }
        }
        const launch = ["uwsm-app", "--"]
        if (!Quickshell.env("FONTCONFIG_FILE")) {
            const fonts = decodeURIComponent(Qt.resolvedUrl("fonts.conf").toString().slice(7))
            launch.push("env", "FONTCONFIG_FILE=" + fonts)
        }
        Util.execArgv(launch.concat(["gtk-launch", "--", entry.id + ".desktop"]))
    }

    function launchResource() {
        const app = preferences.resourceOptions.app
        if (!app || locked) return
        if (app === "viewer") {
            preferences.showResourceViewer()
            return
        }
        if (app === "btop" && preferences.resourceSample.btop !== false) {
            Util.execArgv(["omarchy-launch-or-focus-tui", "btop"])
            return
        }
        const entry = app.startsWith("app:") ? DesktopEntries.byId(app.slice(4)) : null
        if (entry) launch(entry)
        else {
            Util.execArgv(["omarchy-notification-send", strings.t("resource.title"), strings.t("resource.missing")])
            mode = "resourceSettings"
        }
    }

    function dismiss() {
        context.trim(0)
        settingsPicker = ""
        mode = ""
        target = null
    }

    function closePicker() {
        if (!settingsPicker) {
            dismiss()
            return
        }
        settingsPicker = ""
        settings.item?.focusPage()
    }

    function sortIcons(key, descending) {
        if (key) {
            preferences.update({sortMode: key, descending, order: [], positions: {}})
            grid.scrollX = 0
        } else {
            preferences.update({sortMode: "", descending: false, order: icons.map(item => item.key)})
        }
    }

    // Let a switch finish even if the user closes Settings. Only the last
    // selection needs applying while the shell is changing backgrounds.
    Process {
        id: wallpaperChange
        property string pending: ""
        function select(path) {
            if (running) {
                pending = path
                return
            }
            pending = ""
            wallpaperChange.command = ["omarchy-theme-bg-set", path]
            running = true
        }
        onExited: code => {
            if (pending) select(pending)
            else if (code !== 0)
                Util.execArgv(["omarchy-notification-send", "Luna", desktop.strings.t("wallpaperFailed")])
        }
    }

    function showMenu(kind, entry, point, fromKeys = false) {
        if (kind === "desktop" || entry?.art === "folder") files.checkClipboard()
        menuPoint = point
        target = entry
        mode = kind
        context.trim(0)
        context.show(0, kind, Math.round(point.x), Math.round(point.y), Math.round(point.x), fromKeys)
        outside.forceActiveFocus()
    }

    function actions(kind) {
        const separator = {separator: true}
        const accelerators = {
            arrange: "i", refresh: "e", paste: "p", pasteShortcut: "s",
            new: "w", properties: "r", sort: "n", sortSize: "z", sortType: "t", sortModified: "m",
            autoArrange: "a", alignToGrid: "l", show: "d", add: "s", copy: "c", open: "o",
            cut: "t", delete: "d", rename: "m", fileProperties: "r"
        }
        function row(id, options = {}) {
            return Object.assign({id, label: strings.t(id), accelerator: accelerators[id]}, options)
        }
        if (kind === "resources") {
            const app = preferences.resourceOptions.app
            const external = app && app !== "viewer"
            return [row("resource.viewer", {art: "computer", bold: !external}),
                ...(external ? [row("resource.open", {bold: true})] : []),
                separator, row("resource.items", {submenu: "resourceItems"}),
                row("resource.settings", {art: "settings"}), separator, row("resource.hide")]
        }
        if (kind === "resourceItems") {
            const options = preferences.resourceOptions
            return options.order.map(id => row("resource." + id, {
                check: options.items.includes(id), disabled: options.items.length === 1 && options.items[0] === id
            }))
        }
        if (kind === "drop") {
            const actions = []
            if (target?.destination?.key === "trash") {
                actions.push(row("delete", {bold: true}))
            } else if (target?.paths.length) {
                const linked = !target.destination && !unlinkedFiles(target.paths).length
                actions.push(row("copyHere", {accelerator: "c"}), row("moveHere", {bold: true, accelerator: "m"}),
                    row("linkHere", {disabled: linked, accelerator: "s"}))
            } else actions.push(row("moveHere", {bold: true, accelerator: "m"}))
            return actions.concat([separator, row("cancel")])
        }
        if (kind === "privacy") {
            return [row("privacyPanel", {art: "lock"}), separator,
                row("ageFiles", {art: "lock", submenu: "ageFiles"}),
                row("vaults", {art: "folder", submenu: "vaults"}),
                row("volumes", {art: "drive", submenu: "volumes"})]
        }
        if (kind === "ageFiles") {
            const rows = [row("agePanel", {art: "lock"}), separator, row("ageEncrypt")]
            if (grid.chosen.every(item => item.art !== "folder"))
                rows.push(row("ageDecrypt"), row("ageInspect"))
            return rows
        }
        if (kind === "vaults") {
            const rows = [row("vaultPanel", {art: "folder"})]
            if (grid.chosen.length === 1 && ["folder", "cryptomator"].includes(target?.art))
                rows.push(row("vaultOpen"))
            return rows.concat([separator, row("vaultCreate"), row("vaultAdd")])
        }
        if (kind === "volumes") {
            const rows = [row("volumePanel", {art: "drive"})]
            if (grid.chosen.length === 1 && target?.art !== "folder") rows.push(row("volumeOpen"))
            return rows.concat([separator, row("volumeCreate"), row("volumeAdd")])
        }
        if (kind === "icons") {
            if (target?.key === "trash") {
                return [
                    row("binOpen", {bold: true, accelerator: "o"}),
                    row("explore", {accelerator: "x"}),
                    row("emptyBin", {disabled: !locations.full, accelerator: "b"}),
                    separator,
                    row("createShortcut", {disabled: shortcuts.includes("luna:trash"), accelerator: "s"}),
                    separator,
                    row("binProperties", {accelerator: "r"})
                ]
            }
            if (target?.entry || target?.alias) {
                const rows = [row("open", {bold: true})]
                if (grid.chosen.every(item => item.entry || item.alias))
                    rows.push(separator, row("copy"), row("delete", {label: strings.t("removeShortcut")}))
                if (grid.chosen.length === 1) rows.push(separator, row("fileProperties"))
                return rows
            }
            if (target?.system)
                return [row("open", {bold: true}), separator, row("fileProperties")]
            if (target?.path) {
                const rows = [row("open", {bold: true}), row("openFolder")]
                if (grid.chosen.length && grid.chosen.every(item => item.path)) {
                    const archive = id => row(id, {art: "archive", disabled: files.busy})
                    rows.push(separator)
                    if (grid.chosen.every(item => item.art === "archive"))
                        rows.push(archive("archiveExtractTo"), archive("archiveExtractHere"),
                            archive("archiveExtract"), archive("archiveTest"))
                    rows.push(archive("archiveCreate"), archive("archiveZip"), archive("archive7z"))
                    rows.push(row("privacy", {art: "lock", submenu: "privacy", disabled: files.busy}))
                }
                rows.push(separator, row("cut"), row("copy"))
                if (target.art === "folder" && grid.chosen.length === 1)
                    rows.push(row("paste", {disabled: !files.clipboard.paste}))
                rows.push(separator, row("delete"))
                if (grid.chosen.length === 1) rows.push(row("rename"))
                return rows.concat([separator, row("fileProperties")])
            }
            return []
        }
        if (kind === "arrange") {
            const sorts = ["sort", "sortSize", "sortType", "sortModified"]
            return sorts.map(id => row(id, {radio: preferences.sortMode === id})).concat([
                separator,
                row("autoArrange", {check: preferences.autoArrange}),
                row("alignToGrid", {check: preferences.alignToGrid}),
                separator, row("show", {check: preferences.showIcons})])
        }
        if (kind === "new") return [row("add", {art: "shortcut"}), row("vaultNew", {art: "folder"}),
            row("volumeNew", {art: "drive"})]

        const canPaste = availableShortcuts(files.clipboard.shortcuts).length > 0
        const canLink = unlinkedFiles(files.clipboard.desktopCopies).length > 0
        return [row("arrange", {submenu: "arrange"}), row("refresh"), separator,
            row("paste", {disabled: !canPaste && !files.clipboard.paste}), row("pasteShortcut", {disabled: !canPaste && !canLink}),
            separator, row("new", {submenu: "new"}),
            row("privacyPanel", {label: strings.t("privacy"), art: "lock"}), separator,
            row("themeSettings", {art: "appearance"}), row("properties")]
    }

    function refresh() {
        grid.selection = []
        file.reload()
        files.refresh()
        repaint.restart()
    }

    function invoke(action) {
        if (mode === "resources" && action.startsWith("resource.")) {
            dismiss()
            if (action === "resource.viewer") preferences.showResourceViewer()
            else if (action === "resource.open") launchResource()
            else if (action === "resource.settings") mode = "resourceSettings"
            else if (action === "resource.hide") preferences.setResourceOptions({enabled: false})
            else preferences.toggleResource(action.slice("resource.".length))
            return
        }
        if (mode === "drop") {
            const request = target
            dismiss()
            if (["moveHere", "copyHere", "linkHere", "delete"].includes(action))
                grid.finishDrop(request, action)
            else if (action === "refresh") refresh()
            return
        }
        const selected = target ?? (grid.chosen.length === 1 ? grid.chosen[0] : null)
        const apps = grid.chosen.filter(item => item.entry || item.alias).map(item => item.alias || item.entry.id)
        const paths = grid.chosen.filter(item => item.path).map(item => item.path)
        const folder = target?.art === "folder" ? target.path : ""
        const point = mode === "desktop" ? menuPoint : Qt.point(-1, -1)
        const fileAction = paths.length && (!target || target.path)
        dismiss()
        switch (action) {
        case "binOpen": locations.open("trash:///"); break
        case "explore": Util.execArgv([locations.explorer, "--trash", "--explore"]); break
        case "emptyBin":
            if (locations.full) Util.execArgv([locations.explorer, "--empty-trash"])
            break
        case "createShortcut": editShortcuts(["luna:trash"]); break
        case "binProperties": Util.execArgv([locations.explorer, "--trash-properties"]); break
        case "open":
            for (const item of grid.chosen) activate(item)
            break
        case "openFolder": Util.execArgv(["xdg-open", files.directory]); break
        case "vaultNew":
        case "volumeNew": Util.execArgv([locations.explorer, "--desktop-action", action]); break
        case "privacyPanel":
        case "agePanel":
        case "vaultPanel":
        case "volumePanel":
        case "ageEncrypt":
        case "ageDecrypt":
        case "ageInspect":
        case "vaultCreate":
        case "vaultOpen":
        case "vaultAdd":
        case "volumeOpen":
        case "volumeCreate":
        case "volumeAdd":
            Util.execArgv([locations.explorer, "--desktop-action", action, "--"].concat(fileAction ? paths : []))
            break
        case "archiveCreate":
        case "archiveZip":
        case "archive7z":
        case "archiveExtractTo":
        case "archiveExtractHere":
        case "archiveExtract":
        case "archiveTest":
            if (fileAction) files.transfer(action, paths)
            break
        case "cut":
        case "copy":
            if (fileAction) files.transfer(action, paths)
            else if (action === "copy" && apps.length) files.transfer("copyShortcuts", apps)
            break
        case "delete":
            if (fileAction) files.transfer("delete", paths)
            else if (apps.length) editShortcuts([], apps)
            break
        case "rename":
            if (paths.length === 1 && grid.chosen.length === 1) files.transfer("rename", paths)
            break
        case "fileProperties":
            if (selected?.entry)
                Util.execArgv([locations.explorer, "--app-properties", selected.entry.id])
            else if (selected?.link) files.transfer("properties", [selected.link])
            else if (selected?.system === "trash:///") Util.execArgv([locations.explorer, "--trash-properties"])
            else if (selected?.key === "computer") Util.execArgv(["omarchy-launch-about"])
            else if (selected?.key === "network") locations.openNetwork(true)
            else if (selected?.key === "broadband") locations.openBroadband()
            else if (paths.length) files.transfer("properties", paths)
            break
        case "paste":
        case "pasteShortcut":
            files.transfer(action, folder ? [folder] : [], point)
            break
        case "undo":
            if (removed.length) {
                const {restored, positions, keys} = Shortcuts.restore(shortcuts, removed, preferences.positions)
                if (keys.length) {
                    if (!save(restored)) break
                    if (!preferences.autoArrange) preferences.update({positions})
                    revealIcons()
                    grid.selectItems(keys)
                }
                removed = []
            }
            break
        case "show": preferences.update({showIcons: !preferences.showIcons}); break
        case "autoArrange": preferences.update({autoArrange: !preferences.autoArrange}); break
        case "alignToGrid": preferences.update({alignToGrid: !preferences.alignToGrid}); break
        case "add": mode = "picker"; break
        case "avatar": mode = "avatar"; break
        case "language": Util.execArgv(["omarchy-menu", "summon", "setup.region.language"]); break
        case "wallpaper": Util.execArgv(["omarchy-theme-bg-switcher"]); break
        case "updates": openUpdates(); break
        case "installThemeUpdate":
            Util.execArgv(["omarchy-launch-floating-terminal-with-presentation",
                           '"$HOME/.config/omarchy/themes/omarchy-xp/luna" update --apply'])
            break
        case "cables": preferences.showCables(); break
        case "sort":
        case "sortSize":
        case "sortType":
        case "sortModified":
            sortIcons(action, action === preferences.sortMode && !preferences.descending)
            break
        case "refresh": refresh(); break
        case "themeSettings": mode = "settings"; break
        case "properties": Util.execArgv(["omarchy-launch-about"]); break
        }
    }

    // Keep the desktop and taskbar available while wallpaper assets are updating.
    Loader {
        anchors.fill: parent
        Component.onCompleted: setSource(Qt.resolvedUrl("Wallpaper.qml"), {
            preferences: Qt.binding(() => desktop.preferences),
            background: Qt.binding(() => desktop.backgroundService),
            output: Qt.binding(() => desktop.screen),
            covered: Qt.binding(() => desktop.locked || desktop.covered)
        })
    }

    DesktopIcons {
        id: grid
        shelf: desktop.shelf
        overlayKeyTarget: desktop.mode ? outside : null
        locations: desktop.locations
        appLibrary: desktop.appLibrary
        anchors.fill: parent
        preferences: desktop.preferences
        fileModel: files
        items: desktop.icons
        primary: desktop.primary
        ready: desktop.preferences.ready && files.ready && file.ready &&
            (!desktop.shortcuts.length || DesktopEntries.applications.values.length > 0)
        showing: desktop.preferences.showIcons && !repaint.running
        onCommand: action => desktop.invoke(action)
        onActivate: item => desktop.activate(item)
        onMenu: (item, position, fromKeys) => desktop.showMenu(item ? "icons" : "desktop", item, position, fromKeys)
        onDropMenu: (request, position) => desktop.showMenu("drop", request, position)
        onLinkFiles: (paths, position) => desktop.linkFiles(paths, position)
    }

    DesktopFiles {
        id: files
        anchors.fill: parent
        strings: desktop.strings
        explorer: desktop.locations.explorer
        fileTypes: desktop.locations.fileTypes
        onPasteShortcuts: (data, position) => {
            if (data.shortcuts.length) desktop.editShortcuts(desktop.availableShortcuts(data.shortcuts), [], position)
            else desktop.linkFiles(data.desktopCopies, position)
        }
        onImported: (paths, position, sources) => {
            if (!paths.length) return
            desktop.revealIcons()
            grid.imported(paths, position, sources)
        }
        onRenamed: (before, after) => {
            const oldAlias = desktop.filePrefix + before.slice(directory.length + 1)
            const newAlias = desktop.filePrefix + after.slice(directory.length + 1)
            const linked = desktop.shortcuts.includes(oldAlias)
            if (linked)
                desktop.save([...new Set(desktop.shortcuts.map(id => id === oldAlias ? newAlias : id))])
            grid.renamed(before, after, linked ? oldAlias : "", newAlias)
        }
    }

    // Explorer dismisses the menu, clears the icon view and paints it
    // again. The last highlighted command lingers briefly over the wallpaper.
    Timer { id: repaint; interval: 80 }
    Rectangle {
        anchors.fill: parent
        color: "#12000000"
        visible: repaint.running && (!desktop.preferences.showIcons || desktop.icons.length === 0)
    }
    SelectionFade { id: command; screen: desktop.screen; locked: desktop.locked }

    PanelWindow {
        id: overlay
        screen: desktop.screen
        visible: desktop.mode !== "" && !desktop.locked
        anchors { left: true; right: true; top: true; bottom: true }
        color: "transparent"
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.namespace: "luna-menu"
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.keyboardFocus: WlrKeyboardFocus.Exclusive

        MenuBackdrop {
            id: outside
            panel: overlay
            onOutsidePress: {
                if (desktop.pickerBusy) return
                if (!desktop.settingsPicker && settings.item?.modified) {
                    settings.item.dismiss()
                    return
                }
                if (!desktop.settingsPicker) focusBehind()
                desktop.closePicker()
            }
            focus: true
            Keys.onPressed: event => {
                if (context.handleKey(event)) event.accepted = true
                else if (event.key === Qt.Key_Escape || (event.key === Qt.Key_F4 && (event.modifiers & Qt.AltModifier))) {
                    desktop.dismiss()
                    event.accepted = true
                } else if (event.key === Qt.Key_F5) {
                    desktop.invoke("refresh")
                    event.accepted = true
                } else if (event.matches(StandardKey.Undo)) {
                    desktop.invoke("undo")
                    event.accepted = true
                }
            }
        }

        Cascade {
            id: context
            strings: desktop.strings
            width: overlay.width
            height: desktop.height
            rowsFor: desktop.actions
            onPicked: (row, rect) => {
                command.play(row, rect)
                desktop.invoke(row.id)
            }
        }

        Loader {
            id: settings
            active: ["settings", "resourceSettings", "shelfTab"].includes(desktop.mode)
            visible: !desktop.settingsPicker
            anchors.centerIn: parent
            sourceComponent: ThemeSettings {
                initialTab: desktop.mode === "resourceSettings" ? "resourceTab"
                    : desktop.mode === "shelfTab" ? "shelfTab" : "desktop"
                workHeight: desktop.height
                desktopGrid: grid
                strings: desktop.strings
                preferences: desktop.preferences
                width: Math.min(overlay.width - 12, preferredWidth)
                height: Math.min(desktop.height - 12, preferredHeight)
                onSortIcons: (key, descending) => desktop.sortIcons(key, descending)
                onChooseWallpaper: path => wallpaperChange.select(path)
                onConfigure: action => {
                    if (action === "add" || action === "avatar") desktop.settingsPicker = action
                    else if (action === "close") desktop.dismiss()
                    else desktop.invoke(action)
                }
            }
        }

        Loader {
            id: shortcutsPicker
            active: desktop.mode === "picker" || desktop.settingsPicker === "add"
            anchors.centerIn: parent
            sourceComponent: ShortcutPicker {
                workHeight: desktop.height
                appLibrary: desktop.appLibrary
                strings: desktop.strings
                pinned: desktop.shortcuts
                saveError: !file.ready || file.writeFailed
                width: Math.min(overlay.width - 12, preferredWidth)
                height: Math.min(desktop.height - 12, preferredHeight)
                onChosen: (additions, removals) => {
                    const point = desktop.mode === "picker" ? desktop.menuPoint : null
                    if (desktop.editShortcuts(additions, removals, point)) desktop.closePicker()
                }
                onDismiss: desktop.closePicker()
            }
        }

        Loader {
            id: picturePicker
            active: desktop.mode === "avatar" || desktop.settingsPicker === "avatar"
            anchors.centerIn: parent
            sourceComponent: AvatarPicker {
                workHeight: desktop.height
                locations: desktop.locations
                width: Math.min(overlay.width - 12, Style.space(468))
                height: Math.min(desktop.height - 12, Style.space(414))
                strings: desktop.strings
                onDismiss: desktop.closePicker()
            }
        }
    }
}
