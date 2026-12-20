.pragma library

var edges = ["disabled", "maximize", "leftHalf", "rightHalf", "topHalf", "bottomHalf",
             "topLeft", "topRight", "bottomLeft", "bottomRight"]
var gestures = edges.concat(["centerWindow", "restore", "minimize", "fullscreen", "close",
                             "previousWorkspace", "nextWorkspace", "hideApp", "closeApp", "expose"])
var modifiers = ["disabled", "Super", "Shift", "Ctrl", "Alt"]
var modifierKeys = ["anywhere", "displays", "spaces", "thirds"]
var grids = ["2x2", "3x2", "3x3"]
var barActions = ["disabled", "cycleBack", "cycleForward", "minimize", "restore", "centerWindow", "expose"]
var buttonActions = ["disabled", "activateWindow", "cycleBack", "cycleForward", "newWindow",
                     "minimize", "hideApp", "close", "closeApp", "fullscreen", "maximize", "restore",
                     "centerWindow", "expose"].concat(edges.slice(2))
var defaults = {
    holdTime: 350, turnAngle: 25,
    edgeSnap: true, dragRestore: true, resizeAdjacent: true, focusAfterSnap: false, movePointer: false,
    edgeUp: "maximize", edgeDown: "disabled", edgeLeft: "leftHalf", edgeRight: "rightHalf",
    edgeTopLeft: "topLeft", edgeTopRight: "topRight", edgeBottomLeft: "bottomLeft", edgeBottomRight: "bottomRight",
    preview: true, gestures: true, invert: false, wheel: false, taskButtons: true, emptyBar: true, hotkeys: false,
    swipeUp: "maximize", swipeDown: "minimize", swipeLeft: "leftHalf", swipeRight: "rightHalf",
    swipeTopLeft: "topLeft", swipeTopRight: "topRight", swipeBottomLeft: "bottomLeft", swipeBottomRight: "bottomRight",
    pinchIn: "close", pinchOut: "fullscreen", middleClick: "centerWindow", grid: "2x2", keyboard: "arrows",
    buttonUp: "activateWindow", buttonDown: "minimize", buttonLeft: "cycleBack", buttonRight: "cycleForward",
    buttonIn: "closeApp", buttonOut: "newWindow",
    barUp: "restore", barDown: "minimize", barLeft: "cycleBack", barRight: "cycleForward",
    barIn: "centerWindow", barOut: "disabled",
    anywhere: "Super", displays: "Alt", spaces: "Ctrl", thirds: "Shift",
    distance: 8, corner: 48, gap: 0, outline: "blue", thickness: 4, opacity: 72, threshold: 36, pinch: 30, timeout: 800
}
var ranges = {
    holdTime: [150, 1500], turnAngle: [5, 90],
    distance: [1, 40], corner: [8, 160], gap: [0, 32], thickness: [1, 12],
    opacity: [10, 100], threshold: [10, 120], pinch: [10, 60], timeout: [300, 2000]
}

function choices(key) {
    if (key === "grid") return grids
    if (key === "keyboard") return ["arrows", "WASD", "IJKL"]
    if (key === "outline") return ["blue", "green", "gold", "white"]
    if (key.startsWith("button")) return buttonActions
    if (key.startsWith("bar")) return barActions
    if (key.startsWith("edge")) return edges
    if (key.startsWith("swipe") || key.startsWith("pinch") || key === "middleClick") return gestures
    return modifiers
}

// The dispatch contains only known keys, literal enum values, booleans and
// bounded integers. Never pass arbitrary data from the settings file to Lua.
function normalize(saved) {
    const options = Object.assign({}, defaults)
    if (!saved || typeof saved !== "object") return options
    if (saved.unsnapAll === false) options.barIn = "disabled"
    for (const key of Object.keys(defaults)) {
        const value = saved[key]
        if (typeof value !== typeof defaults[key]) continue
        if (typeof value === "string" && !choices(key).includes(value)) continue
        if (typeof value === "number") {
            const range = ranges[key]
            if (!Number.isInteger(value) || value < range[0] || value > range[1]) continue
        }
        options[key] = value
    }
    return options
}

function luaTable(options) {
    return "{" + Object.keys(defaults).map(key => key + "=" + JSON.stringify(options[key])).join(",") + "}"
}
