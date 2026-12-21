.pragma library

// Use percentages in the settings file. A missing key follows Hyprland, even
// when another control has been changed. These are the offline Omarchy values.
var defaults = {
    sensitivity: 50, tap_to_click: true, clickfinger_behavior: true, disable_while_typing: true,
    scroll_factor: 40, natural_scroll: false, drag_3fg: 0, tap_and_drag: true, drag_lock: 0
}
var ranges = {sensitivity: [0, 100], scroll_factor: [5, 300], drag_3fg: [0, 2], drag_lock: [0, 2]}
var searchKeys = ["point", "scroll", "drag", "three", "four", "timeout", "sticky", "reset", ...Object.keys(defaults)]
    .map(key => "touchpad." + key)

function valid(key, value) {
    const range = ranges[key]
    if (range) return Number.isInteger(value) && value >= range[0] && value <= range[1]
    return typeof defaults[key] === "boolean" && typeof value === "boolean"
}

function change(saved, key, value) {
    const next = saved && typeof saved === "object" && !Array.isArray(saved) ? Object.assign({}, saved) : {}
    if (key === "reset") {
        for (const name of Object.keys(defaults)) delete next[name]
    } else if (valid(key, value)) {
        next[key] = value
    }
    return next
}

function normalize(saved, status) {
    const options = Object.assign({}, defaults)
    const overrides = {}
    for (const key of Object.keys(defaults)) {
        if (valid(key, saved?.[key])) {
            options[key] = overrides[key] = saved[key]
            continue
        }
        let value = status?.[key]
        if (key === "sensitivity" && Number.isFinite(value)) value = Math.round((value + 1) * 50)
        if (key === "scroll_factor" && Number.isFinite(value)) value = Math.round(value * 100)
        if (valid(key, value)) options[key] = value
    }
    options.overrides = overrides
    options.devices = Number.isInteger(status?.devices) ? status.devices : -1
    options.fingers = Number.isInteger(status?.fingers) ? status.fingers : 0
    options.speedFailed = status?.speedFailed === true
    options.dragSupported = Number.isInteger(status?.drag_3fg)
    return options
}

// Serialize only explicit, checked fields. Device names stay in the compositor.
function luaTable(options) {
    const fields = []
    for (const key of Object.keys(defaults)) {
        let value = options.overrides[key]
        if (!valid(key, value)) continue
        if (key === "sensitivity") value = (value - 50) / 50
        if (key === "scroll_factor") value /= 100
        fields.push(key + "=" + value)
    }
    return "{" + fields.join(",") + "}"
}
