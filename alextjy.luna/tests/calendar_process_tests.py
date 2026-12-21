"""Drive the calendar's QML callers in a private, offscreen Quickshell."""
from quickshell_test import QuickshellTest


class CalendarProcessTests(QuickshellTest):
    def setUp(self):
        super().setUp()
        self.stage("LunaPreferences.qml", "SettingsFile.qml", "CalendarSubscription.qml", "CalendarRequest.qml",
                   "luna_calendar.py", "holiday_feeds.py", "luna_state.py", "*.js")

    def test_replace_from_save_notification_and_retry_rejected_write(self):
        log = self.launch("""import QtQuick
import Quickshell
import qs.Commons
ShellRoot {
    id: shell
    LunaPreferences { id: prefs; strings: null; path: I18n.configHome + "/omarchy/luna-settings.json" }
    readonly property var subscription: prefs.calendarSubscription
    property int saved: 0
    Component.onCompleted: Qt.callLater(() => {
        prefs.setCalendar("url", "https://example.org/first.ics")
        prefs.setCalendar("url", "")
    })
    Connections {
        target: shell.subscription
        function onSavedUrl() {
            console.log("saved", ++shell.saved, prefs.calendar.url)
            // Let the next edit and the previous process's exit callbacks share an event loop turn.
            if (shell.saved === 1) Qt.callLater(prefs.setCalendar, "url", "https://example.org/second.ics")
            else if (shell.saved === 2) prefs.setCalendar("url", "http://example.org/rejected.ics")
            else Qt.quit()
        }
        function onFailedChanged() {
            if (!shell.subscription.failed) return
            console.log("rejected", shell.saved, shell.subscription.saving, prefs.calendar.url)
            if (shell.saved === 2) Qt.callLater(prefs.setCalendar, "url", "https://example.org/final.ics")
            else Qt.quit()
        }
    }
    Timer { running: true; interval: 6000; onTriggered: Qt.quit() }
}
""")
        self.assertIn("saved 1 https://example.org/first.ics", log)
        self.assertIn("saved 2 https://example.org/second.ics", log)
        self.assertIn("rejected 2 false https://example.org/second.ics", log)
        self.assertIn("saved 3 https://example.org/final.ics", log)
        self.assertEqual((self.home / ".config/omarchy/luna-calendar.url").read_text(),
                         "https://example.org/final.ics\n")

    def test_failed_launch_and_expiry_allow_unsubscribe_retry(self):
        path = self.home / ".config/omarchy/luna-calendar.url"
        path.parent.mkdir(parents=True)
        path.write_text("https://example.org/current.ics\n")
        (self.home / "slow.py").write_text("""import signal, sys
signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
sys.stdin.readline()
print("ready", flush=True)
signal.pause()
""")
        log = self.launch("""import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
ShellRoot {
    id: shell
    LunaPreferences { id: prefs; strings: null; path: I18n.configHome + "/omarchy/luna-settings.json" }
    readonly property var subscription: prefs.calendarSubscription
    property int failures: 0
    property var command
    Component.onCompleted: Qt.callLater(() => {
        command = Array.from(subscription.writer.command)
        subscription.writer.command = [Quickshell.env("HOME") + "/missing"]
        prefs.setCalendar("url", "")
    })
    SplitParser {
        id: ready
        onRead: {
            shell.subscription.deadline.triggered()
            console.log("stopping", shell.subscription.saving)
        }
    }
    Connections {
        target: shell.subscription.writer
        function onRunningChanged() {
            // Expiry can coincide with a failed launch before the deferred failure runs.
            if (!shell.failures && !shell.subscription.writer.running && shell.subscription.saving)
                shell.subscription.deadline.triggered()
        }
    }
    Connections {
        target: shell.subscription
        function onFailedChanged() {
            if (!shell.subscription.failed) return
            console.log("failure", ++shell.failures, prefs.calendar.url)
            if (shell.failures > 2) return Qt.quit()
            shell.subscription.writer.stdout = ready
            shell.subscription.writer.command = shell.failures === 1
                ? ["/usr/bin/python3", "-B", Quickshell.env("HOME") + "/slow.py"] : shell.command
            Qt.callLater(prefs.setCalendar, "url", "")
        }
        function onSavedUrl() {
            console.log("unsubscribed", shell.failures, !prefs.calendar.url)
            Qt.quit()
        }
    }
    Timer { running: true; interval: 6500; onTriggered: Qt.quit() }
}
""")
        self.assertIn("failure 1 https://example.org/current.ics", log)
        self.assertIn("stopping true", log)
        self.assertIn("failure 2 https://example.org/current.ics", log)
        self.assertIn("unsubscribed 2 true", log)
        self.assertFalse(path.exists())

    def test_request_replacement_cancellation_incomplete_and_terminal_reports(self):
        # Keep the real worker and its stdin/stdout protocol. Control only the feed stream.
        with (self.shell / "holiday_feeds.py").open("a") as feeds:
            feeds.write("""
def holidays(codes, language, url, first, subscription):
    code = codes[0]
    with (Path.home() / "requests").open("a") as log:
        print(code, file=log)
    yield {"events": {first.isoformat(): [code]}, "status": "loading"}
    if code == "DE":
        return
    if code == "FR":
        yield None
        return
    yield {"events": {first.isoformat(): [code + " final"]}, "status": ""}
    yield {"events": {}, "status": "loading"}
""")
        log = self.launch("""import QtQuick
import Quickshell
ShellRoot {
    id: shell
    function read(code) { request.query = {start: "2026-01-01", countries: [code]} }
    CalendarRequest {
        id: request
        query: null
        onResultChanged: {
            const title = result?.events?.["2026-01-01"]?.[0]
            if (title) console.log("holiday", title, result.status)
            if (title === "US") {
                query = null
                console.log("cancelled", active, JSON.stringify(result))
                shell.read("DE")
            } else if (title === "DE" && result.status === "failed") shell.read("FR")
            else if (title === "FR" && result.status === "failed") shell.read("JP")
            else if (title === "JP" && result.status === "loading")
                item.data.find(child => child instanceof Timer).triggered()
            else if (title === "JP" && result.status === "failed") shell.read("CA")
            else if (title === "CA final") check.restart()
            else if (result?.names) {
                console.log("picker", result.names.TW)
                Qt.quit()
            }
        }
    }
    Timer {
        id: check
        interval: 100
        onTriggered: {
            console.log("complete", request.active, JSON.stringify(request.result))
            request.query = {picker: true, countries: ["TW"], language: "zh-TW"}
        }
    }
    Component.onCompleted: Qt.callLater(() => {
        read("AU")
        read("GB")
        read("US")
    })
    Timer { running: true; interval: 6000; onTriggered: Qt.quit() }
}
""")
        self.assertIn("cancelled false {}", log)
        self.assertNotIn("US final", log)
        self.assertIn("holiday DE failed", log)
        self.assertIn("holiday FR failed", log)
        self.assertIn("holiday JP failed", log)
        self.assertNotIn("JP final", log)
        self.assertIn('complete false {"events":{"2026-01-01":["CA final"]},"status":""}', log)
        self.assertIn("picker 台灣", log)
        self.assertEqual((self.home / "requests").read_text().splitlines(), ["US", "DE", "FR", "JP", "CA"])
