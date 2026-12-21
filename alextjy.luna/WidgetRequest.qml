pragma ComponentBehavior: Bound
import QtQuick
import Quickshell.Io

Item {
    id: request
    required property var service
    required property var instance
    required property var spec
    required property bool active
    required property string month
    required property var snapshot
    property var result: ({})
    readonly property string operation: spec.isolated ? "frame" : spec.template === "calendar" ? "calendar"
        : spec.template === "weather" || spec.provider || spec.feeds || spec.localFiles ? "data" : ""
    readonly property bool custom: spec.template === "custom"
    readonly property bool useLocal: !!service.settings.localData && instance.localData !== false
        && !!(spec.localFiles || ((spec.isolated || spec.providerInput) && spec.sources?.length))
    readonly property int period: {
        const regular = spec.interval ?? (spec.feeds ? 900 : spec.isolated ? 60 : 1800)
        if (!useLocal) return regular
        const local = spec.localInterval ?? 15
        return spec.feeds ? Math.min(regular, local) : local
    }
    // The first sample can arrive after the initial frame. Further readings are
    // consumed at the local interval, independently of the HTTPS cache lifetime.
    readonly property bool warmed: useLocal && (Number.isFinite(snapshot.system?.cpu)
        || Number.isFinite(snapshot.network?.download) || Number.isFinite(snapshot.gpu?.gpu))
    readonly property string signature: !active || !operation ? "" : JSON.stringify([
        operation, instance.generation, instance.options, spec.source, spec.revision, month,
        service.settings.network, instance.network, useLocal, service.strings.language,
        instance.size, instance.style, service.settings.style])
    onSignatureChanged: {
        result = ({})
        next.stop()
        timeout.stop()
        worker.running = false
        if (signature) next.restart()
    }
    onWarmedChanged: if (warmed && signature) next.restart()
    Timer {
        id: next
        interval: 35
        onTriggered: {
            if (!request.signature) return
            if (worker.running) {
                worker.pending = true
                return
            }
            worker.pending = false
            worker.startedFor = request.signature
            worker.command = [request.service.program, "widget", request.operation,
                request.operation === "calendar" ? request.month : request.instance.key]
                .concat(request.custom ? ["--snapshot", "-"] : [])
            worker.running = true
            timeout.restart()
        }
    }
    Timer {
        id: timeout
        interval: 25000
        onTriggered: {
            worker.running = false
            request.result = {error: true}
        }
    }
    Timer {
        id: refresh
        running: !!request.signature && request.operation !== "calendar" && !worker.running
        interval: request.period * (request.service.savingPower ? 2000 : 1000)
        onTriggered: next.restart()
    }
    Process {
        id: worker
        property string startedFor: ""
        property bool pending: false
        stdinEnabled: true
        onStarted: if (request.custom) write(JSON.stringify(request.snapshot) + "\n")
        stdout: StdioCollector { waitForEnd: true }
        onExited: code => {
            timeout.stop()
            if (!request.signature) return
            if (startedFor !== request.signature) {
                next.restart()
                return
            }
            try {
                request.result = code === 0 ? JSON.parse(stdout.text) : {error: true}
            } catch (e) {
                request.result = {error: true}
            }
            if (pending) next.restart()
        }
    }
}
