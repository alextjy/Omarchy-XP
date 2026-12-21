.pragma library

function subscriptions(spec) {
    if (spec?.template === "music") return ["media"]
    if (spec?.template === "metrics")
        return spec.items.some(row => row.source === "system.gpu") ? ["system", "gpu"] : ["system"]
    return spec?.sources ?? []
}

// Export only scalar readings. Viewer process tables, file paths, player controls
// and other session objects stay in the shell.
function values(names, board) {
    const data = {}
    for (const name of names) {
        if (name === "system" || name === "network" || name === "gpu") {
            const reading = board.preferences.resourceData
            if (name === "system" && Number.isFinite(reading.memory)) {
                data.system = {
                    cpu: reading.cpu, memory: reading.memory, memoryUsed: reading.memoryUsed,
                    memoryTotal: reading.memoryTotal, swap: reading.swap, temperature: reading.temperature,
                    disk: reading.disk, read: reading.read, write: reading.write
                }
            } else if (name === "network" && board.preferences.resourceAdapter) {
                data.network = {
                    adapter: board.preferences.resourceAdapter, upload: reading.upload,
                    download: reading.download, sent: reading.sent, received: reading.received
                }
            } else if (name === "gpu" && (Number.isFinite(reading.gpu) || Number.isFinite(reading.gpuTemperature))) {
                data.gpu = {gpu: reading.gpu, gpuTemperature: reading.gpuTemperature}
            }
        } else if (name === "battery") {
            const battery = board.battery
            if (battery?.ready && battery.isPresent) {
                data.battery = {
                    percentage: Math.round(battery.percentage * 100), onBattery: board.onBattery,
                    timeToEmpty: battery.timeToEmpty, timeToFull: battery.timeToFull
                }
            }
        } else if (name === "media") {
            const player = board.player
            if (player) {
                data.media = {
                    identity: player.identity.slice(0, 128), trackTitle: player.trackTitle.slice(0, 512),
                    trackArtist: player.trackArtist.slice(0, 512), isPlaying: player.isPlaying
                }
            }
        } else if (name === "updates") {
            const status = board.service.updateStatus
            if (status?.report?.checkedAt)
                data.updates = {count: status.count, checkedAt: status.report.checkedAt}
        }
    }
    return data
}

function merge(remote, names, enabled, values) {
    const sources = Object.assign({}, remote)
    for (const key of names) {
        if (!enabled) sources[key] = {disabled: true}
        else sources[key] = values[key] ? {value: values[key]} : {unavailable: true}
    }
    return sources
}
