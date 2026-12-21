.pragma library
.import "WindowOptions.js" as Windows
.import "ResourceStats.js" as Resources
.import "InputOptions.js" as Inputs

// Only expose settings with a bounded domain. Keep rule contents, launch
// targets, desktop file names and the MCP permissions out of the catalog.
function catalog(prefs, desktop) {
    const settings = {}
    function add(key, current, choices) {
        settings[key] = {current, choices}
    }
    function flags(prefix, options, keys) {
        for (const key of keys) add(prefix + key, options[key], [false, true])
    }

    flags("", prefs, ["showIcons", "autoArrange", "alignToGrid", "largeIcons", "liveWallpaper",
        "eventSounds", "hoverMenus", "autoHideTray", "cablePeek", "cableResident", "cableEdge",
        "touchEnabled", "touchPreview"])
    add("wallpaperBatteryLimit", prefs.wallpaperBatteryLimit, prefs.wallpaperLimits)
    add("updateInterval", prefs.updateInterval, prefs.updateIntervals)
    const grid = desktop?.iconGrid
    if (grid?.ready) {
        settings.iconColumns = {current: prefs.iconColumns, minimum: 0, maximum: grid.horizontal.limit}
        settings.iconRows = {current: prefs.iconRows, minimum: 0, maximum: grid.vertical.limit}
        add("sortMode", prefs.sortMode, ["", ...prefs.sortModes])
        if (prefs.sortModes.includes(prefs.sortMode)) add("descending", prefs.descending, [false, true])
    }

    const resources = prefs.resourceOptions
    flags("resources.", resources, ["enabled", "horizontal", "tooltip"])
    add("resources.interval", resources.interval, Resources.intervals)
    add("resources.memory", resources.memory, Resources.memoryModes)
    add("resources.unit", resources.unit, ["bit", "byte"])
    add("resources.graph", resources.graph, Resources.graphs)
    settings["resources.items"] = {current: resources.items, uniqueItemsFrom: Resources.metrics}

    const input = prefs.inputOptions
    flags("inputSources.", input, ["enabled", "onSwitch", "onFocus", "onHold", "taskbar"])
    add("inputSources.position", input.position, Inputs.positions)
    add("inputSources.duration", input.duration, Inputs.durations)

    for (const key of Object.keys(Windows.defaults)) {
        const current = prefs.windows[key]
        const name = "windows." + key
        if (Windows.ranges[key]) {
            const [minimum, maximum] = Windows.ranges[key]
            settings[name] = {current, minimum, maximum}
        } else {
            add(name, current, typeof current === "boolean" ? [false, true] : Windows.choices(key))
        }
    }
    return settings
}

function valid(setting, value) {
    if (setting.choices) return setting.choices.includes(value)
    if (setting.uniqueItemsFrom) {
        return Array.isArray(value) && value.length > 0 && value.length <= setting.uniqueItemsFrom.length
            && new Set(value).size === value.length && value.every(item => setting.uniqueItemsFrom.includes(item))
    }
    return Number.isInteger(value) && value >= setting.minimum && value <= setting.maximum
}

function save(prefs, desktop, key, value) {
    if (key === "sortMode") return desktop.sortIcons(value, false)
    if (key === "descending") return desktop.sortIcons(prefs.sortMode, value)
    const [group, option] = key.split(".")
    if (group === "windows") return prefs.setWindowOption(option, value)
    if (group === "resources") return prefs.setResourceOptions({[option]: value})
    if (group === "inputSources") return prefs.setInputOptions({[option]: value})
    return prefs.update({[key]: value})
}

function handle(prefs, locked, request, desktop, session) {
    if (locked) return {error: "locked"}
    if (!prefs.ready) return {error: "unavailable"}
    if (!prefs.mcpEnabled) return {error: "disabled"}
    let params
    try {
        params = JSON.parse(request)
    } catch (error) {
        return {error: "invalid"}
    }
    if (!params) return {error: "invalid"}
    const {action, key, value, expected} = params
    if (action === "access") return {theme: prefs.mcpThemeWrite, system: prefs.mcpSystemWrite, session}
    const settings = catalog(prefs, desktop)
    if (action === "get" && key === undefined) return {settings}
    if (typeof key !== "string" || !Object.keys(settings).includes(key)) return {error: "invalid"}
    const setting = settings[key]
    if (action === "get") return {settings: {[key]: setting}}
    if (action !== "set" || !valid(setting, value)) return {error: "invalid"}
    if (!prefs.mcpThemeWrite) return {error: "readOnly"}
    const previous = setting.current
    if (expected !== undefined && JSON.stringify(expected) !== JSON.stringify(previous))
        return {error: "conflict"}
    if (JSON.stringify(value) !== JSON.stringify(previous) && !save(prefs, desktop, key, value))
        return {error: "save"}
    return {key, previous, current: catalog(prefs, desktop)[key].current}
}
