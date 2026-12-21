import QtQml

// The taskbar keeps sampling while the viewer is paused. A basic sample
// cannot replace a frozen process table when the user resumes.
QtObject {
    required property var latest
    property var snapshot: null
    readonly property string phase: snapshot?.phase ?? "live"
    readonly property var reading: snapshot?.reading ?? latest

    function togglePause() {
        if (!reading.details) return
        snapshot = {phase: phase === "paused" ? "resuming" : "paused", reading}
    }

    onLatestChanged: {
        if (phase === "resuming" && (latest.details || latest.time == null)) snapshot = null
    }
}
