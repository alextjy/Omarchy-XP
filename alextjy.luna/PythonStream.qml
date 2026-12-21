import QtQml
import Quickshell.Io

// The owning loader controls the lifetime. Between attempts the timer is
// the only reason to stay stopped, including when launch itself failed.
Process {
    signal interrupted()
    stdinEnabled: true
    running: !retry.running
    readonly property Timer retry: Timer { interval: 5000 }
    onRunningChanged: if (!running) {
        retry.start()
        interrupted()
    }
}
