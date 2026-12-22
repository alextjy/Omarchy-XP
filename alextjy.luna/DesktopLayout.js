function clamp(value, max) {
    return Math.max(0, Math.min(value, max))
}

function gridAxis(length, preferred, minimum, requested) {
    const limit = Math.max(1, Math.floor(length / minimum))
    const automatic = Math.max(1, Math.floor(length / preferred))
    const count = requested ? Math.min(requested, limit) : automatic
    return {limit, count, automatic, step: requested ? Math.max(minimum, Math.floor(length / count)) : preferred}
}

function gridCell(layout, x, y) {
    return {
        column: clamp(Math.round(x / layout.cellWidth), layout.columns - 1),
        row: clamp(Math.round(y / layout.cellHeight), layout.rows - 1)
    }
}

// A long selected name can use empty space beside its cell. Keep the
// label clear of neighbouring icons, including on a scrolled desktop.
function captionArea(layout, key, scrollX, viewportWidth, preferredWidth) {
    const point = layout.positions[key]
    const cell = layout.cellWidth
    let left = Math.min(point.x, scrollX)
    let right = Math.max(point.x + cell, scrollX + viewportWidth)
    for (const other of Object.values(layout.positions)) {
        if (Math.abs(point.y - other.y) >= layout.cellHeight) continue
        if (other.x < point.x) left = Math.max(left, Math.min(point.x, other.x + cell))
        if (other.x > point.x) right = Math.min(right, Math.max(point.x + cell, other.x))
    }
    const width = Math.min(Math.max(cell, preferredWidth), right - left)
    const x = Math.max(left, Math.min(point.x + Math.floor((cell - width) / 2), right - width))
    let bottom = layout.height
    for (const other of Object.values(layout.positions)) {
        if (other.y > point.y && other.x < x + width && other.x + cell > x)
            bottom = Math.min(bottom, other.y)
    }
    return {x: x - point.x, width, height: bottom - point.y}
}

// Desktop items have positions independent of their order. Reserve the
// existing positions before assigning gaps to arrivals or displaced items.
function place(items, saved, width, height, cellWidth, cellHeight, align = true, firstRun = false,
               visibleColumns = Math.max(1, Math.floor(width / cellWidth)), rows = Math.max(1, Math.floor(height / cellHeight))) {
    const columns = Math.max(visibleColumns, Math.ceil(items.length / rows))
    const layout = {
        rows, columns, cellWidth, cellHeight, align: !saved || align,
        width: Math.max(width, columns * cellWidth), height,
        positions: {}, cells: {}, storedCells: {}
    }
    const occupied = new Set()
    const pending = []
    const displaced = []
    function reserve(key, column, row) {
        const slot = column * rows + row
        if (occupied.has(slot)) return false
        occupied.add(slot)
        layout.positions[key] = {x: column * cellWidth, y: row * cellHeight}
        return true
    }

    if (firstRun && saved && visibleColumns * rows > 1 && items.some(item => item.key === "trash"))
        reserve("trash", visibleColumns - 1, rows - 1)
    for (const {key} of items) {
        if (layout.positions[key]) continue
        const point = saved?.[key]
        if (Number.isInteger(point?.column) && Number.isInteger(point.row)) {
            const {column, row} = point
            if (layout.align && column >= 0 && row >= 0 && (column >= columns || row >= rows))
                layout.storedCells[key] = point
            if (column < 0 || column >= columns || row < 0 || row >= rows || !reserve(key, column, row))
                displaced.push({key, column: clamp(column, columns - 1), row: clamp(row, rows - 1)})
        } else pending.push(key)
    }
    // Older versions used a linear index or pixel coordinates. Pixel mode
    // allows overlapping icons, including two in the same grid square.
    for (const key of pending) {
        const point = saved?.[key]
        if (Number.isInteger(point) && point >= 0 && point < columns * rows) {
            reserve(key, Math.floor(point / rows), point % rows)
        } else if (Number.isFinite(point?.x) && Number.isFinite(point.y)) {
            const x = clamp(Math.round(point.x), layout.width - cellWidth)
            const y = clamp(Math.round(point.y), height - cellHeight)
            const {column, row} = gridCell(layout, x, y)
            if (!layout.align && point.x >= 0 && point.y >= 0 &&
                    (point.x > layout.width - cellWidth || point.y > height - cellHeight)) {
                layout.storedCells[key] = point
                displaced.push({key, column, row})
            } else if (!layout.align) {
                layout.positions[key] = {x, y}
                occupied.add(column * rows + row)
            } else if (!reserve(key, column, row)) {
                displaced.push({key, column, row})
            }
        }
    }
    for (const {key, column, row} of displaced) {
        const slot = closestSlot(layout, occupied, column, row)
        reserve(key, Math.floor(slot / rows), slot % rows)
    }
    let slot = 0
    for (const {key} of items) {
        if (!layout.positions[key]) {
            while (occupied.has(slot)) slot++
            reserve(key, Math.floor(slot / rows), slot % rows)
        }
        const point = layout.positions[key]
        layout.cells[key] = layout.align ? {column: point.x / cellWidth, row: point.y / cellHeight} : point
        // A smaller screen may temporarily displace existing icons. Save
        // new arrivals without replacing the user's larger desktop layout.
        if (!layout.storedCells[key]) layout.storedCells[key] = layout.cells[key]
    }
    return layout
}

function closestSlot(layout, occupied, column, row) {
    let best = -1
    let distance = Infinity
    for (let slot = 0; slot < layout.columns * layout.rows; slot++) {
        if (occupied.has(slot)) continue
        const score = (Math.floor(slot / layout.rows) - column) ** 2 + (slot % layout.rows - row) ** 2
        if (score >= distance) continue
        best = slot
        distance = score
        if (!score) break
    }
    return best
}

// Keep the offset from the original press, even when dragging a label.
// Resolve collisions once on release, moving the selection as one shape.
function move(layout, keys, dx, dy, sources = keys) {
    const moved = Object.assign({}, layout.storedCells)
    const group = sources.map(key => layout.cells[key])
    if (!group.length || group.some(cell => !cell)) return moved
    if (layout.align) {
        const shift = translation(layout, keys, group, dx / layout.cellWidth, dy / layout.cellHeight, sources === keys)
        // A crowded desktop may only have room for separate copies.
        if (!shift) return insert(layout, keys, layout.positions[sources[0]].x + dx, layout.positions[sources[0]].y + dy)
        group.forEach((cell, index) => {
            moved[keys[index]] = {column: cell.column + shift.x, row: cell.row + shift.y}
        })
    } else {
        for (const point of group) {
            dx = clamp(point.x + dx, layout.width - layout.cellWidth) - point.x
            dy = clamp(point.y + dy, layout.height - layout.cellHeight) - point.y
        }
        group.forEach((point, index) => {
            moved[keys[index]] = {x: point.x + dx, y: point.y + dy}
        })
    }
    return moved
}

function translation(layout, keys, group, dx, dy, canStay) {
    const moving = new Set(keys)
    const occupied = new Set()
    for (const key in layout.cells) {
        if (moving.has(key)) continue
        const cell = layout.cells[key]
        occupied.add(cell.column * layout.rows + cell.row)
    }
    const origin = group[0]
    let best = canStay ? {x: 0, y: 0} : null
    let distance = canStay ? dx * dx + dy * dy : Infinity
    for (let col = 0; col < layout.columns; col++) {
        const x = col - origin.column
        if ((x - dx) ** 2 >= distance) continue
        for (let row = 0; row < layout.rows; row++) {
            const y = row - origin.row
            const score = (x - dx) ** 2 + (y - dy) ** 2
            if (score >= distance) continue
            const fits = group.every(cell => {
                const c = cell.column + x
                const r = cell.row + y
                return c >= 0 && c < layout.columns && r >= 0 && r < layout.rows
                    && !occupied.has(c * layout.rows + r)
            })
            if (!fits) continue
            best = {x, y}
            distance = score
            if (!score) return best
        }
    }
    return best
}

// Imported files have no previous relative positions. Place the first
// under the pointer and fill the closest available slots around it.
function insert(layout, keys, x, y) {
    const moved = Object.assign({}, layout.storedCells)
    const occupied = new Set()
    for (const key of keys) delete moved[key]
    for (const key in moved) {
        const point = layout.positions[key]
        const cell = gridCell(layout, point.x, point.y)
        occupied.add(cell.column * layout.rows + cell.row)
    }
    // Fit the drop origin before offsetting neighbours so the edge
    // doesn't compress several imported icons into the same space.
    x = clamp(x, layout.width - layout.cellWidth)
    y = clamp(y, layout.height - layout.cellHeight)
    const {column, row} = gridCell(layout, x, y)
    for (const key of keys) {
        const slot = closestSlot(layout, occupied, column, row)
        occupied.add(slot)
        const c = Math.floor(slot / layout.rows)
        const r = slot % layout.rows
        moved[key] = layout.align ? {column: c, row: r} : {
            x: clamp(x + (c - column) * layout.cellWidth, layout.width - layout.cellWidth),
            y: clamp(y + (r - row) * layout.cellHeight, layout.height - layout.cellHeight)
        }
    }
    return moved
}

function reorder(items, selection, anchor, index) {
    const keys = items.map(item => item.key)
    if (keys.indexOf(anchor) === index) return keys
    const selected = new Set(selection)
    const moving = keys.filter(key => selected.has(key))
    const rest = keys.filter(key => !selected.has(key))
    const start = Math.max(0, index - moving.indexOf(anchor))
    rest.splice(start, 0, ...moving)
    return rest
}

// Explorer compares digit runs by value, so File 2 precedes File 10.
function compareNames(left, right) {
    const a = left.toLowerCase().match(/\d+|\D+/g) ?? []
    const b = right.toLowerCase().match(/\d+|\D+/g) ?? []
    for (let i = 0; i < Math.min(a.length, b.length); i++) {
        if (a[i] === b[i]) continue
        if (/^\d/.test(a[i]) && /^\d/.test(b[i])) {
            const x = a[i].replace(/^0+/, "")
            const y = b[i].replace(/^0+/, "")
            if (x === y) continue
            return x.length - y.length || x.localeCompare(y)
        }
        const result = a[i].localeCompare(b[i])
        if (result) return result
    }
    return a.length - b.length
}

function compare(a, b, mode, descending) {
    if (!!a.system !== !!b.system) return a.system ? -1 : 1
    if ((a.art === "folder") !== (b.art === "folder")) return a.art === "folder" ? -1 : 1
    let result = 0
    if (mode === "sortSize") result = (a.size ?? 0) - (b.size ?? 0)
    if (mode === "sortModified") result = (b.modified ?? 0) - (a.modified ?? 0)
    if (mode === "sortType") result = (a.type ?? "lnk").localeCompare(b.type ?? "lnk")
    result = result || compareNames(a.name, b.name)
    return descending ? -result : result
}
