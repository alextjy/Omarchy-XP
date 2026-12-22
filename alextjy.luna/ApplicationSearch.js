// Quickshell may keep the desktop entry from the login locale. Use the
// active shell language for Luna's own launcher, keeping its identity.
function displayName(app, strings) {
    return app?.id === "luna-files" && strings ? strings.t("computer") : app?.name
}

// Resolve desktop entry properties and translations once per registry or
// language change, outside the per-keystroke search.
function buildIndex(apps, strings) {
    return apps.map(app => {
        const label = displayName(app, strings)
        const name = label.toLowerCase()
        const fields = [name, app.name, app.id, app.genericName, app.keywords?.join(" ")]
        if (app.id === "luna-files" && strings)
            fields.push(strings.t("fileManager"), strings.englishStrings?.computer, strings.englishStrings?.fileManager)
        return {app, label, name, details: fields.join(" ").toLowerCase()}
    })
}

// Preserve the displayed order within each group. A name match should
// win over an incidental match in a launcher's desktop file or keywords.
function search(index, text) {
    const query = text.trim().toLowerCase()
    if (!query) return index.map(entry => entry.app)
    const terms = query.split(/\s+/)
    function matches(field) {
        for (const word of terms)
            if (!field.includes(word)) return false
        return true
    }
    const prefix = []
    const names = []
    const related = []
    for (const entry of index) {
        if (entry.name.startsWith(query)) prefix.push(entry.app)
        else if (matches(entry.name)) names.push(entry.app)
        else if (matches(entry.details)) related.push(entry.app)
    }
    return prefix.concat(names, related)
}
