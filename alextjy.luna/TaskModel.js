// The taskbar puts windows without a numbered workspace in a final "·" group.
function numbered(id) {
    return id > 0 && id < Number.MAX_SAFE_INTEGER
}

function addressOf(client) {
    const address = String(client?.address || "").replace(/^0x/, "")
    return /^[a-f0-9]+$/i.test(address) ? address : ""
}

function restoreTags(client) {
    return client.lastIpcObject?.tags?.filter(tag => /^omarchy-minimized-from-\d+$/.test(tag)) ?? []
}

function offscreen(task) {
    if (task?.minimized) return true
    const client = task?.client
    const monitor = client?.monitor
    if (monitor?.lastIpcObject?.dpmsStatus === false) return true
    // Special workspaces can overlay the active numbered workspace.
    const active = monitor?.activeWorkspace?.id
    const workspace = client?.workspace?.id
    return numbered(active) && numbered(workspace) && workspace !== active && !client.lastIpcObject?.pinned
}

function ordered(windows, clients) {
    const byWindow = new Map()
    for (const client of clients) {
        const window = client.wayland
        if (window && !byWindow.has(window)) byWindow.set(window, client)
    }

    const tasks = []
    for (const window of windows) {
        const client = byWindow.get(window)
        const minimized = client?.workspace?.name === "special:minimized"
        if (window.parent && !minimized) continue

        let workspace = client?.workspace?.id
        if (minimized) {
            const tag = restoreTags(client)[0]
            if (tag) workspace = Number(tag.split("-").pop())
        }
        tasks.push({
            key: client?.address || window, window, client, minimized,
            workspace: workspace > 0 ? workspace : Number.MAX_SAFE_INTEGER
        })
    }
    // The compositor can enumerate the same windows in a different order after a refresh.
    return tasks.sort((a, b) => {
        if (a.workspace !== b.workspace) return a.workspace - b.workspace
        // A pending address must not compare equal to every known address.
        if (typeof a.key !== "string") return typeof b.key === "string" ? 1 : 0
        if (typeof b.key !== "string") return -1
        return a.key.localeCompare(b.key)
    })
}

function spaces(workspaces, tasks) {
    const byId = new Map()
    for (const workspace of workspaces) {
        if (workspace.name === "special" || workspace.name.startsWith("special:")) continue
        byId.set(workspace.id, {id: workspace.id, workspace, tasks: []})
    }
    // A minimized task can outlive its workspace. Keep the original destination
    // available in the overview even after the compositor removes it.
    for (const task of tasks) {
        const id = task.minimized ? task.workspace : task.client?.workspace?.id
        if (numbered(id) && !byId.has(id)) byId.set(id, {id, tasks: []})
        byId.get(id)?.tasks.push(task)
    }
    return Array.from(byId.values()).sort((a, b) => a.id - b.id)
}

function windowIndex(tasks, selectedKey) {
    const selected = tasks.findIndex(task => task.key === selectedKey)
    if (selected >= 0) return selected
    const focused = tasks.findIndex(task => task.window?.activated)
    if (focused >= 0) return focused
    let best = -1
    let bestRank = Infinity
    for (let i = 0; i < tasks.length; ++i) {
        if (tasks[i].minimized) continue
        const rank = tasks[i].client?.lastIpcObject?.focusHistoryID ?? Infinity
        if (best < 0 || rank < bestRank) {
            best = i
            bestRank = rank
        }
    }
    return best < 0 && tasks.length ? 0 : best
}

// workspaces.lua expects occupied IDs in drag order, including both endpoints.
function reorderSpan(groups, from, to) {
    if (from === to || !numbered(from) || !numbered(to)) return []
    const first = groups.findIndex(group => group.id === from)
    const last = groups.findIndex(group => group.id === to)
    if (first < 0 || last < 0) return []
    const ids = groups.slice(Math.min(first, last), Math.max(first, last) + 1).map(group => group.id)
    if (!ids.every(id => Number.isSafeInteger(id) && numbered(id))) return []
    return first > last ? ids.reverse() : ids
}
