.pragma library

var metrics = ["upload", "download", "cpu", "memory", "temperature", "swap",
               "read", "write", "disk", "gpu", "gpuTemperature"]
var intervals = [500, 1000, 2000, 5000]
var memoryModes = ["percent", "used", "available"]
var graphs = ["none", "bars", "plot"]
var historyLength = 60
var symbols = {
    upload: "↑", download: "↓", cpu: "CPU", temperature: "CPU",
    disk: "I/O", gpu: "GPU", gpuTemperature: "GPU"
}

function normalize(saved) {
    const value = saved ?? {}
    const order = Array.isArray(value.order) ? value.order.filter(id => metrics.includes(id)) : []
    const items = Array.isArray(value.items) ? value.items.filter(id => metrics.includes(id)) : []
    const app = value.app
    return {
        enabled: value.enabled !== false,
        order: Array.from(new Set(order.concat(metrics))),
        items: items.length ? Array.from(new Set(items)) : metrics.slice(0, 4),
        interval: intervals.includes(value.interval) ? value.interval : 1000,
        adapter: typeof value.adapter === "string" ? value.adapter : "",
        unit: value.unit === "bit" ? "bit" : "byte",
        memory: memoryModes.includes(value.memory) ? value.memory : "percent",
        horizontal: value.horizontal === true,
        graph: graphs.includes(value.graph) ? value.graph : "none",
        tooltip: value.tooltip !== false,
        app: typeof app === "string" && (["", "viewer", "btop"].includes(app)
            || /^app:[^/\x00-\x1f\x7f]{1,255}$/.test(app)) ? app : "viewer"
    }
}

function size(bytes, numbers, bits = false) {
    if (!Number.isFinite(bytes)) return "--"
    const base = bits ? 1000 : 1024
    let value = bits ? bytes * 8 : bytes
    const prefixes = ["", "K", "M", "G", "T", "P", "E"]
    let index = 0
    while (value >= base && index < prefixes.length - 1) {
        value /= base
        index++
    }
    // Round across precision boundaries without introducing a fifth character.
    const decimals = index === 0 || value >= 99.95 ? 0 : value >= 9.995 ? 1 : 2
    return numbers.formatNumber(value, decimals) + " " + prefixes[index] + (bits ? "b" : "B")
}

function percentage(id) {
    return ["cpu", "memory", "swap", "disk", "gpu", "battery", "user", "system", "pressure"].includes(id)
}

function graphValue(id, sample, memoryMode) {
    if (id === "memory" && memoryMode === "available" && Number.isFinite(sample.memory))
        return 100 - sample.memory
    return sample[id]
}

function series(id, history, adapter, memoryMode) {
    if (id === "upload" || id === "download") return history.map(sample => sample.links[adapter]?.[id])
    return history.map(sample => graphValue(id, sample, memoryMode))
}

// Only keep counters for charts. A process table can contain thousands of rows.
function record(history, reading, viewing) {
    const point = Object.assign({}, reading)
    delete point.details
    history.push(point)
    const cutoff = reading.time - (viewing ? 900000 : 60000)
    while (history.length > historyLength && history[0].time < cutoff) history.shift()
}

function format(id, data, options, numbers) {
    const value = data[id]
    if (!Number.isFinite(value)) return "--"
    if (id === "memory" && options.memory !== "percent")
        return size(options.memory === "used" ? data.memoryUsed : data.memoryTotal - data.memoryUsed, numbers)
    if (percentage(id)) return numbers.formatNumber(value) + "%"
    if (id === "temperature" || id === "gpuTemperature") return numbers.formatNumber(value) + " °C"
    if (id === "frequency") return numbers.formatNumber(value) + " MHz"
    if (id === "memoryUsed") return size(value, numbers)
    return size(value, numbers, options.unit === "bit" && (id === "upload" || id === "download")) + "/s"
}

function duration(seconds) {
    if (!Number.isFinite(seconds)) return "--"
    return [Math.floor(seconds / 3600), Math.floor(seconds / 60) % 60, Math.floor(seconds) % 60]
        .map(value => String(value).padStart(2, "0")).join(":")
}

function processId(row) {
    return row.members ? row.user + "/" + row.name : row.pid + ":" + row.start
}

function processRows(processes, query, grouped, column, descending) {
    const search = query.trim().toLowerCase()
    let rows = processes.filter(row => !search || String(row.pid).includes(search)
        || row.name.toLowerCase().includes(search) || row.user.toLowerCase().includes(search))
    if (grouped) {
        const groups = new Map()
        for (const row of rows) {
            const key = row.user + "/" + row.name
            let group = groups.get(key)
            if (!group) {
                group = {name: row.name, user: row.user, members: []}
                groups.set(key, group)
            }
            group.members.push(row)
            for (const field of ["threads", "cpu", "memory", "read", "write"]) {
                if (Number.isFinite(row[field])) group[field] = (group[field] ?? 0) + row[field]
            }
            group.count = group.members.length
        }
        rows = Array.from(groups.values())
        for (const row of rows) {
            if (row.cpu !== undefined) row.cpu = Math.round(row.cpu * 10) / 10
        }
    }
    rows.sort((a, b) => {
        const left = a[column]
        const right = b[column]
        if (left == null || right == null) {
            if (left != null) return -1
            if (right != null) return 1
        } else if (left !== right) {
            const diff = typeof left === "string" ? left.localeCompare(right) : left - right
            return descending ? -diff : diff
        }
        return grouped ? processId(a).localeCompare(processId(b)) : a.pid - b.pid
    })
    return rows
}

function label(id, options, strings) {
    if (id === "memory") return strings.t(options.memory === "available" ? "resource.free" : "resource.ram")
    return symbols[id] ?? strings.t("resource.short." + id)
}

// Use maximum formatted widths so sampling never moves the task buttons.
function columns(options, available, spacing, measure, strings) {
    const items = options.order.filter(id => options.items.includes(id)).map(id => {
        let sample = "100%"
        if (id === "temperature" || id === "gpuTemperature") sample = "100 °C"
        else if (id === "memory" && options.memory !== "percent") sample = "1024 MB"
        else if (!percentage(id)) sample = "1024 MB/s"
        const title = label(id, options, strings)
        const arrow = id === "upload" || id === "download"
        return {id, title, arrow, labelWidth: measure(title, arrow), valueWidth: measure(sample)}
    })
    function arrange(rows) {
        const result = []
        let remaining = available
        for (let i = 0; i < items.length; i += rows) {
            const cells = items.slice(i, i + rows)
            const width = Math.max(...cells.map(cell => cell.labelWidth + spacing + cell.valueWidth))
            if (rows === 2 && (cells.length === 1 || width > remaining)) {
                const first = cells[0]
                const stacked = Math.max(first.labelWidth, first.valueWidth)
                if (stacked <= remaining) result.push({cells: [first], stacked: true, width: stacked})
                break
            }
            if (width > remaining) break
            result.push({cells, stacked: false, width})
            remaining -= width + 2 * spacing
        }
        return result
    }
    if (options.horizontal) {
        const single = arrange(1)
        if (single.length === items.length) return single
    }
    return arrange(2)
}
