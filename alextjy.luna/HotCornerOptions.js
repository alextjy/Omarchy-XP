.pragma library

var corners = ["edgeTopLeft", "edgeTopRight", "edgeBottomLeft", "edgeBottomRight"]
var actions = ["disabled", "openStart", "expose", "showDesktop", "restoreDesktop", "switchPrev", "switchNext"]
var delays = [150, 250, 350, 500, 750, 1000, 1500]

function normalize(saved) {
    const options = {delay: delays.includes(saved?.delay) ? saved.delay : 350}
    for (const corner of corners)
        options[corner] = actions.includes(saved?.[corner]) ? saved[corner] : "disabled"
    return options
}

function luaTable(options) {
    const fields = corners.map(key => key + "=" + JSON.stringify(options[key]))
    return "{delay=" + options.delay + "," + fields.join(",") + "}"
}
