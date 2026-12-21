import QtQml
import Quickshell.Io
import qs.Commons
import "WindowOptions.js" as WindowOptions
import "HotCornerOptions.js" as HotCorners
import "ShelfOptions.js" as Shelf
import "TouchOptions.js" as TouchOptions
import "InputOptions.js" as InputOptions
import "CalendarOptions.js" as CalendarOptions
import "TouchpadOptions.js" as TouchpadOptions
import "ResourceStats.js" as Resources

FileView {
    id: lunaSettings
    required property var strings
    property var values: ({})
    property bool ready: false
    property bool writeFailed: false
    readonly property bool showIcons: values.showIcons !== false
    readonly property bool autoArrange: values.autoArrange === true
    readonly property bool alignToGrid: values.alignToGrid !== false
    readonly property bool largeIcons: values.largeIcons === true
    readonly property int iconColumns: Number.isInteger(values.iconColumns) && values.iconColumns > 0 ? values.iconColumns : 0
    readonly property int iconRows: Number.isInteger(values.iconRows) && values.iconRows > 0 ? values.iconRows : 0
    readonly property bool liveWallpaper: values.liveWallpaper !== false
    readonly property var wallpaperLimits: [0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100]
    readonly property int wallpaperBatteryLimit: wallpaperLimits.includes(values.wallpaperBatteryLimit)
        ? values.wallpaperBatteryLimit : 30
    readonly property bool eventSounds: values.eventSounds !== false
    readonly property bool cablePeek: values.cablePeek !== false
    readonly property bool cableResident: values.cableResident === true
    readonly property bool cableEdge: values.cableEdge === true
    readonly property bool hoverMenus: values.hoverMenus !== false
    readonly property bool autoHideTray: values.autoHideTray !== false
    readonly property CalendarSubscription calendarSubscription: CalendarSubscription { primary: !!lunaSettings.path }
    readonly property var calendar: CalendarOptions.normalize(values.calendar, calendarSubscription.url)
    readonly property var resourceOptions: Resources.normalize(values.resources)
    property var resourceSample: ({})
    readonly property string resourceAdapter: resourceOptions.adapter || resourceSample.adapter || ""
    readonly property var resourceData: Object.assign({}, resourceSample, resourceSample.links?.[resourceAdapter])
    readonly property var updateIntervals: [0, 15, 30, 60, 180, 360, 720, 1440]
    readonly property int updateInterval: updateIntervals.includes(values.updateInterval) ? values.updateInterval : 60
    property QtObject themeUpdater
    readonly property int themeUpdateMinutes: Number.isInteger(values.themeUpdateMinutes)
        && values.themeUpdateMinutes >= 15 && values.themeUpdateMinutes <= 10080 ? values.themeUpdateMinutes : 0
    readonly property bool themeAutoInstall: themeUpdateMinutes > 0 && values.themeAutoInstall === true
    readonly property string sortMode: values.sortMode ?? (values.sortByName ? "sort" : "")
    readonly property bool descending: values.descending === true
    readonly property var order: Array.isArray(values.order) ? values.order : []
    readonly property var positions: values.positions ?? {}
    readonly property var windows: WindowOptions.normalize(values.windows)
    readonly property string windowConfig: WindowOptions.luaTable(windows)
    readonly property var hotCorners: HotCorners.normalize(values.hotCorners)
    readonly property var shelf: Shelf.normalize(values.shelf)
    readonly property string hotCornerConfig: HotCorners.luaTable(hotCorners)
    readonly property bool touchEnabled: values.touchEnabled === true
    readonly property bool touchPreview: values.touchPreview !== false
    readonly property var touchRules: TouchOptions.normalize(values.touchRules)
    // A rule index only identifies an action within one revision. Changes
    // to a local launch target must invalidate queued events too.
    readonly property string touchDefinition: touchEnabled ? JSON.stringify(touchRules) : ""
    property double touchRevision: 0
    onTouchDefinitionChanged: touchRevision = Math.max(Date.now(), touchRevision + 1)
    readonly property string touchConfig: touchEnabled ? TouchOptions.luaTable(touchRules, touchRevision) : "{}"

    function touchRule(index, revision) {
        if (!touchEnabled || Number(revision) !== touchRevision) return null
        const rule = touchRules[Number(index)]
        return rule?.enabled ? rule : null
    }
    readonly property var inputOptions: InputOptions.normalize(values.inputSources)
    property var inputStatus: ({sources: [], current: ""})
    property QtObject inputEditor
    readonly property bool inputConfiguring: !!inputEditor
    readonly property var inputSource: inputStatus.sources.find(source => source.value === inputStatus.current) ?? null
    readonly property string inputConfig: InputOptions.luaTable(inputOptions, inputStatus.sources)
    property var touchpadStatus: null
    readonly property var touchpad: TouchpadOptions.normalize(values.touchpad, touchpadStatus)
    readonly property string touchpadConfig: TouchpadOptions.luaTable(touchpad)

    signal showCables()
    signal showResourceViewer()
    signal previewSound()
    signal inputCommand(string action)

    function setResourceOptions(changes) {
        return update({resources: Object.assign({}, values.resources, changes)})
    }

    function setShelf(changes) {
        return update({shelf: Object.assign({}, values.shelf, changes)})
    }

    function toggleResource(id) {
        const items = resourceOptions.items
        if (items.length === 1 && items[0] === id) return
        setResourceOptions({items: items.includes(id) ? items.filter(item => item !== id) : items.concat(id)})
    }

    function setInputOptions(changes) {
        return update({inputSources: Object.assign({}, values.inputSources, changes)})
    }

    function setCalendar(key, value) {
        if (key === "url") return calendarSubscription.store(value)
        return update({calendar: Object.assign({}, values.calendar, {[key]: value})})
    }

    function setTouchpad(key, value) {
        return update({touchpad: TouchpadOptions.change(values.touchpad, key, value)})
    }

    function animateWallpaper(onBattery, charge) {
        if (!liveWallpaper) return false
        if (!onBattery || wallpaperBatteryLimit === 0) return true
        return Math.round(charge * 100) > wallpaperBatteryLimit
    }

    function setWindowOption(key, value) {
        const next = Object.assign({}, values.windows, {[key]: value})
        if (WindowOptions.modifierKeys.includes(key) && value !== "disabled") {
            const conflict = WindowOptions.modifierKeys.find(other => other !== key && windows[other] === value)
            if (conflict) next[conflict] = windows[key]
        }
        return update({windows: next})
    }

    function resetWindowOptions() {
        const next = Object.assign({}, values.windows)
        delete next.unsnapAll
        for (const key of Object.keys(WindowOptions.defaults)) {
            if (key !== "holdTime" && key !== "turnAngle") delete next[key]
        }
        return update({windows: next})
    }

    printErrors: false
    watchChanges: true
    atomicWrites: true
    blockWrites: true
    blockAllReads: true
    onFileChanged: reload()
    onLoaded: {
        try {
            const saved = JSON.parse(text())
            ready = !!saved && typeof saved === "object" && !Array.isArray(saved)
            // Reloading an unchanged file after a failed save must not
            // trigger another automatic icon layout save.
            if (ready && JSON.stringify(values) !== JSON.stringify(saved)) values = saved
        } catch (error) {
            ready = false
            console.warn("Luna: invalid theme settings", error)
        }
    }
    onLoadFailed: error => {
        ready = error === FileViewError.FileNotFound
        if (ready && Object.keys(values).length) values = {}
    }
    onSaveFailed: {
        writeFailed = true
        reload()
    }

    function update(changes) {
        if ("autoArrange" in changes && changes.autoArrange !== autoArrange) {
            // Close gaps in column order, preserving a manually arranged desktop.
            if (changes.autoArrange && !sortMode) {
                const points = positions
                changes.order = Object.keys(points).sort((left, right) => {
                    const a = points[left]
                    const b = points[right]
                    return (a.column ?? a.x) - (b.column ?? b.x) || (a.row ?? a.y) - (b.row ?? b.y)
                })
            }
            changes.positions = {}
        }
        // A bad file may contain unrelated preferences. Keep the last
        // valid state until a complete, atomic write succeeds.
        const next = Object.assign({}, values, changes)
        writeFailed = !ready
        if (ready) setText(JSON.stringify(next, null, 2) + "\n")
        if (writeFailed) {
            Util.execArgv(["omarchy-notification-send", "Luna", strings.t("settingsError")])
            return false
        }
        values = next
        return true
    }
}
