// Compare against the previous scan before the popup replaces its port list.
function popupChange(current, snapshot) {
    const ids = snapshot.ports.map(port => port.id)
    const retained = current.selection.filter(id => ids.includes(id))
    const added = snapshot.added
    if (!added.length) {
        // A manual request can arrive before the first scan finishes.
        const reveal = !current.ready && (current.resident || current.showEmpty) && ids.length > 0
        return {reveal, selection: reveal ? ids : retained, negotiating: []}
    }

    // A charger may advertise 5 V until PD negotiation finishes. Plugging
    // a device into an existing dock should not restart that countdown.
    const negotiating = snapshot.ports.filter(port => port.kind === "USB-C" && port.role === "sink"
        && !current.ports.some(old => old.id === port.id && old.role === "sink")
        && (!port.power?.watts || port.operation !== "usb_power_delivery")).map(port => port.id)
    const rest = current.resident ? ids : retained
    const selection = current.ready ? added.concat(rest.filter(id => !added.includes(id))) : ids
    return {reveal: true, selection, negotiating}
}

// Estimate transfer times using CablePeek's throughput assumptions (see CablePeek.LICENSE).
function storageRate(mbps) {
    if (mbps >= 20000) return 2000
    if (mbps >= 10000) return 1000
    if (mbps >= 5000) return 430
    if (mbps >= 400) return 40
    return mbps / 8 * 0.7
}

function describe(port, monitors, strings, numbers, negotiating) {
    const t = key => strings.t(key)
    const value = n => numbers.formatNumber(Math.round(n * 100) / 100)
    const speed = mb => mb >= 1000 ? value(mb / 1000) + " Gb/s" : value(mb) + " Mb/s"
    const join = parts => parts.filter(Boolean).join(" · ")
    const rows = []
    function row(label, parts, mount = "") {
        const text = join(parts)
        if (text) rows.push({label: t(label), text, mount})
    }
    function warn(text) {
        rows.push({text, warning: true})
    }
    function estimate(rate) {
        const seconds = 100000 / rate
        if (seconds < 90) return t("cableSeconds").arg(value(Math.floor(seconds)))
        if (seconds < 5400) return t("cableMinutes").arg(value(Math.round(seconds / 60)))
        return t("cableHours").arg(numbers.formatNumber(seconds / 3600, 1))
    }

    let heading = port.kind
    if (port.kind === "USB-C") {
        const side = ["left", "right", "front", "back"].includes(port.side) ? t("cable." + port.side) : ""
        heading = join(["USB-C", t("cablePort").arg(port.id.slice(4)), side])
    } else if (port.kind === "SD") {
        heading = t("cableSD")
    } else if (port.kind === "Mains") {
        heading = t("cableAC")
    } else if (!port.id.startsWith("card")) {
        heading = join([port.kind, port.id])
    }

    const chip = port.cable || {}
    if (port.kind === "USB-C") {
        const plug = {"type-a": "USB-A", "type-b": "USB-B", "type-c": "USB-C"}[chip.plug]
        const length = chip.metres === 8 ? t("cableLong")
            : chip.metres ? t("cableLength").arg(value(chip.metres)) : ""
        const rating = chip.usb4 ? "10 Gb/s (USB4 20 Gb/s)" : chip.speed ? speed(chip.speed) : ""
        row("cableRating", [rating, chip.volts && value(chip.volts) + " V",
            chip.amps && value(chip.amps) + " A", chip.watts && value(chip.watts) + " W"])
        row("cableChip", [["active", "passive"].includes(chip.kind) ? t("cable." + chip.kind) : t("cableUnreadable"),
            plug, length, chip.vid && "VID " + chip.vid])
    }

    const power = port.power || {}
    const output = port.role === "source"
    const pd = port.operation === "usb_power_delivery" || power.protocol?.startsWith("PD")
    let protocol = power.protocol === "C" ? "USB-C" : power.protocol
    if (pd) {
        protocol = power.protocol?.startsWith("PD") ? "USB " + power.protocol.replace(/_/g, " ") : "USB PD"
        if (port.revision && port.revision !== "0.0") protocol += " " + port.revision
    } else if (port.operation && port.operation !== "default") {
        protocol = join([protocol, port.operation])
    }
    const role = ["host", "device"].includes(port.data) ? t("cable." + port.data) : ""
    const mode = {usb2: "USB 2.0", usb3: "USB 3.x", usb4: "USB4"}[port.mode]
    row("cableMode", [mode, role, protocol, power.name])
    if (negotiating && port.role === "sink" && (!pd || !power.watts)) {
        row("cableInput", [t("cablePending")])
    } else if (port.role || power.volts || power.watts) {
        const watts = power.watts && (power.watts < 0.1 ? "<0.1" : value(power.watts)) + " W"
        const readings = [power.volts && value(power.volts) + " V", power.amps && value(power.amps) + " A", watts]
        const label = output ? "cableOutput" : power.contract ? "cableContract" : "cableInput"
        row(label, readings.some(Boolean) ? readings : [t("cableUnavailable")])
        row(output ? "cableOutputMax" : "cableChargerMax", [power.maxWatts && value(power.maxWatts) + " W",
            power.maxVolts && value(power.maxVolts) + " V", power.maxAmps && value(power.maxAmps) + " A"])
        if (!output && chip.watts && power.maxWatts > chip.watts && Math.abs(power.watts - chip.watts) <= 2)
            warn(t("cablePowerLimit").arg(value(chip.watts)))
        else if (!output && !pd && (power.protocol || port.operation) && port.kind === "USB-C")
            warn(t("cableSlowCharge"))
    }

    for (const tb of port.thunderbolt || []) {
        const rate = tb.rx && tb.tx === tb.rx ? value(tb.rx) + " Gb/s"
            : join([tb.rx && t("cableReceive").arg(speed(tb.rx * 1000)), tb.tx && t("cableSend").arg(speed(tb.tx * 1000))])
        row(tb.link === "usb4" ? "USB4" : "Thunderbolt", [rate || t("cableUnavailable"), tb.name])
    }
    for (const outputName of port.displays || []) {
        const display = monitors.find(m => m?.name === outputName && m.width && m.height)
        const size = display ? display.width + "x" + display.height : ""
        const dimensions = display ? value(display.width) + " × " + value(display.height) : ""
        const hz = Math.round(display?.refreshRate || 0)
        const model = display?.model || (heading !== outputName ? outputName : "")
        row("cableDisplay", [model || (!size && t("cableUnavailable")),
            dimensions, hz && t("unit.hertz").arg(value(hz))])
        let best = hz
        for (const mode of display?.availableModes || []) {
            if (!mode.startsWith(size + "@")) continue
            const rate = parseFloat(mode.slice(size.length + 1))
            if (rate > best) best = Math.round(rate)
        }
        if (hz && best > hz + 1) warn(t("cableRefresh").arg(value(best)))
    }

    if (port.sd)
        row("cableBus", [port.sd.mode, port.sd.rate ? value(port.sd.rate) + " MB/s" : t("cableUnavailable")])
    let slowStorage = false
    for (const device of port.devices) {
        const mb = device.speed
        row(device.hub ? "cableHub" : "cableDevice", [mb && speed(mb), device.name])
        for (const volume of device.volumes || [])
            row("cableVolume", [volume.name], volume.mount)
        if (port.sd?.rate) {
            row("cableCopy", [estimate(port.sd.rate * 0.9)])
        } else if (device.storage && mb) {
            row("cableCopy", [estimate(storageRate(mb))])
            if (mb < 1000) slowStorage = true
        }
    }
    if (slowStorage)
        warn(t(chip.speed === 480 ? "cableUSB2" : chip.speed > 1000 ? "cableCheckPlug" : "cableSlow"))
    if (!port.devices.length && !port.displays && !port.thunderbolt && !port.role)
        row("cableDevice", [t("cableNoDevice")])
    return {heading, rows}
}
