import QtTest
import "../CableInfo.js" as CableInfo

TestCase {
    name: "CableInfo"
    readonly property var numbers: ({formatNumber: (number, places) => places ? number.toFixed(places) : String(number)})
    readonly property var strings: ({
        t: key => ["cablePort", "cableLength", "cablePowerLimit", "cableMinutes", "cableReceive", "cableSend",
            "cableSystemRevision"]
            .includes(key) ? key + " %1" : key
    })

    function describe(data, pending = false) {
        const port = Object.assign({id: "port0", kind: "USB-C", devices: []}, data)
        const details = CableInfo.describe(port, [], strings, numbers, pending)
        const rows = {}
        for (const row of details.rows)
            rows[row.label || "warning"] = row.text
        return rows
    }

    function test_unmarked_charger_and_partial_reading() {
        const data = {role: "sink", operation: "usb_power_delivery", revision: "3.0",
            power: {contract: true, protocol: "PD", amps: 5, maxWatts: 140}}
        const rows = describe(data, true)
        compare(rows.cableRating, "cableUnreadable")
        compare(rows.cableMode, "USB PD 3.0")
        compare(rows.cableContract, "5 A · cableNoVoltage")
        compare(rows.cableChargerMax, "140 W")
        verify(!rows.warning)
        data.revision = ""
        data.systemRevision = "3.0"
        compare(describe(data).cableMode, "USB PD cableSystemRevision 3.0")
        data.cable = {kind: "passive", plug: "type-c"}
        compare(describe(data).cableRating, "cablePartial")
        compare(describe({role: "sink", operation: "default"}, true).cableInput, "cablePending")
    }

    function test_cable_and_partner_modes() {
        const cable = {kind: "active", usb4: true, usb3: false, speed: 10000, through: false,
            optical: true, vid: "1234", pid: "5678", modes: ["Thunderbolt"]}
        const peer = {type: "hub", vid: "FFFF", usb: ["usb4"], modes: {DisplayPort: true, Thunderbolt: false}}
        const rows = describe({cable, partner: peer, mode: "usb3", data: "host"})
        compare(rows.cableRating, "USB4 20 Gb/s · cableNoPower")
        compare(rows.cableChip, "cable.active · cableOptical · VID 1234 · PID 5678 · Thunderbolt")
        compare(rows.cablePartner, "cableHub · VID FFFF")
        compare(rows.cableMode, "USB 3.x · cable.host · DisplayPort")
        compare(rows.cableAltModes, "USB4 · Thunderbolt")
        compare(describe({cable: {speed: 80000, volts: 50, amps: 5, watts: 240, epr: true}}).cableRating,
            "USB4 80 Gb/s · 50 V · 5 A · EPR 240 W")
    }

    function test_link_and_estimate_use_different_speeds() {
        const rows = describe({id: "2-3", kind: "USB",
            devices: [{speed: 10000, upstream: 480, name: "SSD", storage: true}]})
        compare(rows.cableRating, "cableUnlinked")
        compare(rows.cableDevice, "10 Gb/s · SSD")
        compare(rows.cableUpstream, "480 Mb/s")
        compare(rows.cableCopy, "cableMinutes 42")
        compare(rows.warning, "cableSlow")
        verify(!rows.cableChip)
    }

    function test_external_links_and_usb4() {
        const wired = describe({kind: "Ethernet", interface: "eth0", speed: 2500})
        compare(wired.cableLink, "2.5 Gb/s")
        verify(!wired.cableDevice)
        const headset = describe({kind: "extcon", extcon: ["HEADPHONE", "MICROPHONE"]})
        compare(headset.cableMode, "cableHeadphone · cableMicrophone")
        const tb = describe({thunderbolt: [{link: "usb4", rx: 120, tx: 40, name: "Dock"}]})
        compare(tb.USB4, "cableReceive 120 Gb/s · cableSend 40 Gb/s · Dock")
        verify(!tb.cableDevice)
    }
}
