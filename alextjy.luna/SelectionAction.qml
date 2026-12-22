pragma ComponentBehavior: Bound
import QtQuick
import Quickshell.Io
import "PythonHelper.js" as Helper

// A fresh worker owns each invocation. Only the status survives completion.
Loader {
    id: job
    property string revision
    property string name
    property string input
    property var status: ({error: "cancelled"})
    signal copied(string text)
    signal failed(string reason)
    active: false
    visible: false

    function start(token, action, text) {
        cancel()
        revision = token
        name = action
        input = text
        status = {pending: true}
        active = true
    }

    function cancel() {
        if (!active) return
        status = {error: "cancelled"}
        active = false
        input = ""
    }

    sourceComponent: Item {
        id: run
        Component.onDestruction: worker.running = false

        function finish(reply) {
            if (job.item !== run || !job.active) return
            const ok = typeof reply?.text === "string" && reply.text.length > 0
            const reason = reply?.error ?? "failed"
            job.status = ok ? {copied: true} : {error: reason}
            job.input = ""
            job.active = false
            if (ok) job.copied(reply.text)
            else job.failed(reason)
        }

        Timer {
            running: true
            interval: 4500
            onTriggered: run.finish({error: "timeout"})
        }
        CommandProcess {
            id: worker
            command: Helper.command(Qt.resolvedUrl("selection_action.py")).concat(job.name)
            stdinEnabled: true
            running: true
            onStarted: {
                if (job.item !== run) return
                write(job.input)
                stdinEnabled = false
                job.input = ""
            }
            stdout: StdioCollector {
                waitForEnd: true
                onStreamFinished: {
                    let reply = null
                    if (text) Helper.readLine(text, "Luna selection action", data => reply = data)
                    run.finish(reply)
                }
            }
            onCompleted: (code, crashed) => {
                if (code || crashed) run.finish(null)
            }
        }
    }
}
