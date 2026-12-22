.pragma library
.import "WindowOptions.js" as Windows
.import "TouchOptions.js" as Touch
.import "InputOptions.js" as Inputs
.import "ResourceStats.js" as Resources
.import "SelectionOptions.js" as Clip

var flags = {
    showIcons: true, autoArrange: false, alignToGrid: true, largeIcons: false,
    liveWallpaper: true, eventSounds: true, cablePeek: true, cableResident: false,
    cableEdge: false, hoverMenus: true, autoHideTray: true, descending: false,
    touchEnabled: false, touchPreview: true
}
var wallpaperLimits = [0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100]
var updateIntervals = [0, 15, 30, 60, 180, 360, 720, 1440]
var sortModes = ["", "sort", "sortSize", "sortType", "sortModified"]

function record(value) {
    return value !== null && typeof value === "object" && !Array.isArray(value)
}

function normalize(saved) {
    const model = {}
    for (const [key, initial] of Object.entries(flags))
        model[key] = typeof saved[key] === "boolean" ? saved[key] : initial
    for (const key of ["iconColumns", "iconRows"])
        model[key] = Number.isInteger(saved[key]) && saved[key] > 0 ? saved[key] : 0
    model.wallpaperBatteryLimit = wallpaperLimits.includes(saved.wallpaperBatteryLimit) ? saved.wallpaperBatteryLimit : 30
    model.updateInterval = updateIntervals.includes(saved.updateInterval) ? saved.updateInterval : 60
    model.sortMode = saved.sortMode ?? (saved.sortByName ? "sort" : "")
    model.positions = record(saved.positions) ? saved.positions : {}
    model.order = Array.isArray(saved.order) ? saved.order : []
    model.resources = Resources.normalize(saved.resources)
    model.selection = Clip.normalize(saved.selection)
    model.windows = Windows.normalize(saved.windows)
    model.touchRules = Touch.normalize(saved.touchRules)
    model.inputSources = Inputs.normalize(saved.inputSources)
    return model
}

// Both the desktop and the headless editor use these transitions. Keep
// unrecognised fields from newer releases when changing a single option.
function windowPatch(values, changes) {
    const previous = Windows.normalize(values.windows)
    const next = Object.assign({}, values.windows)
    for (const [key, value] of Object.entries(changes)) {
        if (Windows.modifierKeys.includes(key) && value !== "disabled") {
            const conflict = Windows.modifierKeys.find(other => other !== key && previous[other] === value)
            if (conflict) next[conflict] = previous[conflict] = previous[key]
        }
        next[key] = previous[key] = value
    }
    return next
}

// These two thresholds live on the touch page. Resetting the window
// management page leaves them and keys from newer versions alone.
function windowPageOption(key) {
    return key !== "holdTime" && key !== "turnAngle"
}

function resetWindows(saved) {
    const next = Object.assign({}, saved)
    delete next.unsnapAll
    for (const key of Object.keys(Windows.defaults))
        if (windowPageOption(key)) delete next[key]
    return next
}

function positionOrder(model, layout) {
    // The live layout already resolved old indices, collisions and scaling.
    // Offline, sort comparable coordinates within their original slots.
    const groups = new Map()
    const slots = []
    for (const [key, saved] of Object.entries(model.positions)) {
        let point = layout?.positions?.[key] ?? saved
        if (Number.isInteger(point) && model.iconRows)
            point = {column: Math.floor(point / model.iconRows), row: point % model.iconRows}
        const kind = Number.isInteger(point) ? "index" : Number.isInteger(point?.column) ? "grid" : "pixel"
        if (!groups.has(kind)) groups.set(kind, [])
        const group = groups.get(kind)
        slots.push({group, index: group.length})
        const x = kind === "index" ? point : point?.column ?? point?.x
        const y = point?.row ?? point?.y
        group.push({key, x: Number.isFinite(x) ? x : Infinity, y: Number.isFinite(y) ? y : 0})
    }
    for (const group of groups.values()) group.sort((a, b) => a.x - b.x || a.y - b.y)
    return slots.map(({group, index}) => group[index].key)
}

function arrange(model, patch, layout) {
    const changes = Object.assign({}, patch)
    if ("autoArrange" in changes && changes.autoArrange !== model.autoArrange) {
        if (changes.autoArrange && !model.sortMode && !("order" in changes))
            changes.order = positionOrder(model, layout)
        if (!("positions" in changes)) changes.positions = {}
    }
    return changes
}

function sortChanges(mode, descending, keys) {
    return mode ? {sortMode: mode, descending, order: [], positions: {}}
                : {sortMode: "", descending: false, order: keys}
}

function catalog(model, grid) {
    const defaults = normalize({})
    const result = {}
    function add(key, spec = {}) {
        const [group, name] = key.split(".")
        const current = name ? model[group][name] : model[group]
        const initial = name ? defaults[group][name] : defaults[group]
        const type = Array.isArray(initial) ? "array" : Number.isInteger(initial) ? "integer" : typeof initial
        result[key] = Object.assign({type, current, default: initial, scope: "theme"}, spec)
    }
    for (const key of Object.keys(flags)) add(key)
    add("iconColumns", {minimum: 0, maximum: grid?.horizontal.limit ?? 2147483647})
    add("iconRows", {minimum: 0, maximum: grid?.vertical.limit ?? 2147483647})
    add("wallpaperBatteryLimit", {choices: wallpaperLimits})
    add("updateInterval", {choices: updateIntervals})
    add("sortMode", {choices: sortModes})
    add("order", {scope: "files"})
    add("positions", {scope: "files"})
    for (const [key, initial] of Object.entries(Windows.defaults)) {
        const range = Windows.ranges[key]
        const spec = range ? {minimum: range[0], maximum: range[1]} :
            typeof initial === "boolean" ? {} : {choices: Windows.choices(key)}
        add("windows." + key, spec)
    }
    const options = {
        interval: {choices: Resources.intervals}, memory: {choices: Resources.memoryModes},
        unit: {choices: ["bit", "byte"]}, graph: {choices: Resources.graphs},
        items: {uniqueItemsFrom: Resources.metrics}, order: {uniqueItemsFrom: Resources.metrics},
        app: {scope: "rules", presets: ["", "viewer", "btop"], prefix: "app:"}
    }
    for (const key of Object.keys(defaults.resources)) add("resources." + key, options[key])
    const selection = {
        engine: {choices: Object.keys(Clip.engines)},
        template: {example: "https://example.org/?q={text}"},
        local: {limit: Clip.maxLocal, itemPattern: Clip.localName.source, example: ["unique-lines"]},
        items: {builtins: Clip.actions, localPrefix: Clip.localPrefix, example: ["copy", "local:unique-lines"]}
    }
    for (const key of Object.keys(defaults.selection))
        add("selection." + key, Object.assign({scope: "rules"}, selection[key]))
    result.touchEnabled.scope = "rules"
    const devices = {}
    for (const id of Touch.devices) devices[id] = Touch.inputs(id)
    add("touchRules", {scope: "rules", maxItems: Touch.maxRules, actions: Touch.groups,
        devices,
        modifiers: Touch.modifiers, example: Touch.defaults()[0]})
    const sources = ["keep", "remember"]
    const input = {
        fallback: {presets: sources, sourcePrefixes: ["fcitx:", "xkb:"]},
        position: {choices: Inputs.positions}, duration: {choices: Inputs.durations},
        rules: {maxItems: Inputs.maxRules, kinds: Inputs.scopes, top: Inputs.modes,
            sources, example: Inputs.create(false)},
        shortcuts: {maxItems: Inputs.maxRules, kinds: Inputs.triggers, sources: Inputs.actions,
            keys: Object.keys(Touch.codes), modifiers: Touch.modifiers, example: Inputs.create(true)}
    }
    for (const key of Object.keys(defaults.inputSources))
        add("inputSources." + key, Object.assign({scope: "rules"}, input[key]))
    return result
}

function validPoint(point) {
    const coordinate = n => Number.isInteger(n) && n >= 0 && n <= 2147483647
    if (coordinate(point)) return true  // Legacy cell index.
    if (!record(point)) return false
    return (coordinate(point.row) && coordinate(point.column))
        || (coordinate(point.x) && coordinate(point.y))
}

function valid(spec, value) {
    if (spec.choices) return spec.choices.includes(value)
    if (spec.type === "integer")
        return Number.isInteger(value) && value >= spec.minimum && value <= spec.maximum
    if (spec.type === "object") return record(value) && Object.values(value).every(validPoint)
    if (spec.type === "string") return typeof value === "string" && !/[\x00-\x1f\x7f]/.test(value)
    if (spec.type !== "array") return typeof value === spec.type
    if (!Array.isArray(value)) return false
    if (spec.maxItems) return value.length <= spec.maxItems && value.every(record)
    if (spec.uniqueItemsFrom && (!value.length || !value.every(key => spec.uniqueItemsFrom.includes(key)))) return false
    return value.every(key => typeof key === "string" && key.length > 0) && value.length === new Set(value).size
}

function same(a, b) {
    if (a === b) return true
    if (Array.isArray(a)) return Array.isArray(b) && a.length === b.length && a.every((v, i) => same(v, b[i]))
    return record(a) && record(b) && Object.keys(a).length === Object.keys(b).length
        && Object.keys(a).every(key => same(a[key], b[key]))
}

function edit(saved, request, desktop) {
    const model = normalize(saved)
    const grid = desktop?.iconGrid
    const settings = catalog(model, grid?.ready ? grid : null)
    const known = Object.keys(settings)
    const allowed = key => request.scopes.includes(settings[key].scope)
    const output = {}
    if (request.read) {
        for (const key of known) {
            if (request.key != null && key !== request.key && !key.startsWith(request.key + ".")) continue
            const spec = settings[key]
            if (!allowed(key) && spec.scope !== "theme") {
                delete spec.current
                spec.restricted = true
            }
            spec.writable = allowed(key)
            output[key] = spec
        }
        if (!Object.keys(output).length) return {error: "unknown"}
        return {settings: output}
    }
    const changes = {}
    const windowChanges = {}
    const selectionChanges = {}
    const patch = request.patch ?? {}
    if (request.reset) {
        for (const key of known) {
            if (request.reset === "windows" && !windowPageOption(key.split(".")[1])) continue
            if (request.reset === "all" || key === request.reset || key.startsWith(request.reset + "."))
                patch[key] = settings[key].default
        }
    }
    if (!Object.keys(patch).length) return {error: "unknown"}
    for (const [key, value] of Object.entries(patch)) {
        if (!known.includes(key)) return {error: "unknown", key}
        if (!allowed(key)) return {error: "permission", key}
        if (!valid(settings[key], value)) return {error: "invalid", key}
        if (request.expected && Object.keys(request.expected).includes(key)
                && !same(settings[key].current, request.expected[key])) return {error: "conflict", key}
        const [group, option] = key.split(".")
        if (!option) changes[key] = value
        else if (group === "windows") windowChanges[option] = value
        else if (group === "selection") selectionChanges[option] = value
        else {
            if (!changes[group]) changes[group] = Object.assign({}, saved[group])
            changes[group][option] = value
        }
    }
    if (request.reset === "windows") changes.windows = resetWindows(saved.windows)
    else if (Object.keys(windowChanges).length) changes.windows = windowPatch(saved, windowChanges)
    if (Object.keys(selectionChanges).length) changes.selection = Clip.patch(saved.selection, selectionChanges)
    if (("sortMode" in patch && patch.sortMode !== model.sortMode)
            || ("descending" in patch && patch.descending !== model.descending)) {
        const mode = patch.sortMode ?? model.sortMode
        const sorted = sortChanges(mode, patch.descending ?? false, desktop?.icons.map(item => item.key) ?? model.order)
        for (const [key, value] of Object.entries(sorted))
            if (!(key in changes)) changes[key] = value
    }
    const next = Object.assign({}, saved, arrange(model, changes, grid?.ready ? grid.layout : null))
    const updated = normalize(next)
    const final = catalog(updated, null)
    // Legacy reads tolerate malformed entries. A new write must never silently
    // drop a rule, clamp a value, or swallow a conflicting binding.
    for (const [key, value] of Object.entries(patch)) {
        const actual = final[key].current
        if (settings[key].maxItems) {
            if (value.length !== actual.length) return {error: "invalid", key}
            for (let i = 0; i < value.length; ++i) {
                const fields = key === "touchRules" ? Touch.defaults()[0] : Inputs.create(key === "inputSources.shortcuts")
                if (Object.keys(value[i]).some(field => !Object.keys(fields).includes(field))) return {error: "invalid", key}
            }
        } else if (key === "resources.order") {
            if (!same(value, actual.slice(0, value.length))) return {error: "invalid", key}
        } else if (!same(value, actual)) return {error: "invalid", key}
    }
    if ((changes.inputSources || "touchRules" in changes || "touchEnabled" in changes)
        && updated.touchEnabled && updated.touchRules.some(rule => rule.enabled && Touch.inputConflict(rule, updated.inputSources)))
        return {error: "conflict", key: "touchRules"}
    for (const key of known) {
        if (same(settings[key].current, final[key].current)) continue
        if (!allowed(key)) return {error: "permission", key}
        output[key] = {previous: settings[key].current, current: final[key].current}
    }
    return {changes: output, next: Object.keys(output).length ? next : saved}
}
