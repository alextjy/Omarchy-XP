"""Run input settings and their event handlers in an offscreen Quickshell."""
import json
import re

from quickshell_test import QuickshellTest


class InputUiTests(QuickshellTest):
    def setUp(self):
        super().setUp()
        self.stage("LunaButton.qml", "ButtonFace.qml", "LunaFocus.qml", "LunaTip.qml",
                   "LunaScrollBar.qml", "PythonHelper.js", "TouchOptions.js", "WindowOptions.js",
                   "ApplicationSearch.js", "InputOptions.js", "art/button-*.png", "art/scroll-*.png",
                   "files/art/scroll*.png")

    def launch_window(self, contents):
        return self.launch("""import QtQuick
import QtTest
import Quickshell
import Quickshell.Io
import qs.Commons
Window {
    visible: true
    width: 600
    height: 500
    QtObject { id: labels; function t(key) { return key } }
    Component.onCompleted: Qt.callLater(run)
    Timer { running: true; interval: 6000; onTriggered: Qt.quit() }
""" + contents + "\n}")

    def test_shortcut_ids_follow_live_preferences(self):
        self.stage("LunaPreferences.qml", "SettingsFile.qml", "CalendarSubscription.qml", "*.js")
        log = self.launch(r"""import QtQuick
import Quickshell
ShellRoot {
    id: shell
    LunaPreferences { id: prefs; strings: null }
    Component.onCompleted: {
        Qt.callLater(Qt.quit)
        const chord = {kind: "chord", key: "Space", mods: "Ctrl", source: "next"}
        const tap = {kind: "tap", mods: "Shift", source: "last"}
        const ids = []
        function record() {
            const match = /index=(\d+),key=57,/.exec(prefs.inputConfig)
            ids.push(match ? Number(match[1]) : null)
        }
        function set(shortcuts, enabled = true) {
            prefs.values = {inputSources: {shortcuts, enabled}}
            record()
        }
        set([chord, tap])
        prefs.inputStatus = {sources: [{value: "xkb:us"}], current: "xkb:us"}
        record()
        set([tap, chord])
        set([tap, Object.assign({}, chord, {source: "show"})])
        set([tap, Object.assign({}, chord, {enabled: false})])
        set([tap, chord])
        set([tap, chord], false)
        set([tap, chord])
        prefs.inputEditor = shell
        prefs.inputEditor = null
        record()
        console.log("shortcut ids", JSON.stringify(ids))
    }
}""")
        match = re.search(r"shortcut ids (\[.*?\])", log)
        self.assertIsNotNone(match, log)
        first, refresh, moved, edited, disabled, restored, off, on, closed = json.loads(match[1])
        self.assertEqual(first, refresh)
        self.assertIsNone(disabled)
        self.assertIsNone(off)
        active = [first, moved, edited, restored, on, closed]
        self.assertEqual(len(set(active)), len(active), active)
        self.assertTrue(all(128 <= index <= 0xffffffff for index in active))

    def test_scan_after_save_retries_read_for_the_selected_device(self):
        self.stage("OpenLogi.qml", "art/mouse.png", "files/art/usb.png", "files/art/progress*.png")
        (self.shell / "openlogi.py").write_text("""import json, sys
request = json.loads(sys.argv[1])
with open("requests", "a") as log:
    print(sys.argv[1], file=log)
devices = [dict(id=name, name=name, kind="mouse") for name in ["a", "b"]]
if "draft" in request:
    print(json.dumps(dict(warning="scanning")))
else:
    print(json.dumps(dict(devices=devices, selected=int(request.get("id") == "b"), values=dict(dpi=800))))
""")
        log = self.launch_window("""
    OpenLogi { id: panel; active: false; strings: labels; width: 500 }
    SignalSpy { id: done; signalName: "exited" }
    function run() {
        done.target = panel.data.find(item => item instanceof Process)
        panel.active = true
        panel.refresh()
        done.wait()
        panel.select(1)
        panel.edit("dpi", 400)
        console.log("selecting", panel.message, panel.changed)
        done.wait()
        panel.edit("dpi", 1800)
        panel.refresh()
        panel.select(0)
        console.log("editing", panel.message, panel.device.id)
        panel.apply()
        panel.edit("dpi", 400)
        panel.apply()
        console.log("applying", panel.message, panel.draft.dpi)
        done.wait()
        console.log("scan", panel.message)
        done.wait(3000)
        console.log("ready", panel.device.id, panel.changed)
        Qt.quit()
    }
""")
        self.assertIn("selecting reading false", log)
        self.assertIn("editing pending b", log)
        self.assertIn("applying saving 1800", log)
        self.assertIn("scan scanning", log)
        self.assertIn("ready b false", log)
        requests = [json.loads(line) for line in (self.home / "requests").read_text().splitlines()]
        self.assertEqual([request.get("id") for request in requests], [None, "b", "b", "b"])
        self.assertEqual([r["draft"] for r in requests if "draft" in r], [{"dpi": 1800}])

    def test_failed_device_launch_releases_settings_for_retry(self):
        self.stage("OpenLogi.qml", "art/mouse.png", "files/art/usb.png", "files/art/progress*.png")
        (self.shell / "openlogi.py").write_text('print("{}")')
        log = self.launch_window("""
    OpenLogi { id: panel; active: false; strings: labels; width: 500 }
    SignalSpy { id: ended; signalName: "runningChanged" }
    function run() {
        const process = panel.data.find(item => item instanceof Process)
        ended.target = process
        panel.active = true
        const interpreter = process.helperCommand[0]
        process.helperCommand[0] = Quickshell.env("HOME") + "/missing"
        panel.refresh()
        ended.wait()
        console.log("failed launch", panel.busy, panel.message)
        process.helperCommand[0] = interpreter
        process.exited.connect(() => {
            console.log("retry", panel.busy, panel.message)
            Qt.quit()
        })
        panel.refresh()
        if (!panel.busy) Qt.quit()
    }
""")
        self.assertIn("failed launch false failed", log)
        self.assertIn("retry false empty", log)

    def test_recording_and_confirmation_focus(self):
        self.stage("SettingsConfirmation.qml", "RecordKey.qml")
        log = self.launch_window("""
    TestEvent { id: input }
    RecordKey { id: key; strings: labels; contextLabel: "Shortcut" }
    SettingsConfirmation {
        id: prompt
        y: 100
        width: 550
        strings: labels
        modified: true
        saving: false
        onLeave: action => console.log("leave", action)
        onResetRequested: console.log("reset requested")
        onUninstallRequested: console.log("uninstall requested")
        onRestorePageFocus: console.log("fallback focus")
    }
    function run() {
        key.click()
        console.log("listening", key.recording, key.activeFocus)
        input.keyClick(Qt.Key_Escape, Qt.NoModifier, 0)
        console.log("escape", key.recording)
        key.click()
        key.visible = false
        key.visible = true
        console.log("reopened", key.recording)
        key.click()
        prompt.request("close")
        console.log("prompt", prompt.action, key.recording)
        prompt.request("uninstall")
        prompt.cancel()
        console.log("cancelled", key.activeFocus, key.recording)
        prompt.cancel()
        prompt.saving = true
        prompt.request("uninstall")
        prompt.accept()
        prompt.saving = false
        prompt.request("reset")
        prompt.accept()
        prompt.modified = false
        console.log("retry", prompt.action)
        prompt.request("close")
        prompt.accept()
        console.log("left", !prompt.visible)
        Qt.quit()
    }
""")
        self.assertIn("listening true true", log)
        self.assertIn("escape false", log)
        self.assertIn("reopened false", log)
        self.assertIn("prompt close false", log)
        self.assertIn("cancelled true false", log)
        self.assertNotIn("fallback focus", log)
        self.assertNotIn("uninstall requested", log)
        self.assertIn("retry reset", log)
        self.assertEqual(log.count("reset requested"), 1)
        self.assertIn("leave close", log)
        self.assertIn("left true", log)

    def test_preview_suspension(self):
        self.stage("TriggerPreview.qml", "GestureDiagram.qml")
        log = self.launch_window("""
    Flickable {
        id: view
        width: 400
        height: 160
        contentHeight: 500
        TriggerPreview { id: preview; viewport: view; width: 260; trigger: "swipeUp" }
    }
    function run() {
        const demo = preview.data.find(item => item instanceof SequentialAnimation)
        preview.play()
        console.log("running", demo.running)
        view.contentY = 200
        preview.trigger = "holdRelease"
        console.log("scrolled", demo.running)
        view.contentY = 0
        console.log("returned", demo.running)
        Style.reduceMotion = true
        preview.play()
        console.log("reduced", demo.running)
        Style.reduceMotion = false
        view.visible = false
        preview.modifiers = "Ctrl"
        console.log("hidden", demo.running)
        Qt.quit()
    }
""")
        self.assertIn("running true", log)
        self.assertIn("scrolled false", log)
        self.assertIn("returned true", log)
        self.assertIn("reduced false", log)
        self.assertIn("hidden false", log)
