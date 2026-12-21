// Coordinates in the registry are logical (unscaled) units. A temporarily
// disconnected screen must not change either the saved output or the position.
function output(item, screens, screen, primary) {
    return item.screen === "primary" || !screens.includes(item.screen) ? primary : item.screen === screen
}

function clamp(value, limit) {
    return Math.max(0, Math.min(value, limit))
}

function constrained(x, y, width, height, bounds, step) {
    const align = value => Math.round(value / step) * step
    return {x: clamp(align(x), bounds.width - width), y: clamp(align(y), bounds.height - height), width, height}
}

function overlaps(a, b, gap) {
    return a.x < b.x + b.width + gap && a.x + a.width + gap > b.x
        && a.y < b.y + b.height + gap && a.y + a.height + gap > b.y
}

function available(point, bounds, occupied, step) {
    const gap = 8
    if (!occupied.some(other => overlaps(point, other, gap))) return point
    // Try edges of occupied rectangles in increasing distance from the requested position.
    const xs = new Set([point.x, 0, bounds.width - point.width])
    const ys = new Set([point.y, 0, bounds.height - point.height])
    for (const rect of occupied) {
        xs.add(Math.ceil((rect.x + rect.width + gap) / step) * step)
        xs.add(Math.floor((rect.x - point.width - gap) / step) * step)
        ys.add(Math.ceil((rect.y + rect.height + gap) / step) * step)
        ys.add(Math.floor((rect.y - point.height - gap) / step) * step)
    }
    let best = point
    let distance = Infinity
    for (const x of xs) {
        if (x < 0 || x + point.width > bounds.width) continue
        for (const y of ys) {
            if (y < 0 || y + point.height > bounds.height) continue
            const score = (x - point.x) ** 2 + (y - point.y) ** 2
            if (score >= distance) continue
            const candidate = {x, y, width: point.width, height: point.height}
            if (!occupied.some(other => overlaps(candidate, other, gap))) {
                distance = score
                best = candidate
            }
        }
    }
    return best
}

function arrange(items, bounds, icons, scale, step) {
    const occupied = icons.slice()
    const result = Object.create(null)
    // Explicit placements reserve their area before automatically anchored arrivals.
    const ordered = items.filter(item => item.position).concat(items.filter(item => !item.position))
    for (const item of ordered) {
        const width = Math.min(bounds.width, Math.round(item.size[0] * scale))
        const height = Math.min(bounds.height, Math.round(item.size[1] * scale))
        const margin = 2 * Math.round(8 * scale)
        let x = item.anchor.endsWith("right") ? bounds.width - width - margin : margin
        let y = item.anchor.startsWith("bottom") ? bounds.height - height - margin : margin
        if (item.anchor === "center") {
            x = (bounds.width - width) / 2
            y = (bounds.height - height) / 2
        }
        if (item.position) {
            x = item.position[0] * scale
            y = item.position[1] * scale
        }
        const point = constrained(x, y, width, height, bounds, step)
        const rect = available(point, bounds, occupied, step)
        result[item.key] = rect
        occupied.push(rect)
    }
    return result
}
