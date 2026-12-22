"""Check interrupted pairing in a private shell without a Bluetooth adapter."""
from quickshell_test import QuickshellTest


class NearbyTests(QuickshellTest):
    def test_transient_readings_and_failed_trust(self):
        self.stage("NearbyControl.qml", "lock/NearbyRadio.qml")
        helper = self.home / "alextjy.luna-lock/luna-nearby"
        helper.parent.mkdir()
        helper.write_text("#!/bin/sh\nexec sleep 10\n")
        helper.chmod(0o700)
        log = self.launch("""import QtQuick
import Quickshell
import "lock/Nearby.js" as Nearby
ShellRoot {
    QtObject {
        id: prefs
        property bool ready: true
        property var values: ({})
        property var nearby: Nearby.normalize(values.nearby)
        function update(changes) { return false }
    }
    NearbyControl { id: phone; host: prefs; locked: false }
    Component.onCompleted: Qt.callLater(() => {
        const pin = "ab".repeat(32)
        const trust = () => phone.run("trust", {fingerprint: pin, confirm: true}).error
        function readings(at) {
            for (let i = 2; i >= 0; --i) phone.observe(pin, -50, at - i * 100)
        }
        phone.panels++
        phone.run("pair", {}, true)
        readings(Date.now() - 6000)
        console.log("stale", trust())
        readings(Date.now())
        console.log("save", trust(), phone.paired)
        phone.panels--
        console.log("left", phone.pairing, trust())
        phone.run("pair")
        readings(Date.now())
        phone.expires = Date.now() - 1
        console.log("expired", trust(), phone.pairing)
        phone.run("pair")
        readings(Date.now())
        phone.locked = true
        console.log("locked", trust(), phone.preview)
        phone.locked = false
        console.log("resumed", phone.pairing, trust())
        Qt.quit()
    })
}
""")
        for expected in ("stale conflict", "save save false", "left false conflict", "expired conflict false",
                         "locked locked false", "resumed false conflict"):
            self.assertIn(expected, log)
