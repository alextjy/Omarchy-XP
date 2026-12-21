import Quickshell.Io

// A failed exec emits runningChanged(false) without started or exited.
// Give one-shot callers exactly one completion, including that case.
Process {
    signal completed(int code, bool crashed)
    property bool launched: false
    onStarted: launched = true
    onRunningChanged: if (!running) {
        if (launched) launched = false
        else completed(-1, true)
    }
    onExited: (code, status) => completed(code, status !== 0)
}
