.pragma library

var defaults = ["copy", "cut", "paste", "link", "mail", "folder", "search", "translate"]
var actions = defaults.concat(["upper", "lower", "join", "custom"])
var engines = {
    Google: "https://www.google.com/search?q=",
    Bing: "https://www.bing.com/search?q=",
    DuckDuckGo: "https://duckduckgo.com/?q=",
    Baidu: "https://www.baidu.com/s?wd="
}
var icons = {
    copy: "files/art/copy.png", cut: "files/art/cut.png", paste: "files/art/paste.png",
    link: "art/internet.png", folder: "art/folder.png", search: "art/search.png",
    custom: "art/shortcut.png", settings: "art/settings.png"
}
var glyphs = {mail: "@", translate: "文A", upper: "AA", lower: "aa", join: "↵"}

function label(id) {
    return ["copy", "cut", "paste"].includes(id) ? id : id === "settings" ? "clipTab" : "clip." + id
}

function validTemplate(url) {
    return typeof url === "string" && url.length <= 2048 && /^https:\/\/[\w.-]+(?::\d{1,5})?\/[^\s\\]*\{text\}[^\s\\]*$/i.test(url)
}

function normalize(saved) {
    const chosen = Array.isArray(saved?.items) ? saved.items : []
    const template = validTemplate(saved?.template) ? saved.template : ""
    const items = chosen.filter((id, index) => actions.includes(id) && chosen.indexOf(id) === index
        && (id !== "custom" || template))
    const excluded = Array.isArray(saved?.excluded) ? saved.excluded : []
    return {
        automatic: saved?.automatic !== false,
        hold: saved?.hold !== false,
        items: items.length ? items : defaults.slice(),
        engine: Object.keys(engines).includes(saved?.engine) ? saved.engine : "Google",
        excluded: excluded.filter(id => typeof id === "string" && id.trim()).map(id => id.trim()),
        template
    }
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
        default: return id === "copy"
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
