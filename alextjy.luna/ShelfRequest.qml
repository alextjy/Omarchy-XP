pragma ComponentBehavior: Bound
import QtQuick
import Quickshell.Io
import "PythonHelper.js" as Helper

Item {
    id: job
    visible: false
    property var request: null
    property var result: null
    readonly property bool busy: !!request
    signal finished(var query, var reply)

    function run(query) {
        if (busy) return
        request = query
        result = null
        timeout.restart()
        worker.running = true
    }

    function complete() {
        if (!request) return
        timeout.stop()
        const previous = request
        request = null
        finished(previous, result)
    }

    Timer {
        id: timeout
        interval: 15000
        onTriggered: {
            if (worker.running) worker.running = false
            else job.complete()
        }
    }
    Process {
        id: worker
        command: Helper.command(Qt.resolvedUrl("shelf.py"))
        stdinEnabled: true
        onStarted: write(JSON.stringify(job.request) + "\n")
        stdout: StdioCollector {
            waitForEnd: true
            onStreamFinished: if (text) Helper.readLine(text, "Luna shelf", reply => job.result = reply)
        }
        onRunningChanged: if (!running) Qt.callLater(job.complete)
    }
}
