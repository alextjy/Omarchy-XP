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
    property bool saving: false
    property bool failed: false
    property string pendingUrl: ""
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
        failed = false
        saving = true
        pendingUrl = value
        writer.running = true
    }

    function finish(success) {
        if (!saving) return
        if (success) url = pendingUrl
        pendingUrl = ""
        saving = false
        failed = !success
        if (success) {
            reload()
            savedUrl()
        }
    }

    property Timer deadline: Timer {
        interval: 5000
        running: subscription.saving
        onTriggered: subscription.writer.running = false
    }

    property Process writer: Process {
        command: Helper.command(Qt.resolvedUrl("luna_calendar.py"))
        stdinEnabled: true
        onStarted: write(JSON.stringify({saveUrl: subscription.pendingUrl}) + "\n")
        onExited: code => subscription.finish(code === 0)
        onRunningChanged: if (!running) Qt.callLater(subscription.finish, false)
    }
}
