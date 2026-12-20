import QtTest
import "../CableInfo.js" as CableInfo
import "../PythonHelper.js" as Helper

TestCase {
    name: "DeviceHelpers"

    function test_helper_commands() {
        compare(Helper.command("qs:///Luna%20XP/input_sources.py"),
            ["/usr/bin/python3", "-B", "/Luna XP/input_sources.py"])
        const cable = Helper.command("file:///Luna%23/cablepeek.py", "python3")
        compare(cable.concat("--eject", "24"), ["python3", "-B", "/Luna#/cablepeek.py", "--eject", "24"])
        compare(cable.concat("--watch"), ["python3", "-B", "/Luna#/cablepeek.py", "--watch"])
    }

    function test_stream_recovers_after_invalid_json() {
        const samples = []
        const accept = sample => samples.push(sample.cpu)
        ignoreWarning(/Luna test worker/)
        verify(!Helper.readLine("{", "Luna test worker", accept))
        verify(Helper.readLine('{"cpu":42}', "Luna test worker", accept))
        compare(samples, [42])
    }

    function test_initial_scan() {
        const popup = {ready: false, resident: false, showEmpty: false, selection: [], ports: []}
        const scan = {ports: [{id: "dock"}], added: []}
        compare(CableInfo.popupChange(popup, scan), {reveal: false, selection: [], negotiating: []})
        popup.showEmpty = true
        compare(CableInfo.popupChange(popup, scan), {reveal: true, selection: ["dock"], negotiating: []})
        popup.showEmpty = false
        popup.resident = true
        verify(CableInfo.popupChange(popup, scan).reveal)
        verify(!CableInfo.popupChange(popup, {ports: [], added: []}).reveal)
    }

    function test_hotplug_and_removal() {
        const dock = {id: "dock", kind: "USB-C", role: "sink"}
        const charger = {id: "charger", kind: "USB-C", role: "sink"}
        const popup = {ready: true, resident: false, selection: ["gone", "dock"], ports: [dock]}
        const scan = {ports: [dock, {id: "card"}, charger], added: ["charger", "dock"]}
        compare(CableInfo.popupChange(popup, scan),
            {reveal: true, selection: ["charger", "dock"], negotiating: ["charger"]})
        popup.resident = true
        compare(CableInfo.popupChange(popup, scan).selection, ["charger", "dock", "card"])
        compare(CableInfo.popupChange(popup, {ports: [dock], added: []}),
            {reveal: false, selection: ["dock"], negotiating: []})
    }
}
