function powerDelivery(port) {
    return port.operation === "usb_power_delivery" || !!port.power?.protocol?.startsWith("PD")
}

function awaitingPower(port) {
    return port.kind === "USB-C" && port.role === "sink" && !powerDelivery(port)
}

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
    const negotiating = snapshot.ports.filter(port => awaitingPower(port)
        && !current.ports.some(old => old.id === port.id && old.role === "sink")).map(port => port.id)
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

function cableSpeeds(chip, speed) {
    if (!chip.speed) return ""
    if (chip.speed === 480) return "USB 2.0 (" + speed(480) + ")"
    if (chip.speed === 10000 && chip.usb4) {
        const usb4 = "USB4 " + speed(20000)
        return chip.usb3 === false ? usb4 : speed(10000) + " / " + usb4
    }
    return (chip.speed >= 40000 ? "USB4 " : "") + speed(chip.speed)
}

function describe(port, monitors, strings, numbers, negotiating) {
    const t = key => strings.t(key)
    const value = n => numbers.formatNumber(Math.round(n * 100) / 100)
    const speed = mb => mb >= 1000 ? value(mb / 1000) + " Gb/s" : value(mb) + " Mb/s"
    const join = parts => parts.filter(Boolean).join(" · ")
    const ids = device => join([device.vendor, device.vid && "VID " + device.vid, device.pid && "PID " + device.pid])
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
    if (port.kind === "USB-C" && /^port\d+$/.test(port.id)) {
        const side = ["left", "right", "front", "back"].includes(port.side) ? t("cable." + port.side) : ""
        heading = join(["USB-C", t("cablePort").arg(port.id.slice(4)), side])
    } else if (port.kind === "SD") {
        heading = t("cableSD")
    } else if (port.kind === "Mains") {
        heading = t("cableAC")
    } else if (port.kind === "Ethernet") {
        heading = join([t("cableEthernet"), port.interface])
        row("cableLink", [port.speed ? speed(port.speed) : t("cableConnected")])
    } else if (port.kind === "extcon") {
        heading = join([t("cableConnector"), port.id])
    } else if (!port.id.startsWith("card")) {
        heading = join([port.kind, port.id])
    }

    const chip = port.cable || {}
    if (port.kind === "USB-C") {
        const plug = {"type-a": "USB-A", "type-b": "USB-B", "type-c": "USB-C", captive: t("cableCaptive")}[chip.plug]
        const length = chip.metres === 8 ? t("cableLong")
            : chip.metres ? t("cableLength").arg(value(chip.metres)) : ""
        const kind = ["active", "passive", "vpd"].includes(chip.kind) ? t("cable." + chip.kind) : ""
        const rating = join([cableSpeeds(chip, speed), chip.volts && value(chip.volts) + " V",
            chip.amps && value(chip.amps) + " A", chip.watts && (chip.epr ? "EPR " : "") + value(chip.watts) + " W",
            chip.through === false && t("cableNoPower")])
        row("cableRating", [rating || t(Object.keys(chip).length ? "cablePartial" : "cableUnreadable")])
        row("cableChip", [kind, chip.optical && t("cableOptical"), plug, length, ids(chip),
            chip.revision && "PD " + chip.revision, join(chip.modes || [])])
    } else if (port.kind === "USB" && port.devices.length) {
        row("cableRating", [t("cableUnlinked")])
    }

    const peer = port.partner || {}
    const pd = powerDelivery(port)
    const peerTypes = {hub: "cableHub", peripheral: "cable.device", host: "cable.host", psd: "cableBank",
        ama: "cableAdapter", amc: "cableController", power_brick: "cableAC"}
    const accessory = {analog_audio: "cableAudio", debug: "cableDebug"}[peer.accessory]
    const peerType = peerTypes[peer.type]
    const supportedPD = peer.pd && !pd ? "USB PD" + (port.revision ? " " + port.revision : "") : ""
    row("cablePartner", [accessory && t(accessory), peerType && t(peerType), ids(peer), supportedPD])
    const modes = Object.keys(peer.modes || {})
    const active = modes.filter(mode => peer.modes[mode])
    const connectors = {"USB-HOST": "USB " + t("cable.host"), PD: "USB PD", DP: "DisplayPort",
        HEADPHONE: t("cableHeadphone"), MICROPHONE: t("cableMicrophone"),
        "LINE-IN": t("cableLineIn"), "LINE-OUT": t("cableLineOut")}
    const signals = (port.extcon || []).map(mode => connectors[mode] || mode)
    const power = port.power || {}
    const output = port.role === "source"
    let protocol = power.protocol === "C" ? "USB-C" : power.protocol
    if (pd) {
        protocol = power.protocol?.startsWith("PD") ? "USB " + power.protocol.replace(/_/g, " ") : "USB PD"
        if (port.revision && port.revision !== "0.0") protocol += " " + port.revision
        else if (port.systemRevision) protocol += " " + t("cableSystemRevision").arg(port.systemRevision)
    } else if (port.operation && port.operation !== "default") {
        protocol = join([protocol, port.operation])
    }
    const role = ["host", "device"].includes(port.data) ? t("cable." + port.data) : ""
    const usb = {usb2: "USB 2.0", usb3: "USB 3.x", usb4: "USB4"}
    row("cableMode", [usb[port.mode], role, protocol, power.name, join(active), join(signals)])
    const otherModes = (peer.usb || []).map(mode => usb[mode])
    row("cableAltModes", otherModes.concat(modes.filter(mode => !peer.modes[mode])))
    if (negotiating && awaitingPower(port)) {
        row("cableInput", [t("cablePending")])
    } else if (port.role || power.volts || power.amps || power.watts) {
        const watts = power.watts && (power.watts < 0.1 ? "<0.1" : value(power.watts)) + " W"
        const readings = [power.volts && value(power.volts) + " V", power.amps && value(power.amps) + " A", watts]
        if (power.amps && !power.volts && !watts) readings.push(t("cableNoVoltage"))
        const label = output ? "cableOutput" : power.contract ? "cableContract" : "cableInput"
        row(label, readings.some(Boolean) ? readings : [t("cableUnavailable")])
        row(output ? "cableOutputMax" : "cableChargerMax", [power.maxWatts && value(power.maxWatts) + " W",
            power.maxVolts && value(power.maxVolts) + " V", power.maxAmps && value(power.maxAmps) + " A"])
        if (!output && power.contract && chip.watts && power.maxWatts > chip.watts && Math.abs(power.watts - chip.watts) <= 2)
            warn(t("cablePowerLimit").arg(value(chip.watts)))
        else if (awaitingPower(port) && port.operation && !accessory)
            warn(t("cableSlowCharge"))
    }

    for (const tb of port.thunderbolt || []) {
        const rate = tb.rx && tb.tx === tb.rx ? value(tb.rx) + " Gb/s"
            : join([tb.rx && t("cableReceive").arg(speed(tb.rx * 1000)), tb.tx && t("cableSend").arg(speed(tb.tx * 1000))])
        const label = {usb4: "USB4", tbt: "Thunderbolt"}[tb.link] || "Thunderbolt / USB4"
        rows.push({label, text: join([rate || t("cableUnavailable"), tb.name])})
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
        const mb = device.upstream || device.speed
        row(device.hub ? "cableHub" : "cableDevice", [device.speed && speed(device.speed), device.name])
        if (device.upstream) row("cableUpstream", [speed(device.upstream)])
        for (const volume of device.volumes || [])
            row("cableVolume", [volume.name], volume.mount)
        if (port.sd?.rate) {
            row("cableCopy", [estimate(port.sd.rate * 0.9)])
        } else if (device.storage && mb) {
            row("cableCopy", [estimate(storageRate(mb))])
            if (mb < 1000) slowStorage = true
        }
    }
    if (slowStorage && !port.thunderbolt && !chip.modes?.length)
        warn(t(chip.speed === 480 ? "cableUSB2" : chip.speed > 1000 ? "cableCheckPlug" : "cableSlow"))
    if (!port.devices.length && !port.displays && !port.thunderbolt && !port.role && !port.extcon
            && !port.mode && !accessory && !active.length && port.kind === "USB-C")
        row("cableDevice", [t("cableNoDevice")])
    return {heading, rows}
}
