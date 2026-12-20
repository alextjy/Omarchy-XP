.pragma library
.import "DesktopLayout.js" as DesktopLayout

var filePrefix = "luna:file:"

function icons(shortcuts, files, directory, trashFull, strings, preferences, lookup) {
    const pins = shortcuts.filter(id => !id.startsWith(filePrefix)).map(id => lookup(id))
        .filter(entry => entry && entry.id !== "luna-files")
        .map(entry => ({key: "app:" + entry.id, name: entry.name || entry.id, entry}))
    const bin = {key: "trash", name: strings.t("trash"), art: trashFull ? "full" : "trash", system: "trash:///"}
    const items = [
        {key: "computer", name: strings.t("computer"), art: "computer", system: "computer:///"},
        {key: "network", name: strings.t("networkPlaces"), art: "network-places", system: "network:///"},
        {key: "broadband", name: strings.t("broadband"), art: "broadband", system: "broadband:///"},
        bin
    ]
    if (shortcuts.includes("luna:trash"))
        items.push(Object.assign({}, bin, {name: strings.t("trashShortcut"), key: "app:luna:trash", alias: "luna:trash"}))
    for (const alias of shortcuts) {
        if (!alias.startsWith(filePrefix)) continue
        const name = alias.slice(filePrefix.length)
        if (!name || name === "." || name === ".." || name.includes("/")) continue
        const source = files.find(item => item.name === name)
        items.push({key: "app:" + alias, alias, name: strings.t("shortcutTo").arg(name),
            art: source?.art ?? "file", link: directory + "/" + name, type: "lnk"})
    }
    items.push(...pins, ...files)
    if (preferences.sortMode)
        return items.sort((a, b) => DesktopLayout.compare(a, b, preferences.sortMode, preferences.descending))
    if (!preferences.order.length) return items
    const remaining = new Map(items.map(item => [item.key, item]))
    const ordered = []
    for (const key of preferences.order) {
        if (!remaining.has(key)) continue
        ordered.push(remaining.get(key))
        remaining.delete(key)
    }
    return ordered.concat(Array.from(remaining.values()))
}

// Keep the old index and cell together so undo can restore both layouts.
function edit(shortcuts, additions, removals, storedCells) {
    const fresh = additions.filter(id => id !== "luna-files" && !shortcuts.includes(id))
    const deleted = []
    const retained = shortcuts.filter((id, index) => {
        if (!removals.includes(id)) return true
        deleted.push({id, index, position: storedCells["app:" + id]})
        return false
    })
    if (!fresh.length && !deleted.length) return null
    return {ids: retained.concat(fresh), deleted, keys: fresh.map(id => "app:" + id)}
}

function restore(shortcuts, removed, savedPositions) {
    const restored = shortcuts.slice()
    const positions = Object.assign({}, savedPositions)
    const keys = []
    for (const item of removed) {
        if (restored.includes(item.id)) continue
        restored.splice(item.index, 0, item.id)
        const key = "app:" + item.id
        keys.push(key)
        if (item.position) positions[key] = item.position
    }
    return {restored, positions, keys}
}
