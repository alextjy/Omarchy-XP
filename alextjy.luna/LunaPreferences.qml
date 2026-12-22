import QtQml
import qs.Commons
import "WindowOptions.js" as WindowOptions
import "HotCornerOptions.js" as HotCorners
import "ShelfOptions.js" as Shelf
import "SelectionOptions.js" as Clip
import "TouchOptions.js" as TouchOptions
import "InputOptions.js" as InputOptions
import "CalendarOptions.js" as CalendarOptions
import "TouchpadOptions.js" as TouchpadOptions
import "ResourceStats.js" as Resources
import "lock/Nearby.js" as Nearby
import "Settings.js" as Settings

SettingsFile {
    id: lunaSettings
    required property var strings
    defaults: ({})
    readonly property bool mcpEnabled: values.mcpEnabled === true
    readonly property bool mcpThemeWrite: values.mcpThemeWrite === true
    readonly property bool mcpSystemWrite: values.mcpSystemWrite === true
    readonly property var sortModes: Settings.sortModes.slice(1)
    readonly property var model: Settings.normalize(values)
    readonly property bool showIcons: model.showIcons
    readonly property bool autoArrange: model.autoArrange
    readonly property bool alignToGrid: model.alignToGrid
    readonly property bool largeIcons: model.largeIcons
    readonly property int iconColumns: model.iconColumns
    readonly property int iconRows: model.iconRows
    readonly property bool liveWallpaper: model.liveWallpaper
    readonly property var wallpaperLimits: Settings.wallpaperLimits
    readonly property int wallpaperBatteryLimit: model.wallpaperBatteryLimit
    readonly property bool eventSounds: model.eventSounds
    readonly property bool cablePeek: model.cablePeek
    readonly property bool cableResident: model.cableResident
    readonly property bool cableEdge: model.cableEdge
    readonly property bool hoverMenus: model.hoverMenus
    readonly property bool autoHideTray: model.autoHideTray
    readonly property var resourceOptions: model.resources
    readonly property var nearby: Nearby.normalize(values.nearby)
    readonly property CalendarSubscription calendarSubscription: CalendarSubscription { primary: !!lunaSettings.path }
    readonly property var calendar: CalendarOptions.normalize(values.calendar, calendarSubscription.url)
    property var resourceSample: ({})
    readonly property string resourceAdapter: resourceOptions.adapter || resourceSample.adapter || ""
    readonly property var resourceData: Object.assign({}, resourceSample, resourceSample.links?.[resourceAdapter])
    readonly property var updateIntervals: Settings.updateIntervals
    readonly property int updateInterval: model.updateInterval
    property QtObject iconGrid
    property QtObject nearbyControl
    property QtObject remoteControl
    property QtObject themeUpdater
    readonly property int themeUpdateMinutes: Number.isInteger(values.themeUpdateMinutes)
        && values.themeUpdateMinutes >= 15 && values.themeUpdateMinutes <= 10080 ? values.themeUpdateMinutes : 0
    readonly property bool themeAutoInstall: themeUpdateMinutes > 0 && values.themeAutoInstall === true
    readonly property bool autoUpdateAppImages: values.autoUpdateAppImages === true
    readonly property string sortMode: model.sortMode
    readonly property bool descending: model.descending
    readonly property var order: model.order
    readonly property var positions: model.positions
    readonly property var windows: model.windows
    readonly property string windowConfig: WindowOptions.luaTable(windows)
    readonly property var hotCorners: HotCorners.normalize(values.hotCorners)
    readonly property var shelf: Shelf.normalize(values.shelf)
    readonly property var selection: model.selection
    readonly property string hotCornerConfig: HotCorners.luaTable(hotCorners)
    readonly property bool touchEnabled: model.touchEnabled
    readonly property bool touchPreview: model.touchPreview
    readonly property var touchRules: model.touchRules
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
    readonly property var inputOptions: model.inputSources
    property var inputStatus: ({sources: [], current: ""})
    property QtObject inputEditor
    readonly property bool inputConfiguring: !!inputEditor
    readonly property var inputSource: inputStatus.sources.find(source => source.value === inputStatus.current) ?? null
    readonly property var inputShortcuts: inputConfiguring ? [] : InputOptions.activeShortcuts(inputOptions, inputStatus.sources)
    // Include local actions in the revision, even when the physical keys stay the same.
    readonly property string shortcutDefinition: JSON.stringify(inputShortcuts)
    property double shortcutBase: 0
    onShortcutDefinitionChanged: renewShortcuts()
    readonly property string inputConfig: InputOptions.luaTable(inputOptions, inputShortcuts, shortcutBase)

    function renewShortcuts() {
        shortcutBase = InputOptions.nextShortcutBase()
    }

    function inputAction(event) {
        return InputOptions.shortcutAction(inputShortcuts, shortcutBase, event)
    }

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

    function setSelection(changes) {
        return update({selection: Clip.patch(values.selection, changes)})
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
        return update({windows: Settings.windowPatch(values, {[key]: value})})
    }

    function resetWindowOptions() {
        return update({windows: Settings.resetWindows(values.windows)})
    }

    function control(request, desktop) {
        if (!ready) return {error: "unavailable"}
        const result = Settings.edit(values, request, desktop)
        if (result.next && !request.preview && result.next !== values && !save(result.next))
            return {error: "save"}
        delete result.next
        return result
    }

    function update(changes) {
        return save(Object.assign({}, values, Settings.arrange(model, changes, iconGrid?.ready ? iconGrid.layout : null)))
    }

    function save(next) {
        if (!ready) {
            return false
        }
        if (commit(next)) return true
        Util.execArgv(["omarchy-notification-send", "Luna", strings.t("settingsError")])
        return false
    }
}
