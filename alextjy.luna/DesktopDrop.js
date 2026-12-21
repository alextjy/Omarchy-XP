.pragma library
.import "DesktopLayout.js" as DesktopLayout

function preview(chosen, selection, target, rightButton, modifiers) {
    const drop = {destination: null, action: "moveHere"}
    if (!chosen.length || !chosen.every(item => !!item.path)) return drop
    if (target && !selection.includes(target.key)
        && ((target.path && target.art === "folder") || target.key === "trash"))
        drop.destination = target
    if (rightButton || drop.destination?.key === "trash") return drop
    const ctrl = modifiers & Qt.ControlModifier
    if ((modifiers & Qt.AltModifier) || (ctrl && (modifiers & Qt.ShiftModifier)))
        drop.action = "linkHere"
    else if (ctrl) drop.action = "copyHere"
    return drop
}

// A context menu can outlive the dragged items or their destination.
function resolve(request, action, layout, items, autoArrange, directory) {
    const {anchor, keys, destination, dx, dy, paths} = request
    const point = layout.positions[anchor]
    if (!point || !keys.every(key => layout.cells[key])) return null
    if (destination) {
        if (!layout.cells[destination.key]) return null
        if (destination.key !== "trash" && !items.some(item =>
            item.key === destination.key && item.path === destination.path && item.art === "folder")) return null
    }

    const x = point.x + dx
    const y = point.y + dy
    if (destination?.key === "trash") return {command: "delete"}
    if (!destination && action === "linkHere") return {shortcut: true, x, y}
    if (destination || action !== "moveHere") {
        const command = {copyHere: "duplicate", moveHere: "move", linkHere: "link"}[action]
        if (!command) return null
        return {command, args: [destination?.path ?? directory].concat(paths), x, y}
    }

    if (!autoArrange) {
        const positions = DesktopLayout.move(layout, keys, dx, dy)
        // The group moves as one. Returning to the same visible slot must
        // preserve both the sort mode and any saved larger-screen position.
        const before = layout.cells[anchor]
        const after = positions[anchor]
        if (layout.align ? before.column === after.column && before.row === after.row
                         : before.x === after.x && before.y === after.y) return null
        return {patch: {positions, sortMode: ""}}
    }
    const {column, row} = DesktopLayout.gridCell(layout, x, y)
    const order = DesktopLayout.reorder(items, keys, anchor, column * layout.rows + row)
    if (order.every((key, i) => items[i].key === key)) return null
    return {patch: {order, sortMode: ""}}
}
