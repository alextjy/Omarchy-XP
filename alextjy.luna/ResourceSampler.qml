import QtQuick
import Quickshell.Io
import "PythonHelper.js" as Helper
import "ResourceStats.js" as Stats

Item {
    id: sampler
    required property var preferences
    property bool viewing: false
    property bool paused: false
    property bool suspended: false
    property bool barRequested: true
    property bool previewing: false
    readonly property bool detailed: viewing && !paused && !suspended
    property bool chartRequested: false
    property bool gpuRequested: false
    property bool savingPower: false
    readonly property bool gpu: gpuRequested || previewing || (barRequested
        && preferences.resourceOptions.items.some(id => id === "gpu" || id === "gpuTemperature"))
    readonly property string mode: detailed ? "viewer" : gpu ? "gpu" : "sample"
    property var history: []
    readonly property int configuredInterval: preferences.resourceOptions.interval
    readonly property int interval: Math.max(savingPower ? 5000 : 0, configuredInterval)
    onConfiguredIntervalChanged: history = []
    onModeChanged: if (mode !== "sample") Qt.callLater(sample)
    property string pendingMode: ""

    function sample() {
        if (!worker.item?.running || pendingMode) return
        pendingMode = mode
        const last = preferences.resourceSample
        const base = detailed && last.details ? " " + last.time : ""
        worker.item.write(pendingMode + base + "\n")
    }

    function publish(reading) {
        if (!detailed) delete reading.details
        if (reading.details) {
            const rows = reading.details.processes
            const previous = preferences.resourceSample.details?.processes
            for (let i = 0; i < rows.length; ++i) {
                if (typeof rows[i] !== "number") continue
                if (!previous?.[rows[i]]) throw new Error("Missing process baseline")
                rows[i] = previous[rows[i]]
            }
        }
        Stats.record(history, reading, viewing)
        if (chartRequested || (barRequested && preferences.resourceOptions.graph === "plot"))
            reading.history = history.slice(-Stats.historyLength)
        if (detailed) reading.timeline = history.slice()
        preferences.resourceSample = reading
    }

    Loader {
        id: worker
        active: sampler.barRequested || sampler.chartRequested || sampler.detailed
        onActiveChanged: if (!active) sampler.pendingMode = ""
        sourceComponent: PythonStream {
            command: Helper.command(Qt.resolvedUrl("resource_monitor.py"))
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
            onInterrupted: {
                sampler.pendingMode = ""
                sampler.history = []
                sampler.preferences.resourceSample = {}
            }
        }
    }
    Timer {
        running: !!worker.item?.running
        repeat: true
        interval: sampler.interval
        onTriggered: sampler.sample()
    }
}
