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

    def test_only_owned_secure_lock_can_return(self):
        self.stage("lock/NearbyLock.qml", "lock/NearbyRadio.qml")
        for helper in (self.home / "omarchy", self.shell / "lock/luna-nearby"):
            helper.write_text("#!/bin/sh\nexec sleep 1\n")
            helper.chmod(0o700)
        (self.shell / "Commons/Color.qml").write_text("""pragma Singleton
import QtQml
QtObject { property var shellValues: ({"lock.layout": "alextjy.luna"}) }
""")
        (self.shell / "Commons/WatchedFile.qml").write_text("""import QtQml
QtObject {
    property string path
    property string text: JSON.stringify({nearby: {mode: "auto", fingerprint: "ab".repeat(32)}})
    function reread() {}
}
""")
        log = self.launch("""import QtQuick
import Quickshell
import "lock" as Lock
ShellRoot {
    QtObject {
        id: session
        property bool lockRequested: false
        readonly property bool sessionLocked: lockRequested
        property bool strandedLock: false
        property bool previewVisible: false
        property bool passwordPamConfigured: true
        property bool authenticatingPassword: false
        property string enteredPassword: ""
        property int returns: 0
        function hasRealScreen() { return true }
        function currentlyLocked() { return lockRequested }
        function beginLock() { lockRequested = true; return true }
        function finishUnlock() { returns++; lockRequested = false }
    }
    Lock.NearbyLock { id: phone; host: session; secure: false }
    Component.onCompleted: Qt.callLater(() => {
        const pin = "ab".repeat(32)
        function readings() {
            phone.since = Date.now() - 5000
            for (let i = 2; i >= 0; --i) phone.sample(pin, -42, Date.now() - 2000 * i)
        }
        phone.requestLock()
        readings()
        console.log("pending", phone.ownLock, session.returns)
        phone.secure = true
        readings()
        console.log("automatic", session.returns, session.lockRequested)
        session.beginLock()
        readings()
        console.log("manual", session.returns, session.lockRequested)
        session.lockRequested = false
        phone.requestLock()
        session.enteredPassword = "x"
        session.enteredPassword = ""
        readings()
        console.log("password", session.returns, session.lockRequested, phone.ownLock)
        Qt.quit()
    })
}
""")
        for expected in ("pending true 0", "automatic 1 false", "manual 1 true", "password 1 true false"):
            self.assertIn(expected, log)
