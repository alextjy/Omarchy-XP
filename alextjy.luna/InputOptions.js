.pragma library
.import "TouchOptions.js" as Touch

var positions = ["caret", "pointer", "center", "bottom"]
var durations = [500, 900, 1500, 2500, 4000]
var scopes = ["app", "site", "program", "title"]
var modes = ["system", "function", "media"]
var triggers = ["chord", "tap", "double"]
var actions = ["next", "previous", "last", "show"]
var maxRules = 128

function choices(ids, strings) {
    return ids.map(id => ({value: id, label: strings.t("input." + id)}))
}

function sourceChoices(sources, strings, shortcut, current) {
    const options = choices(shortcut ? actions : ["keep", "remember"], strings).concat(sources)
    if (sourceId(current) && !options.some(entry => entry.value === current))
        options.push({value: current, label: strings.t("inputMissing").arg(current.split(":").slice(1).join(":"))})
    return options
}

function create(shortcut) {
    return shortcut
        ? {kind: "chord", mods: "Ctrl+Alt", key: "Space", source: "next", enabled: true}
        : {kind: "app", match: "", source: "remember", punctuation: false, top: "system", enabled: true}
}

function sourceId(value) {
    return typeof value === "string" && /^(xkb|fcitx):[^\s\x00-\x1f\x7f]{1,192}$/.test(value)
}

function pattern(kind, text) {
    const trimmed = text.trim()
    if (kind !== "site") return trimmed
    const parts = trimmed.replace(/^https?:\/\//i, "").replace(/\/+$/, "").split("/")
    parts[0] = parts[0].toLowerCase().replace(/^\*\./, "").replace(/\.$/, "")
    return parts.join("/")
}

function valid(rule, shortcut) {
    if (!rule || typeof rule.enabled !== "boolean") return false
    if (shortcut) {
        if (!triggers.includes(rule.kind) || !Touch.modifiers.includes(rule.mods)
            || (!actions.includes(rule.source) && !sourceId(rule.source))) return false
        if (rule.kind !== "chord") return !!rule.mods
        return Object.keys(Touch.codes).includes(rule.key) && (!!rule.mods || /^F\d+$/.test(rule.key))
    }
    if (!scopes.includes(rule.kind) || !Touch.validApp(rule.match) || !rule.match
        || !modes.includes(rule.top) || typeof rule.punctuation !== "boolean"
        || (!["keep", "remember"].includes(rule.source) && !sourceId(rule.source))) return false
    if (rule.kind === "site")
        return /^[a-z0-9](?:[a-z0-9-]*[a-z0-9])?(?:\.[a-z0-9](?:[a-z0-9-]*[a-z0-9])?)*(?:\/[^\s?#\\]*)?$/.test(rule.match)
    if (rule.kind === "program") return !/[\s/]/.test(rule.match)
    return true
}

function conflicts(a, b) {
    if (a.kind === "title" && b.kind === "title") return a.match.toLowerCase() === b.match.toLowerCase()
    if (scopes.includes(a.kind)) return a.kind === b.kind && a.match === b.match
    if (a.mods !== b.mods) return false
    if (a.kind === "chord" || b.kind === "chord") return a.kind === b.kind && a.key === b.key
    // A single tap must not fire on the way to a double tap.
    return true
}

function rules(saved, shortcut) {
    const result = []
    if (!Array.isArray(saved)) return result
    for (const value of saved.slice(0, maxRules)) {
        if (!value || typeof value !== "object") continue
        const row = Object.assign(create(shortcut), value)
        // The editor suggests Ctrl+Alt+Space. Never fill in a missing physical
        // trigger when loading a saved binding, as it could shadow a later one.
        if (shortcut && (value.mods === undefined || (row.kind === "chord" && value.key === undefined))) continue
        if (!shortcut && typeof row.match === "string") row.match = pattern(row.kind, row.match)
        if (valid(row, shortcut) && !result.some(other => conflicts(row, other))) result.push(row)
    }
    return result
}

function normalize(saved) {
    const value = saved || {}
    return {
        enabled: value.enabled === true,
        fallback: value.fallback === "remember" || sourceId(value.fallback) ? value.fallback : "keep",
        onSwitch: value.onSwitch !== false,
        onFocus: value.onFocus === true,
        onHold: value.onHold === true,
        taskbar: value.taskbar !== false,
        position: positions.includes(value.position) ? value.position : "caret",
        duration: durations.includes(value.duration) ? value.duration : 900,
        rules: rules(value.rules, false),
        shortcuts: rules(value.shortcuts, true)
    }
}

function activeShortcuts(options, sources) {
    if (!options.enabled) return []
    return options.shortcuts.filter(rule => rule.enabled
        && (actions.includes(rule.source) || sources.some(source => source.value === rule.source)))
}

// Frames echo a uint32 index. Share the counter across bars in this QML
// engine, reserving 0..127 for events from pre-upgrade tables.
var shortcutRevision = Date.now()
function nextShortcutBase() {
    const ranges = 0x100000000 / maxRules - 1
    shortcutRevision = shortcutRevision % ranges + 1
    return shortcutRevision * maxRules
}

function shortcutAction(shortcuts, base, event) {
    const match = /^luna-input,key,([1-9]\d{0,9})$/.exec(event)
    if (!match) return ""
    return shortcuts[Number(match[1]) - base]?.source ?? ""
}

function luaTable(options, shortcuts, base) {
    if (!options.enabled) return "{}"
    const bindings = shortcuts.map((rule, index) => {
        const key = rule.kind === "chord" ? Touch.codes[rule.key] : 0
        return "{index=" + (base + index) + ",key=" + key + ",mods=" + Touch.mask(rule.mods)
            + ",twice=" + (rule.kind === "double") + "}"
    })
    const apps = options.rules.filter(rule => rule.enabled && rule.kind === "app"
        && (rule.punctuation || rule.top !== "system")).map(rule => {
        return "{app=" + JSON.stringify(rule.match) + ",punctuation=" + rule.punctuation
            + ",top=" + JSON.stringify(rule.top) + "}"
    })
    const watchField = options.fallback !== "keep" || options.rules.some(rule => rule.enabled && rule.source !== "keep")
    return "{hold=" + options.onHold + ",watchField=" + watchField
        + ",bindings={" + bindings.join(",") + "},apps={" + apps.join(",") + "}}"
}
