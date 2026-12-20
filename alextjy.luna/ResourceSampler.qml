import QtQuick
import Quickshell.Io
import "PythonHelper.js" as Helper
import "ResourceStats.js" as Stats

Item {
    id: sampler
    required property var preferences
    property bool viewing: false
    property bool paused: false
    readonly property bool detailed: viewing && !paused
    readonly property bool gpu: preferences.resourceOptions.items.some(id => id === "gpu" || id === "gpuTemperature")
    property var history: []
    readonly property int interval: preferences.resourceOptions.interval
    onIntervalChanged: history = []
    onDetailedChanged: if (detailed) Qt.callLater(sample)
    property bool pending: false

    function sample() {
        if (!worker.running || pending) return
        pending = true
        worker.write(detailed ? "viewer\n" : gpu ? "gpu\n" : "sample\n")
    }

    function publish(reading) {
        Stats.record(history, reading, viewing)
        if (preferences.resourceOptions.graph === "plot") reading.history = history.slice(-Stats.historyLength)
        if (detailed) reading.timeline = history.slice()
        else delete reading.details
        preferences.resourceSample = reading
        if (detailed && !reading.details) Qt.callLater(sample)
    }

    Process {
        id: worker
        command: Helper.command(Qt.resolvedUrl("resource_monitor.py"))
        stdinEnabled: true
        running: true
        onStarted: sampler.sample()
        stdout: SplitParser {
            onRead: line => {
                sampler.pending = false
                if (!Helper.readLine(line, "Luna resource monitor", sampler.publish))
                    sampler.preferences.resourceSample = {}
            }
        }
        onExited: {
            sampler.pending = false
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
