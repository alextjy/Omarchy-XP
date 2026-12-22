.pragma library

var kinds = ["notes", "tasks", "clipboard", "files"]
var icons = {notes: "editor", tasks: "documents", clipboard: "clipboard", files: "folder"}
var edges = {top: "edgeUp", bottom: "edgeDown", left: "edgeLeft", right: "edgeRight"}
var delays = [0, 100, 150, 250, 350, 500, 750, 1000, 1500, 2000]
var defaultRoot = "~/Documents/Luna Shelf"

function normalize(saved) {
    const chosen = Array.isArray(saved?.items) ? saved.items : []
    const items = chosen.filter((key, index) => kinds.includes(key) && chosen.indexOf(key) === index)
    const root = typeof saved?.root === "string" ? saved.root.trim() : ""
    return {
        enabled: saved?.enabled !== false,
        edge: Object.keys(edges).includes(saved?.edge) ? saved.edge : "top",
        delay: delays.includes(saved?.delay) ? saved.delay : 350,
        root: root || defaultRoot,
        items: items.length ? items : kinds.slice()
    }
}

function target(items, hovered, files) {
    if (files) return items.includes("files") ? "files" : ""
    if (items.includes(hovered)) return hovered
    return items.find(kind => kind !== "files") ?? items[0] ?? ""
}

function localPaths(urls) {
    const paths = []
    for (const url of urls) {
        const match = /^file:\/\/(?:localhost)?(\/[^?#]+)$/.exec(String(url))
        if (!match) return []
        try {
            const path = decodeURIComponent(match[1])
            if (path.includes("\0") || path.split("/").includes("..")) return []
            paths.push(path)
        } catch (error) {
            return []
        }
    }
    return paths
}

function taskLines(body) {
    return body.split("\n").map(line => {
        const match = /^(\s*[-*+]\s+\[)([ xX])\](\s*)(.*)$/.exec(line)
        if (!match) return {prefix: "", done: false, label: line}
        return {prefix: match[1], done: match[2] !== " ", checkedMark: match[2] === "X" ? "X" : "x",
            spacing: match[3], label: match[4]}
    })
}

function markdown(lines) {
    return lines.map(row => {
        if (!row.prefix) return row.label
        return row.prefix + (row.done ? row.checkedMark : " ") + "]" + row.spacing + row.label
    }).join("\n")
}
