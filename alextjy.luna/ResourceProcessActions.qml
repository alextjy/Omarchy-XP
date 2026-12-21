pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell.Io
import qs.Commons
import "ResourceStats.js" as Stats
import "PythonHelper.js" as Helper

Column {
    id: actions
    required property var monitor
    required property var entry
    readonly property string identity: entry && !entry.members ? Stats.processId(entry) : ""
    readonly property bool available: !!identity && !!entry?.canSignal && !monitor.frozen && !job.running
        && feedback !== "exited"
    property string feedback: ""
    property string commandLine: ""
    property bool truncated: false
    spacing: Style.space(5)
    visible: !!entry?.canSignal
    onIdentityChanged: {
        prompt.close()
        feedback = ""
        commandLine = ""
        truncated = false
        fetch.restart()
    }
    onAvailableChanged: if (!available) prompt.close()
    Connections {
        target: actions.monitor
        function onFrozenChanged() {
            if (!actions.monitor.frozen && !actions.commandLine) fetch.restart()
        }
    }

    // Only resolve command lines for the selected process. Rapid keyboard
    // navigation coalesces into a single read, outside the sampling loop.
    Timer {
        id: fetch
        interval: 180
        onTriggered: {
            if (!actions.identity || !actions.entry?.mine || actions.monitor.frozen) return
            if (prompt.visible) return
            if (job.running) restart()
            else job.run("command")
        }
    }
    Process {
        id: job
        property string target: ""
        property string action: ""
        function run(request) {
            target = actions.identity
            action = request
            command = Helper.command(Qt.resolvedUrl("resource_monitor.py")).concat(
                request, String(actions.entry.pid), String(actions.entry.start))
            running = true
            timeout.restart()
        }
        function finish(result) {
            timeout.stop()
            if (target && target === actions.identity) {
                if (result.error) actions.feedback = result.error
                else if (action === "command") {
                    actions.commandLine = result.command
                    actions.truncated = result.truncated
                } else actions.feedback = "sent"
            }
            target = ""
        }
        stdout: StdioCollector { waitForEnd: true }
        onExited: code => {
            if (code || !Helper.readLine(stdout.text, "Luna process inspector", finish))
                finish({error: "requestFailed"})
        }
    }
    Timer {
        id: timeout
        interval: 3500
        onTriggered: {
            job.running = false
            job.finish({error: "requestFailed"})
        }
    }

    Row {
        width: parent.width
        spacing: Style.space(7)
        Repeater {
            model: ["quit", "forceQuit"]
            delegate: LunaButton {
                required property string modelData
                width: Math.floor((parent.width - parent.spacing) / 2)
                enabled: actions.available
                text: actions.monitor.t(modelData)
                onClicked: {
                    prompt.target = actions.identity
                    prompt.action = modelData
                    prompt.open()
                }
            }
        }
    }
    ResourceLabel {
        visible: !!actions.feedback
        width: parent.width
        color: actions.feedback === "sent" ? "#176232" : Stats.red
        text: visible ? actions.monitor.t(actions.feedback) : ""
    }
    Popup {
        id: prompt
        property string target: ""
        property string action: ""
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(Style.space(384), (parent?.width ?? 420) - Style.space(24))
        padding: Style.space(15)
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onOpened: cancel.forceActiveFocus(Qt.TabFocusReason)
        onClosed: if (actions.identity && !actions.commandLine && !actions.feedback) fetch.restart()
        background: Rectangle { color: "#ece9d8"; border.color: "#164696"; border.width: 2 }
        contentItem: Column {
            spacing: Style.space(16)
            ResourceLabel {
                id: question
                width: parent.width
                text: actions.monitor.t(prompt.action === "quit" ? "confirmQuit" : "confirmForceQuit")
                    .arg(actions.entry?.name ?? "").arg(actions.entry?.pid ?? "")
                wrapMode: Text.Wrap
                elide: Text.ElideNone
            }
            Row {
                anchors.right: parent.right
                spacing: Style.space(8)
                LunaButton {
                    text: prompt.action ? actions.monitor.t(prompt.action) : ""
                    width: Math.min(implicitWidth, (question.width - parent.spacing) / 2)
                    Accessible.description: question.text
                    onClicked: {
                        prompt.close()
                        if (actions.available && actions.identity === prompt.target) job.run(prompt.action)
                    }
                }
                LunaButton {
                    id: cancel
                    text: actions.monitor.strings.t("cancel")
                    primary: true
                    Accessible.description: question.text
                    onClicked: prompt.close()
                }
            }
        }
    }
}
