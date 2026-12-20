import QtQuick
import Quickshell.Io
import "PythonHelper.js" as Helper
import "ResourceStats.js" as Stats

Item {
    id: sampler
    required property var preferences
    property bool viewing: false
    property bool paused: false
    property bool previewing: false
    readonly property bool detailed: viewing && !paused
    readonly property bool gpu: previewing || preferences.resourceOptions.items.some(id => id === "gpu" || id === "gpuTemperature")
    readonly property string mode: detailed ? "viewer" : gpu ? "gpu" : "sample"
    property var history: []
    readonly property int interval: preferences.resourceOptions.interval
    onIntervalChanged: history = []
    onModeChanged: if (mode !== "sample") Qt.callLater(sample)
    property string pendingMode: ""

    function sample() {
        if (!worker.running || pendingMode) return
        pendingMode = mode
        worker.write(pendingMode + "\n")
    }

    function publish(reading) {
        Stats.record(history, reading, viewing)
        if (preferences.resourceOptions.graph === "plot") reading.history = history.slice(-Stats.historyLength)
        if (detailed) reading.timeline = history.slice()
        else delete reading.details
        preferences.resourceSample = reading
    }

    Process {
        id: worker
        command: Helper.command(Qt.resolvedUrl("resource_monitor.py"))
        stdinEnabled: true
        running: true
        onStarted: sampler.sample()
        stdout: SplitParser {
            onRead: line => {
                const requested = sampler.pendingMode
                sampler.pendingMode = ""
                if (!Helper.readLine(line, "Luna resource monitor", sampler.publish))
                    sampler.preferences.resourceSample = {}
                // A request already in flight can predate the hover or viewer opening.
                if (requested !== sampler.mode && sampler.mode !== "sample") Qt.callLater(sampler.sample)
            }
        }
        onExited: {
            sampler.pendingMode = ""
            sampler.history = []
            sampler.preferences.resourceSample = {}
            retry.restart()
        }
    }
    Timer { id: retry; interval: Helper.restartDelay; onTriggered: worker.running = true }
    Timer {
        running: worker.running
        repeat: true
        interval: sampler.interval
        onTriggered: sampler.sample()
    }
}
