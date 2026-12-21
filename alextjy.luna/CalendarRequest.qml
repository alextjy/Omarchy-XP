pragma ComponentBehavior: Bound
import QtQuick
import Quickshell.Io
import "PythonHelper.js" as Helper

// A request owns its worker. Replacing the grid, subscription or language
// invalidates even a complete line queued by the previous worker.
Loader {
    id: job
    required property var query
    readonly property string payload: query ? JSON.stringify(query) : ""
    property var result: ({})
    visible: false
    active: false

    onPayloadChanged: {
        active = false
        launch.stop()
        result = payload ? {status: "loading"} : {}
        if (payload) launch.restart()
    }

    Timer {
        id: launch
        interval: 100
        onTriggered: job.active = true
    }

    sourceComponent: Item {
        id: run
        Component.onDestruction: worker.running = false

        function finish() {
            if (job.item !== run) return
            if (job.result.status === "loading")
                job.result = Object.assign({}, job.result, {status: "failed"})
            job.active = false
        }

        Timer {
            id: timeout
            interval: 18000
            running: true
            onTriggered: run.finish()
        }

        Process {
            id: worker
            command: Helper.command(Qt.resolvedUrl("luna_calendar.py"))
            stdinEnabled: true
            running: true
            onStarted: if (job.item === run) write(job.payload + "\n")
            onRunningChanged: if (!running) Qt.callLater(run.finish)
            stdout: SplitParser {
                onRead: line => {
                    if (job.item !== run) return
                    try {
                        job.result = JSON.parse(line)
                        timeout.restart()
                    } catch (error) {
                        run.finish()
                    }
                }
            }
        }
    }
}
