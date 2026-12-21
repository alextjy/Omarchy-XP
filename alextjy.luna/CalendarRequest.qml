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
    property string phase: "idle"
    property var result: ({})
    visible: false
    active: phase === "running"

    onPayloadChanged: {
        if (payload && phase === "waiting") launch.restart()
        phase = payload ? "waiting" : "idle"
        result = payload ? {status: "loading"} : {}
    }

    Timer {
        id: launch
        interval: 100
        running: job.phase === "waiting"
        onTriggered: job.phase = "running"
    }

    sourceComponent: Item {
        id: run
        Component.onDestruction: worker.running = false

        function finish(report) {
            if (job.item !== run) return
            job.result = report ?? Object.assign({}, job.result, {status: "failed"})
            // A result handler can immediately close the panel or request another grid.
            if (job.item === run) job.phase = "settled"
        }

        function receive(line) {
            if (job.item !== run) return
            let report
            try {
                report = JSON.parse(line)
            } catch (error) {
                finish()
                return
            }
            if (job.query.picker ? !report?.names : !report?.events || typeof report.status !== "string") {
                finish()
            } else if (report.status === "loading") {
                timeout.restart()
                job.result = report
            } else {
                finish(report)
            }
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
            stdout: SplitParser { onRead: line => run.receive(line) }
        }
    }
}
