import QtQml
import Quickshell.Io
import qs.Commons
import "PythonHelper.js" as Helper

// Public calendar links can contain sharing tokens. Keep them out of
// luna-settings.json, which may be readable by other local users.
FileView {
    id: subscription
    required property bool primary
    property string url: ""
    property var attempt: ({phase: "idle"})
    readonly property bool saving: attempt.phase === "saving" || attempt.phase === "stopping"
    readonly property bool failed: attempt.phase === "failed"
    signal savedUrl()

    path: primary ? I18n.configHome + "/omarchy/luna-calendar.url" : ""
    printErrors: false
    watchChanges: true
    blockAllReads: true
    onFileChanged: reload()
    onLoaded: url = text().trim()
    onLoadFailed: error => {
        if (error === FileViewError.FileNotFound) url = ""
    }

    function store(value) {
        if (!primary || saving) return
        attempt = {phase: "saving", url: value}
        writer.running = true
    }

    function finish(success) {
        if (!saving) return
        if (!success || attempt.phase === "stopping") {
            attempt = {phase: "failed"}
            return
        }
        url = attempt.url
        attempt = {phase: "idle"}
        reload()
        savedUrl()
    }

    property Timer deadline: Timer {
        interval: 5000
        running: subscription.attempt.phase === "saving"
        onTriggered: {
            if (!subscription.writer.running) {
                subscription.finish(false)
                return
            }
            subscription.attempt = {phase: "stopping"}
            subscription.writer.running = false
        }
    }

    property CommandProcess writer: CommandProcess {
        command: Helper.command(Qt.resolvedUrl("luna_calendar.py"))
        stdinEnabled: true
        onStarted: if (subscription.attempt.phase === "saving")
            write(JSON.stringify({saveUrl: subscription.attempt.url}) + "\n")
        onCompleted: (code, crashed) => subscription.finish(!code && !crashed)
    }
}
