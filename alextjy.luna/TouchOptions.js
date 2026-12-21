.pragma library
.import "WindowOptions.js" as Windows
.import "ApplicationSearch.js" as Applications

var devices = ["pad1", "pad2", "pad3", "pad4", "pad5", "touchMouse", "touchKeyboard"]
var cardinal = ["swipeLeft", "swipeRight", "swipeUp", "swipeDown"]
var diagonal = ["swipeTopLeft", "swipeTopRight", "swipeBottomLeft", "swipeBottomRight"]
// Clockwise in screen coordinates. Only swipes are reversed by the frame.
var compass = ["swipeRight", "swipeBottomRight", "swipeDown", "swipeBottomLeft",
               "swipeLeft", "swipeTopLeft", "swipeUp", "swipeTopRight"]
var pinches = ["contract", "expand", "rotateLeft", "rotateRight"]
var mouse = ["middleButton", "sideButton", "extraButton", "rightButton", "leftButton",
             "wheelUp", "wheelDown", "wheelLeft", "wheelRight"]
var masks = {Ctrl: 4, Alt: 8, Shift: 1, Super: 64}
var modifiers = ["", "Ctrl", "Alt", "Shift", "Super", "Ctrl+Alt", "Ctrl+Shift", "Alt+Shift",
                 "Ctrl+Super", "Alt+Super", "Shift+Super", "Ctrl+Alt+Shift", "Ctrl+Alt+Super",
                 "Ctrl+Shift+Super", "Alt+Shift+Super", "Ctrl+Alt+Shift+Super"]

// Physical keys use Linux input codes, shared by the picker and the frame.
var codes = {
    A: 30, B: 48, C: 46, D: 32, E: 18, F: 33, G: 34, H: 35, I: 23, J: 36,
    K: 37, L: 38, M: 50, N: 49, O: 24, P: 25, Q: 16, R: 19, S: 31, T: 20,
    U: 22, V: 47, W: 17, X: 45, Y: 21, Z: 44,
    "1": 2, "2": 3, "3": 4, "4": 5, "5": 6, "6": 7, "7": 8, "8": 9, "9": 10, "0": 11,
    F1: 59, F2: 60, F3: 61, F4: 62, F5: 63, F6: 64, F7: 65, F8: 66, F9: 67,
    F10: 68, F11: 87, F12: 88, F13: 183, F14: 184, F15: 185, F16: 186,
    F17: 187, F18: 188, F19: 189, F20: 190, F21: 191, F22: 192, F23: 193, F24: 194,
    Esc: 1, Space: 57, Enter: 28, Tab: 15, Backspace: 14, Delete: 111, Insert: 110,
    Left: 105, Right: 106, Up: 103, Down: 108, Home: 102, End: 107, PageUp: 104,
    PageDown: 109, Minus: 12, Equal: 13, Comma: 51, Period: 52, Slash: 53,
    BracketLeft: 26, BracketRight: 27, Backslash: 43, Semicolon: 39, Quote: 40, Grave: 41
}
var browser = {
    tabNext: "Ctrl+PageDown", tabPrev: "Ctrl+PageUp", tabNew: "Ctrl+T", tabClose: "Ctrl+W",
    tabReopen: "Ctrl+Shift+T", navBack: "Alt+Left", navForward: "Alt+Right", navReload: "Ctrl+R",
    addressBar: "Ctrl+L", zoomIn: "Ctrl+Equal", zoomOut: "Ctrl+Minus", zoomReset: "Ctrl+0"
}
var editing = {
    touchCopy: "Ctrl+C", touchPaste: "Ctrl+V", touchCut: "Ctrl+X", touchUndo: "Ctrl+Z",
    touchRedo: "Ctrl+Shift+Z", selectAll: "Ctrl+A", touchFind: "Ctrl+F", touchSave: "Ctrl+S"
}
var shortcuts = Object.assign({}, browser, editing)
var systemActions = {
    volumeUp: "audio.raise", volumeDown: "audio.lower", muteSound: "audio.mute-toggle",
    brighter: "brightness.raise", dimmer: "brightness.lower", playPause: "ipc.media.playPause",
    trackPrev: "ipc.media.previous", trackNext: "ipc.media.next", appMenu: "menu.apps",
    showClipboard: "panel.omarchy.clipboard", captureMenu: "menu.capture"
}
var groups = {
    browserActions: Object.keys(browser),
    editActions: Object.keys(editing),
    clickActions: ["leftClick", "rightClick", "centerClick", "doubleClick", "ctrlClick", "shiftClick"],
    windowTab: Windows.gestures.slice(1).concat(["cycleBack", "cycleForward", "toggleFloat", "togglePin"]),
    systemActions: ["start", "showDesktop", "restoreDesktop", "switchPrev", "switchNext"].concat(Object.keys(systemActions)),
    customActions: ["sendKeys", "launchApp", "runScript", "hyperKey", "passThrough"]
}
var maxRules = 128

function inputs(device) {
    if (device === "touchKeyboard") return Object.keys(codes)
    if (device === "touchMouse") return mouse
    if (device === "pad1") return ["holdRelease"]
    return cardinal.concat(device === "pad2" ? [] : diagonal, pinches, ["holdRelease"])
}

function physicalTrigger(trigger, invert) {
    const index = compass.indexOf(trigger)
    return invert && index >= 0 ? compass[(index + 4) % 8] : trigger
}

function fingerCount(device) {
    return device.startsWith("pad") ? Number(device.slice(3)) : 0
}

function category(action) {
    return Object.keys(groups).find(name => groups[name].includes(action))
}

function keyName(key, strings) {
    return key.length === 1 || /^F\d+$/.test(key) ? key : strings.t("key." + key, key)
}

function keyChoices(strings) {
    return Object.keys(codes).map(key => ({value: key, label: keyName(key, strings)}))
}

function actionName(rule, strings, entries) {
    if (rule.action === "sendKeys") {
        const keys = parseChord(rule.value)
        return keys ? chord(keys.mods, keyName(keys.key, strings)) : rule.value
    }
    if (rule.action === "launchApp") return Applications.displayName(entries.byId(rule.value), strings) ?? rule.value
    if (rule.action === "runScript") return rule.value.split("/").pop()
    return strings.t(rule.action === "start" ? "openStart" : rule.action)
}

function create(device, trigger, action) {
    return {device, trigger, action, mods: "", app: "", enabled: true, focusPointer: false, value: ""}
}

function defaults() {
    return [
        create("pad3", "holdRelease", "centerClick"),
        create("pad4", "swipeUp", "start"),
        create("pad4", "contract", "showDesktop"),
        create("pad4", "expand", "restoreDesktop")
    ]
}

function mask(mods) {
    return mods ? mods.split("+").reduce((result, name) => result | masks[name], 0) : 0
}

function chord(mods, key) {
    return mods ? mods + "+" + key : key
}

function parseChord(value) {
    const parts = value.split("+")
    const key = parts.pop()
    const mods = parts.join("+")
    return modifiers.includes(mods) && Object.keys(codes).includes(key) && chord(mods, key) === value
        ? {key, mods} : null
}

function validApp(app) {
    return typeof app === "string" && app.length <= 192 && !/[\x00-\x1f\x7f]/.test(app)
}

function error(rule) {
    if (!rule || !devices.includes(rule.device) || !inputs(rule.device).includes(rule.trigger)
        || !modifiers.includes(rule.mods) || !category(rule.action) || !validApp(rule.app)
        || typeof rule.enabled !== "boolean" || typeof rule.focusPointer !== "boolean"
        || typeof rule.value !== "string") return "invalidRule"
    if (rule.trigger === "leftButton" && !rule.mods) return "leftNeedsMod"
    if (rule.action === "hyperKey" && rule.device !== "touchKeyboard") return "invalidRule"
    if (rule.action === "sendKeys" && !parseChord(rule.value)) return "invalidRule"
    if (rule.action === "launchApp" && (!rule.value || !validApp(rule.value))) return "chooseApp"
    if (rule.action === "runScript" && (!/^\/(?!.*[\x00-\x1f]).+/.test(rule.value) || rule.value.length > 1024))
        return "scriptPathHint"
    return ""
}

function sameTrigger(a, b) {
    return a.device === b.device && a.trigger === b.trigger && a.mods === b.mods && a.app === b.app
}

function matchesShortcut(rule, binding) {
    return rule.device === "touchKeyboard" && rule.action !== "passThrough" && binding.kind === "chord"
        && binding.key === rule.trigger && binding.mods === rule.mods
}

function inputConflict(rule, input) {
    return input?.enabled && input.shortcuts.some(binding => binding.enabled && matchesShortcut(rule, binding))
}

function normalize(saved) {
    if (saved === undefined) return defaults()
    if (!Array.isArray(saved)) return []
    const rules = []
    for (const entry of saved.slice(0, maxRules)) {
        if (!entry || typeof entry !== "object") continue
        const rule = Object.assign(create(entry.device, entry.trigger, entry.action), entry)
        if (!error(rule) && !rules.some(other => sameTrigger(other, rule))) rules.push(rule)
    }
    return rules
}

// Send only validated identifiers, key codes and a quoted application ID.
// Executable paths and desktop entry IDs stay in the shell.
function luaTable(rules, revision = 0) {
    const rows = []
    if (Number.isSafeInteger(revision) && revision > 0) rows.push("revision=" + revision)
    rules.forEach((rule, index) => {
        if (!rule.enabled || error(rule)) return
        const keyboard = rule.device === "touchKeyboard"
        const fingers = fingerCount(rule.device)
        const trigger = keyboard ? "key" : rule.trigger
        const key = keyboard ? codes[rule.trigger] : 0
        const shortcut = shortcuts[rule.action] || (rule.action === "sendKeys" ? rule.value : "")
        const output = shortcut ? parseChord(shortcut) : null
        const action = output ? "sendKeys" : systemActions[rule.action] || rule.action
        rows.push("{trigger=" + JSON.stringify(trigger) + ",fingers=" + fingers + ",key=" + key
            + ",mods=" + mask(rule.mods) + ",app=" + JSON.stringify(rule.app) + ",focus=" + rule.focusPointer
            + ",action=" + JSON.stringify(action) + ",code=" + (output ? codes[output.key] : 0)
            + ",mask=" + (output ? mask(output.mods) : 0) + ",index=" + index + "}")
    })
    return "{" + rows.join(",") + "}"
}
