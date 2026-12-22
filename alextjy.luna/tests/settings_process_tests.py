"""Drive settings through the same requests and process callbacks as the shell."""
import json
import os

from quickshell_test import QuickshellTest


class SettingsProcessTests(QuickshellTest):
    def test_settings_read_boundaries_and_recovery(self):
        self.stage("SettingsFile.qml", "LunaPreferences.qml", "CalendarSubscription.qml", "*.js")
        (self.home / "old").write_text('{"custom":7,"showIcons":false}')
        (self.home / "wrong").write_text("[]")
        (self.home / "broken").write_text("{")
        log = self.launch("""import QtQuick
import Quickshell
ShellRoot {
    readonly property string base: Quickshell.env("HOME") + "/"
    LunaPreferences { id: prefs; path: base + "old"; strings: ({t: key => key}) }
    SettingsFile { id: shortcuts; defaults: []; path: base + "new" }
    Component.onCompleted: Qt.callLater(() => {
        prefs.waitForJob()
        shortcuts.waitForJob()
        const change = {autoArrange: true}
        console.log("saved", prefs.update(change), prefs.values.custom, Object.keys(change).length)
        for (const name of ["wrong", "broken"]) {
            prefs.path = base + name
            prefs.waitForJob()
            console.log(name, prefs.ready, prefs.showIcons, prefs.update({showIcons: true}))
        }
        prefs.path = ""
        console.log("inactive", prefs.ready)
        prefs.path = base + "old"
        prefs.waitForJob()
        console.log("recovered", prefs.ready, prefs.autoArrange)
        console.log("new", shortcuts.readState === SettingsFile.Missing, shortcuts.commit(["example"]))
        shortcuts.path = base + "old"
        const accepted = shortcuts.commit([])
        console.log("blocked", shortcuts.ready, shortcuts.values.join(), accepted)
        Qt.quit()
    })
}
""")
        for expected in ("saved true 7 1", "wrong false false false", "broken false false false", "inactive false",
                         "recovered true true", "new true true", "blocked false example false"):
            self.assertIn(expected, log)
        self.assertEqual((self.home / "broken").read_text(), "{")
        self.assertEqual((self.home / "wrong").read_text(), "[]")
        self.assertEqual(json.loads((self.home / "old").read_text())["custom"], 7)
        self.assertEqual(json.loads((self.home / "new").read_text()), ["example"])

    def test_failed_atomic_write_keeps_last_good_values(self):
        self.stage("SettingsFile.qml")
        folder = self.home / "protected"
        folder.mkdir()
        path = folder / "settings"
        path.write_text('{"n":1}')
        folder.chmod(0o500)
        self.addCleanup(folder.chmod, 0o700)
        if os.access(folder, os.W_OK):
            self.skipTest("requires an unprivileged account")
        log = self.launch("""import QtQuick
import Quickshell
ShellRoot {
    SettingsFile { id: file; defaults: ({}); path: Quickshell.env("HOME") + "/protected/settings" }
    Component.onCompleted: Qt.callLater(() => {
        file.waitForJob()
        console.log("failure", file.commit({n: 2}), file.writeFailed, file.values.n)
        file.path = Quickshell.env("HOME") + "/repaired"
        file.waitForJob()
        console.log("retry", file.commit({n: 3}), file.writeFailed, file.values.n)
        Qt.quit()
    })
}
""")
        self.assertIn("failure false true 1", log)
        self.assertIn("retry true false 3", log)
        self.assertEqual(json.loads(path.read_text()), {"n": 1})
        self.assertEqual(json.loads((self.home / "repaired").read_text()), {"n": 3})

    def test_widget_registry_ignores_unrelated_files_and_tracks_first_placement(self):
        self.stage("WidgetService.qml")
        (self.home / ".config/omarchy").mkdir(parents=True)
        program = self.home / ".local/bin/omarchy-xp"
        program.parent.mkdir(parents=True)
        program.write_text("""#!/usr/bin/python3
import json
import sys
from pathlib import Path
path = Path(".config/omarchy/luna-widgets.json")
if sys.argv[1] == "replace":
    if sys.argv[2]:
        temp = path.with_suffix(".tmp")
        temp.write_text(json.dumps([] if sys.argv[2] == "empty" else [{"key": sys.argv[2]}]))
        temp.replace(path)
    else:
        path.unlink()
    sys.exit()
with open("calls", "a") as log:
    print("list", file=log)
print(json.dumps({"catalog": [], "settings": {}, "instances": json.loads(path.read_text()) if path.exists() else []}))
""")
        program.chmod(0o700)
        log = self.launch("""import QtQuick
import QtTest
import Quickshell
import Quickshell.Io
ShellRoot {
    WidgetService { id: service; primary: true; locked: false; strings: ({}) }
    FileView { id: other; path: service.path + ".other"; printErrors: false; blockWrites: true }
    Process { id: writer }
    SignalSpy { id: updates; target: service; signalName: "snapshotChanged" }
    Timer { id: settle; interval: 400 }
    SignalSpy { id: elapsed; target: settle; signalName: "triggered" }
    Timer { running: true; interval: 7000; onTriggered: Qt.quit() }
    Component.onCompleted: Qt.callLater(() => {
        updates.clear()
        updates.wait()
        other.setText("unrelated")
        settle.start()
        elapsed.wait()
        for (const key of ["first", "second", "", "last", "empty"]) {
            writer.command = [service.program, "replace", key]
            writer.running = true
            updates.wait()
            console.log("placed", service.instances[0]?.key ?? "empty")
        }
        other.setText("changed")
        settle.start()
        elapsed.wait()
        Qt.quit()
    })
}
""")
        for key in ("first", "second", "empty", "last"):
            self.assertIn("placed " + key, log)
        self.assertEqual((self.home / "calls").read_text().splitlines(), ["list"] * 6, log)

    def test_resource_worker_sleeps_and_refreshes_its_process_baseline(self):
        self.stage("ResourceSampler.qml", "ResourceStats.js", "PythonHelper.js", "PythonStream.qml")
        (self.shell / "resource_monitor.py").write_text("""import json, sys
with open("requests", "a") as log:
    for n, request in enumerate(sys.stdin, 1):
        print(request.strip(), file=log, flush=True)
        result = {"time": n}
        if request.startswith("viewer"):
            rows = [0] if request.strip() == "viewer 1" else [{"pid": 12, "start": 500}]
            result["details"] = {"processes": rows}
        print(json.dumps(result), flush=True)
""")
        log = self.launch("""import QtQuick
import QtTest
import Quickshell
ShellRoot {
    QtObject {
        id: prefs
        property var resourceOptions: ({items: ["gpu"], interval: 60000, graph: "none"})
        property var resourceSample: ({})
    }
    ResourceSampler { id: sampler; preferences: prefs; barRequested: false }
    SignalSpy { id: samples; target: prefs; signalName: "resourceSampleChanged" }
    Component.onCompleted: Qt.callLater(run)
    function run() {
        samples.clear()
        sampler.sample()
        sampler.viewing = true
        samples.wait()
        sampler.sample()
        samples.wait()
        console.log("restored", prefs.resourceSample.details.processes[0].start)
        sampler.suspended = true
        sampler.sample()
        sampler.chartRequested = true
        samples.wait()
        console.log("widget", !prefs.resourceSample.details, sampler.mode)
        sampler.paused = true
        sampler.suspended = false
        sampler.barRequested = true
        samples.wait()
        console.log("taskbar", sampler.mode)
        Qt.quit()
    }
}
""")
        for expected in ("restored 500", "widget true sample", "taskbar gpu"):
            self.assertIn(expected, log)
        self.assertEqual((self.home / "requests").read_text().splitlines(),
                         ["viewer", "viewer 1", "sample", "gpu"], log)

    def test_process_actions_follow_identity_pause_and_timeout(self):
        self.stage("ResourceProcessActions.qml", "ResourceLabel.qml", "ResourceStats.js", "PythonHelper.js",
                   "LunaButton.qml", "ButtonFace.qml", "LunaFocus.qml", "art/button-*.png")
        (self.shell / "resource_monitor.py").write_text("""import json, sys, time
action, pid, start = sys.argv[1:]
with open("actions", "a") as log:
    print(action, pid, start, file=log)
time.sleep(0.1)
print(json.dumps({"command": start} if action == "command" else {}))
""")
        log = self.launch("""import QtQuick
import QtQuick.Controls
import QtTest
import Quickshell
import Quickshell.Io
Window {
    visible: true
    width: 500
    height: 300
    QtObject {
        id: viewer
        property bool frozen: false
        property var strings: viewer
        function t(key) { return key.startsWith("confirm") ? "%1 %2" : key }
    }
    ResourceProcessActions {
        id: actions
        width: 450
        monitor: viewer
        entry: row(1)
    }
    function row(start) { return {name: "test", pid: 100, start, mine: true, canSignal: true} }
    SignalSpy { id: started; signalName: "started" }
    SignalSpy { id: done; signalName: "completed" }
    Component.onCompleted: Qt.callLater(run)
    function run() {
        const job = actions.data.find(item => item instanceof CommandProcess)
        const prompt = actions.data.find(item => item instanceof Popup)
        const timeout = actions.data.find(item => item.interval === 3500)
        const quit = actions.children[0].children[0]
        const accept = prompt.contentItem.children[1].children[0]
        started.target = job
        done.target = job
        started.wait()
        viewer.frozen = true
        done.wait()
        console.log("paused", !actions.commandLine, actions.available)
        viewer.frozen = false
        started.wait()
        actions.entry = row(2)
        done.wait()
        console.log("replaced", !actions.commandLine)
        started.wait()
        done.wait()
        console.log("loaded", actions.commandLine, actions.available)
        quit.click()
        console.log("opened", prompt.visible)
        actions.entry = row(3)
        accept.click()
        console.log("revoked", prompt.visible)
        started.wait()
        timeout.triggered()
        console.log("stopping", actions.available)
        done.wait()
        console.log("timed out", actions.feedback, actions.available)
        quit.click()
        accept.click()
        done.wait()
        console.log("confirmed", actions.feedback)
        Qt.quit()
    }
    Timer { running: true; interval: 8000; onTriggered: Qt.quit() }
}
""")
        for expected in ("paused true false", "replaced true", "loaded 2 true", "opened true", "revoked false",
                         "stopping false", "timed out requestFailed true", "confirmed sent"):
            self.assertIn(expected, log)
        sent = [line for line in (self.home / "actions").read_text().splitlines() if not line.startswith("command ")]
        self.assertEqual(sent, ["quit 100 3"])

    def test_taskbar_update_handoff_and_timeout(self):
        self.stage("ThemeUpdates.qml")
        theme = self.home / ".config/omarchy/themes/omarchy-xp"
        theme.mkdir(parents=True)
        (theme / "VERSION").write_text("1.0.0")
        report = self.home / "alextjy.luna-release.json"
        report.write_text(json.dumps({"current": "1.0.0", "checkedAt": 1, "status": "checking"}))
        log = self.launch("""import QtQuick
import Quickshell
ShellRoot {
    ThemeUpdates {
        id: updates
        active: true
        minutes: 0
        onStateChanged: if (state === "failed") Qt.callLater(retry)
        function retry() {
            check(false)
            check(false)
            receive({current: version, checkedAt: 1, status: "current"})
            console.log("retry", state, busy)
            const offer = {current: version, checkedAt: Date.now(), status: "available", latest: "2.0.0"}
            receive(offer)
            console.log("offer", state, available, busy)
            check(false)
            console.log("checking again", state, available, busy)
            receive(Object.assign({}, offer, {status: "installing", checkedAt: Date.now()}))
            console.log("apply", state, busy)
            active = false
            receive(offer)
            console.log("locked", state, busy, available)
            Qt.quit()
        }
    }
    Timer { interval: 3000; running: true; onTriggered: Qt.quit() }
}
""")
        self.assertEqual(log.count("update --check"), 2, log)
        for expected in ("retry checking true", "offer available true false", "checking again checking true true",
                         "apply installing true",
                         "locked idle false false"):
            self.assertIn(expected, log)

    def test_hidden_control_finishes_authorized_write_then_reads_again(self):
        self.stage("OmarchyControl.qml", "PythonHelper.js", "LunaButton.qml", "ButtonFace.qml",
                   "LunaFocus.qml", "LunaTip.qml", "LunaScrollBar.qml", "art/button-*.png")
        (self.shell / "omarchy_control.py").write_text("""import json, sys, time
from pathlib import Path
operation = json.loads(sys.argv[1])
saved = Path.home() / "setting"
if operation["action"] == "read":
    print(json.dumps({"data": {"option": saved.read_text() if saved.exists() else "old"}}))
else:
    time.sleep(0.1)
    saved.write_text("new")
    print(json.dumps({"value": "retired"}))
""")
        log = self.launch("""import QtQuick
import Quickshell
Window {
    visible: true
    width: 400
    height: 100
    QtObject { id: labels; function t(key) { return key } }
    OmarchyControl {
        id: control
        host: ({strings: labels})
        page: "settings"
        onCompleted: console.log("unexpected completion")
        onSnapshotChanged: {
            if (snapshot?.option === "old") Qt.callLater(writeSetting)
            if (snapshot?.option === "retired") console.log("stale snapshot")
            if (snapshot?.option === "new") {
                console.log("reloaded", ready)
                Qt.quit()
            }
        }
        function writeSetting() {
            const operation = {action: "set", key: "option"}
            request(operation)
            visible = false
            visible = true
            console.log("in flight", busy, operation.cancelled === undefined)
        }
    }
    Timer { interval: 3500; running: true; onTriggered: Qt.quit() }
}
""")
        self.assertIn("in flight true true", log)
        self.assertIn("reloaded true", log)
        self.assertNotIn("unexpected completion", log)
        self.assertNotIn("stale snapshot", log)

    def test_helper_restarts_after_launch_failure_and_exit(self):
        self.stage("PythonStream.qml")
        log = self.launch("""import QtQuick
import Quickshell
import Quickshell.Io
ShellRoot {
    PythonStream {
        id: stream
        property int attempts: 0
        command: [Quickshell.env("HOME") + "/missing"]
        retry.interval: 50
        onInterrupted: {
            console.log("retry", ++attempts)
            command = attempts === 1 ? ["/usr/bin/false"] : ["/usr/bin/cat"]
        }
        onStarted: if (attempts === 2) write("connected\\n")
        stdout: SplitParser { onRead: line => { console.log(line); Qt.quit() } }
    }
    Timer { interval: 3000; running: true; onTriggered: Qt.quit() }
}
""")
        self.assertIn("retry 1", log)
        self.assertIn("retry 2", log)
        self.assertIn("connected", log)
