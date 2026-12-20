// Quickshell may keep the desktop entry from the login locale. Use the
// active shell language for Luna's own launcher, keeping its identity.
function displayName(app, strings) {
    return app?.id === "luna-files" && strings ? strings.t("computer") : app?.name
}

// Preserve the displayed order within each group. A name match should
// win over an incidental match in a launcher's desktop file or keywords.
function search(apps, text, strings) {
    const query = text.trim().toLowerCase()
    if (!query) return apps
    const terms = query.split(/\s+/)
    const prefix = []
    const names = []
    const related = []
    for (const app of apps) {
        const name = displayName(app, strings).toLowerCase()
        if (name.startsWith(query)) prefix.push(app)
        else if (terms.every(word => name.includes(word))) names.push(app)
        else {
            const termsForApp = [name, app.name, app.id, app.genericName, app.keywords?.join(" ")]
            if (app.id === "luna-files" && strings)
                termsForApp.push(strings.t("fileManager"), strings.englishStrings?.computer, strings.englishStrings?.fileManager)
            const details = termsForApp.join(" ").toLowerCase()
            if (terms.every(word => details.includes(word))) related.push(app)
        }
    }
    return prefix.concat(names, related)
}
