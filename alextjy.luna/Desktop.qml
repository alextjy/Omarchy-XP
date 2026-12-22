pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.Commons
import "DesktopShortcuts.js" as Shortcuts
import "Settings.js" as Settings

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
    property var shelf
    readonly property bool widgetMetrics: widgetBoard.metrics
    readonly property bool widgetGpu: widgetBoard.gpu
    readonly property bool resourceSettingsVisible: settings.visible && settings.item?.page === "resourceTab"
    required property bool primary
    required property var widgets
    property var route: null
    readonly property string mode: route?.mode ?? ""
    readonly property var target: route?.target ?? null
    readonly property string settingsPicker: route?.picker ?? ""
    readonly property bool pickerBusy: !!shortcutsPicker.item?.modified || !!picturePicker.item?.modified
        || !!picturePicker.item?.saving
    readonly property bool editing: pickerBusy || !!settings.item?.modified
    readonly property var shortcuts: [...new Set(file.values.filter(id => typeof id === "string" && id.length > 0))]
    readonly property alias iconGrid: grid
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
    onLockedChanged: if (locked && !editing) dismiss()

    SettingsFile {
        id: file
        defaults: []
        path: I18n.configHome + "/omarchy/luna-shortcuts.json"
    }

    function save(ids) {
        if (file.commit(ids)) return true
        if (!shortcutsPicker.active)
            Util.execArgv(["omarchy-notification-send", "Luna", strings.t("writeError")])
        return false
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

    function undoShortcuts() {
        const {restored, positions, keys} = Shortcuts.restore(shortcuts, removed, preferences.positions)
        if (keys.length) {
            const previous = shortcuts
            if (!save(restored)) return false
            const changes = preferences.autoArrange ? {} : {positions}
            if (!preferences.showIcons) changes.showIcons = true
            if (Object.keys(changes).length && !preferences.update(changes)) {
                save(previous)
                return false
            }
            grid.selectItems(keys)
        }
        removed = []
        return true
    }

    function controlShortcuts(data) {
        if (!file.ready || !preferences.ready) return {error: "unavailable"}
        const previous = shortcuts.slice()
        const deleted = removed.map(item => item.id)
        if (data.action === "list") return {ids: previous, removed: deleted}
        if (pickerBusy) return {error: "busy"}
        if (data.expected && !Settings.same(data.expected, previous)) return {error: "conflict"}
        if (data.action === "set") {
            if (!Settings.same(previous, data.ids)) {
                if (!save(data.ids)) return {error: "save"}
                removed = []
            }
        } else if (data.action === "undo") {
            if (!deleted.length || !Settings.same(data.removed, deleted)) return {error: "conflict"}
            if (!undoShortcuts()) return {error: "save"}
        } else if (data.action === "edit") {
            const additions = data.add ?? []
            const removals = data.remove ?? []
            if (!Settings.same(availableShortcuts(additions), additions)
                    || removals.some(id => !previous.includes(id))) return {error: "conflict"}
            if (!editShortcuts(additions, removals)) return {error: "save"}
        } else if (data.action === "paste") {
            const ids = data.mode === "shortcuts" ? availableShortcuts(data.items)
                : unlinkedFiles(data.items).map(name => filePrefix + name)
            if (!ids.length) return {error: "conflict"}
            if (!editShortcuts(ids)) return {error: "save"}
        } else return {error: "invalid"}
        return {previous, ids: shortcuts, removed: removed.map(item => item.id)}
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
            const command = entry.id.startsWith("luna-appimage-")
                ? entry.command.map(word => word.replace(/%%/g, "%"))
                : entry.command.filter(word => !/^%[a-zA-Z]$/.test(word))
            if (command.length) {
                Util.execArgv(["omarchy-launch-tui"].concat(command))
                return
            }
        }
        // The shell can predate the theme switch, and uwsm may start a
        // service with a different environment from the compositor.
        const launch = ["uwsm-app", "--", "env"]
        const plugin = Quickshell.env("HOME") + "/.config/omarchy/plugins/alextjy.luna"
        const append = (name, separator, value) => {
            const current = Quickshell.env(name)
            const values = current ? current.split(separator) : []
            if (!values.includes(value)) values.push(value)
            launch.push(name + "=" + values.join(separator))
        }
        append("QT_PLUGIN_PATH", ":", plugin + "/capture/qt")
        append("QT_QPA_GENERIC_PLUGINS", ",", "luna-scroll")
        if (!Quickshell.env("FONTCONFIG_FILE")) {
            const fonts = decodeURIComponent(Qt.resolvedUrl("fonts.conf").toString().slice(7))
            launch.push("FONTCONFIG_FILE=" + fonts)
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
            openPage("resourceSettings")
        }
    }

    // A taskbar or start-menu request must not unload an unfinished editor.
    function openPage(name, point = null, entry = null) {
        if (locked || editing) return false
        context.trim(0)
        route = {mode: name, point, target: entry}
        return true
    }

    function dismiss() {
        context.trim(0)
        route = null
    }

    function closePicker() {
        if (!settingsPicker) {
            dismiss()
            return
        }
        route = {mode}
        settings.item?.focusPage()
    }

    function sortIcons(key, descending) {
        if (!preferences.update(Settings.sortChanges(key, descending, icons.map(item => item.key)))) return false
        if (key) grid.scrollX = 0
        return true
    }

    // Let a switch finish even if the user closes Settings. Only the last
    // selection needs applying while the shell is changing backgrounds.
    CommandProcess {
        id: wallpaperChange
        property string current: ""
        property string pending: ""
        command: ["omarchy-theme-bg-set", current]
        function select(path) {
            if (current) {
                pending = path
                return
            }
            pending = ""
            current = path
            running = true
        }
        onCompleted: (code, crashed) => {
            current = ""
            if (pending) select(pending)
            else if (code !== 0 || crashed)
                Util.execArgv(["omarchy-notification-send", "Luna", desktop.strings.t("wallpaperFailed")])
        }
    }

    function showMenu(kind, entry, point, fromKeys = false) {
        if (!openPage(kind, point, entry)) return
        if (kind === "desktop" || entry?.art === "folder") files.checkClipboard()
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
        if (kind === "widget") {
            const fixed = !!target?.locked || !!widgets.settings.locked
            return [row("widget.edit", {bold: true}),
                row("widget.layout", {check: widgets.editing, disabled: fixed}),
                row("widget.resize", {submenu: "widgetSize", disabled: fixed || widgets.find(target?.id)?.resizable === false}),
                row("widget.style", {submenu: "widgetStyle"}), separator,
                row("widget.lock", {check: !!target?.locked}), row("widget.duplicate",
                    {disabled: widgets.find(target?.id)?.allowMultiple === false}), separator, row("widget.remove")]
        }
        if (kind === "widgetSize")
            return ["small", "medium", "large"].map(key => row("widget." + key))
        if (kind === "widgetStyle")
            return ["default", "classic", "glass", "minimal"].map(key =>
                row("widget." + key, {radio: (target?.style || "default") === key}))
        if (kind === "widgets") {
            return [row("widget.add"), row("widget.layout", {check: widgets.editing, disabled: !!widgets.settings.locked}),
                row("widget.enabled", {check: !!widgets.settings.enabled}), row("widget.lockAll", {check: !!widgets.settings.locked})]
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
            return preferences.sortModes.map(id => row(id, {radio: preferences.sortMode === id})).concat([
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
            row("widget.tab", {submenu: "widgets", art: "apps"}),
            row("privacyPanel", {label: strings.t("privacy"), art: "lock"}), separator,
            row("themeSettings", {art: "appearance"}), row("properties")]
    }

    function refresh() {
        grid.selection = []
        file.reload()
        files.refresh()
        repaint.restart()
    }

    function configureWidget(key) {
        widgets.selected = key
        openPage("widgetSettings")
    }

    function invoke(action) {
        if (action.startsWith("widget.")) {
            const item = target
            dismiss()
            switch (action) {
            case "widget.add": configureWidget(""); break
            case "widget.edit": configureWidget(item.key); break
            case "widget.layout": widgets.editing = !widgets.editing; break
            case "widget.enabled": widgets.configure({enabled: !widgets.settings.enabled}); break
            case "widget.lockAll": widgets.configure({locked: !widgets.settings.locked}); break
            case "widget.lock": widgets.patch(item.key, {locked: !item.locked}); break
            case "widget.duplicate": widgets.run(["duplicate", item.key]); break
            case "widget.small":
            case "widget.medium":
            case "widget.large": {
                const spec = widgets.find(item.id)
                if (spec) widgets.patch(item.key, {size: action === "widget.small" ? spec.minimumSize
                    : action === "widget.medium" ? spec.defaultSize : spec.defaultSize.map(n => Math.min(4096, Math.round(n * 1.5)))})
                break
            }
            case "widget.default":
            case "widget.classic":
            case "widget.glass":
            case "widget.minimal": widgets.patch(item.key, {style: action === "widget.default" ? "" : action.slice(7)}); break
            case "widget.remove": widgets.run(["remove", item.key]); break
            }
            return
        }
        if (mode === "resources" && action.startsWith("resource.")) {
            dismiss()
            if (action === "resource.viewer") preferences.showResourceViewer()
            else if (action === "resource.open") launchResource()
            else if (action === "resource.settings") openPage("resourceSettings")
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
        const point = mode === "desktop" ? route.point : Qt.point(-1, -1)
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
            if (removed.length) undoShortcuts()
            break
        case "show": preferences.update({showIcons: !preferences.showIcons}); break
        case "autoArrange": preferences.update({autoArrange: !preferences.autoArrange}); break
        case "alignToGrid": preferences.update({alignToGrid: !preferences.alignToGrid}); break
        case "add": openPage("picker", point); break
        case "avatar": openPage("avatar"); break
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
        case "themeSettings": openPage("settings"); break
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
        Accessible.name: desktop.strings.t("desktop")
        shelf: desktop.shelf
        onEscapePressed: desktop.widgets.editing = false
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

    DesktopWidgets {
        id: widgetBoard
        anchors.fill: parent
        service: desktop.widgets
        preferences: desktop.preferences
        output: desktop.screen
        primary: desktop.primary
        covered: desktop.covered || desktop.locked
        grid: grid
        onMenu: (item, position) => desktop.showMenu("widget", item, position)
        onConfigure: key => desktop.configureWidget(key)
    }

    DesktopFiles {
        id: files
        anchors.fill: parent
        strings: desktop.strings
        explorer: desktop.locations.explorer
        fileTypes: desktop.locations.fileTypes
        thumbnailsEnabled: desktop.visible && !desktop.covered && grid.showing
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
            active: ["settings", "resourceSettings", "shelfTab", "widgetSettings", "clipTab"].includes(desktop.mode)
            visible: !desktop.settingsPicker
            anchors.centerIn: parent
            sourceComponent: ThemeSettings {
                initialTab: desktop.mode === "resourceSettings" ? "resourceTab"
                    : desktop.mode === "widgetSettings" ? "widget.tab" : desktop.mode === "settings" ? "desktop" : desktop.mode
                widgets: desktop.widgets
                outputName: desktop.screen?.name ?? "primary"
                workHeight: desktop.height
                desktopGrid: grid
                strings: desktop.strings
                preferences: desktop.preferences
                width: Math.min(overlay.width - 12, preferredWidth)
                height: Math.min(desktop.height - 12, preferredHeight)
                onSortIcons: (key, descending) => desktop.sortIcons(key, descending)
                onChooseWallpaper: path => wallpaperChange.select(path)
                onConfigure: action => {
                    if (action === "add" || action === "avatar") desktop.route = {mode: desktop.mode, picker: action}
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
                    const point = desktop.mode === "picker" ? desktop.route.point : null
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
