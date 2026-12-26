.pragma library

var defaults = ["copy", "cut", "paste", "link", "mail", "folder", "search", "translate"]
var actions = defaults.concat(["upper", "lower", "join", "custom"])
var maxLocal = 8
var localPrefix = "local:"
var localName = /^[a-zA-Z0-9][a-zA-Z0-9_-]{0,31}$/
var engines = {
    Google: "https://www.google.com/search?q=",
    Bing: "https://www.bing.com/search?q=",
    DuckDuckGo: "https://duckduckgo.com/?q=",
    Baidu: "https://www.baidu.com/s?wd="
}
var icons = {
    copy: "files/art/copy.png", cut: "files/art/cut.png", paste: "files/art/paste.png",
    mail: "art/mail.png", link: "art/internet.png", folder: "art/folder.png", search: "art/search.png",
    custom: "art/shortcut.png", settings: "art/settings.png"
}
var glyphs = {mail: "@", translate: "文A", upper: "AA", lower: "aa", join: "↵"}

function label(id) {
    return id === "settings" ? "themeSettings" : "clip." + id
}

function program(id) {
    return id.startsWith(localPrefix) ? id.slice(localPrefix.length) : ""
}

function glyph(id, options) {
    const name = program(id)
    if (name) return "L" + (options.local.indexOf(name) + 1)
    return glyphs[id] ?? ""
}

function title(id, options, strings) {
    const name = program(id)
    if (name) return glyph(id, options) + " · " + name
    return strings.t(label(id))
}

function kinds(options) {
    const builtin = options.template ? actions : actions.filter(id => id !== "custom")
    return builtin.concat(options.local.map(name => localPrefix + name))
}

function localNames(names) {
    if (!Array.isArray(names)) return []
    return [...new Set(names.filter(name => typeof name === "string" && localName.test(name)))].slice(0, maxLocal)
}

function validTemplate(url) {
    if (typeof url !== "string" || url.length > 2048 || !url.includes("{text}")) return false
    const match = /^https:\/\/([\w.-]+)(?::(\d{1,5}))?\/[^\s\\]*$/i.exec(url)
    return !!match && match[1].split(".").every(part => /^[a-z0-9](?:[a-z0-9-]*[a-z0-9])?$/i.test(part))
        && (!match[2] || (Number(match[2]) > 0 && Number(match[2]) <= 65535))
}

function normalize(saved) {
    const chosen = Array.isArray(saved?.items) ? saved.items : []
    const template = validTemplate(saved?.template) ? saved.template : ""
    const local = localNames(saved?.local)
    const known = kinds({template, local})
    const items = chosen.filter((id, index) => known.includes(id) && chosen.indexOf(id) === index)
    const excluded = Array.isArray(saved?.excluded) ? saved.excluded : []
    return {
        automatic: saved?.automatic !== false,
        hold: saved?.hold !== false,
        items: items.length ? items : defaults.slice(),
        engine: Object.keys(engines).includes(saved?.engine) ? saved.engine : "Google",
        excluded: excluded.filter(id => typeof id === "string" && id.trim()).map(id => id.trim()),
        template, local
    }
}

// Forget removed buttons on disk too. Registering a name again must require
// another explicit check, even when the saved order contained stale IDs.
function patch(saved, changes) {
    const next = Object.assign({}, saved, changes)
    if (!("items" in changes) && ("local" in changes || "template" in changes)) {
        const before = normalize(saved)
        next.items = before.items.slice()
        if (changes.template && !before.template) next.items.push("custom")
        next.items = normalize(next).items
    }
    return next
}

function blocked(options, app) {
    return !app || /(^|[. -])(keepassxc?|keepass|1password|bitwarden|proton[- ]?pass|seahorse|polkit)([. -]|$)/i.test(app)
        || options.excluded.some(id => id.toLowerCase() === app.toLowerCase())
}

function available(options, result, clipboard) {
    const text = result.text
    const web = text.length <= 2048
    return options.items.filter(id => {
        if (id === "paste") return clipboard && (result.editable || result.terminal)
        if (!text) return false
        switch (id) {
        case "cut": return result.editable
        case "link": case "mail": case "folder": return !!result[id]
        case "upper": return text !== text.toUpperCase()
        case "lower": return text !== text.toLowerCase()
        case "join": return /[\n\r]/.test(text.trim())
        case "search": case "translate": return web
        case "custom": return web && !!options.template
        default: return id === "copy" || options.local.includes(program(id))
        }
    })
}

function copied(id, text) {
    switch (id) {
    case "upper": return text.toUpperCase()
    case "lower": return text.toLowerCase()
    case "join": return text.split(/[\r\n]+/).map(line => line.trim()).filter(Boolean).join(" ")
    default: return text
    }
}

function url(id, options, result, language) {
    if (id === "link" || id === "mail") return result[id]
    const text = encodeURIComponent(result.text.trim())
    if (id === "search") return engines[options.engine] + text
    if (id === "custom") return options.template.split("{text}").join(text)
    if (id === "translate") {
        const target = language.startsWith("zh") ? language : language.split("-")[0]
        return "https://translate.google.com/?sl=auto&tl=" + encodeURIComponent(target) + "&text=" + text + "&op=translate"
    }
    return ""
}

function placement(x, y, below, width, height, screenWidth, screenHeight, gap) {
    const left = Math.max(0, Math.min(screenWidth - width, Math.round(x - width / 2)))
    const flip = y - gap - height < 0 || (below && y + height + gap <= screenHeight)
    const top = Math.max(0, Math.min(screenHeight - height, flip ? y + gap : y - gap - height))
    return {left, top, below: flip, tip: Math.max(12, Math.min(width - 12, x - left))}
}
