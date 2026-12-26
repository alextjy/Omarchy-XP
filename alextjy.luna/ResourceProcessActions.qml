pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell.Io
import qs.Commons
import "ResourceStats.js" as Stats
import "PythonHelper.js" as Helper
import "../k1/qml/Tokens.js" as K1

Column {
    id: actions
    required property var monitor
    required property var entry
    readonly property string identity: entry && !entry.members ? Stats.processId(entry) : ""
    readonly property bool available: !!identity && !!entry?.canSignal && !monitor.frozen && !job.request
        && feedback !== "exited"
    property string feedback: ""
    property var details: null
    readonly property string commandLine: details?.command ?? ""
    readonly property bool truncated: !!details?.truncated
    spacing: Style.space(K1.tight)
    visible: !!entry?.canSignal
    onIdentityChanged: {
        prompt.close()
        feedback = ""
        details = null
        if (fetch.running) fetch.restart()
    }
    onAvailableChanged: if (!available) prompt.close()

    // Only resolve command lines for the selected process. Rapid keyboard
    // navigation coalesces into a single read, outside the sampling loop.
    Timer {
        id: fetch
        interval: 180
        running: !!actions.identity && !!actions.entry?.mine && !actions.monitor.frozen
            && !actions.details && !actions.feedback && !job.request && !prompt.visible
        onTriggered: job.run({action: "command", target: actions.identity})
    }
    CommandProcess {
        id: job
        property var request: null
        function run(operation) {
            if (request || !operation || operation.target !== actions.identity || actions.monitor.frozen) return
            request = operation
            command = Helper.command(Qt.resolvedUrl("resource_monitor.py")).concat(
                operation.action, String(actions.entry.pid), String(actions.entry.start))
            running = true
        }
        function publish(result) {
            if (result.error) actions.feedback = result.error
            else if (request.action === "command") actions.details = result
            else actions.feedback = "sent"
        }
        stdout: StdioCollector { waitForEnd: true }
        onCompleted: (code, crashed) => {
            if (request.target === actions.identity && !(request.action === "command" && actions.monitor.frozen)) {
                if (request.expired || code || crashed || !Helper.readLine(stdout.text, "Luna process inspector", publish))
                    actions.feedback = "requestFailed"
            }
            request = null
        }
    }
    Timer {
        id: timeout
        interval: 3500
        running: !!job.request && !job.request.expired
        onTriggered: {
            // Hold the slot until exit so a late reply cannot finish the next request.
            job.request = Object.assign({}, job.request, {expired: true})
            job.running = false
        }
    }

    Row {
        width: parent.width
        spacing: Style.space(K1.gap)
        Repeater {
            model: ["quit", "forceQuit"]
            delegate: LunaButton {
                required property string modelData
                width: Math.floor((parent.width - parent.spacing) / 2)
                enabled: actions.available
                text: actions.monitor.t(modelData)
                Accessible.description: actions.entry ? actions.entry.name + " · PID " + actions.entry.pid : ""
                onClicked: {
                    prompt.request = {target: actions.identity, action: modelData}
                    prompt.open()
                }
            }
        }
    }
    ResourceLabel {
        visible: !!actions.feedback
        width: parent.width
        color: actions.feedback === "sent" ? K1.success : Stats.red
        text: visible ? actions.monitor.t(actions.feedback) : ""
        Accessible.role: Accessible.StatusBar
        Accessible.name: text
    }
    Popup {
        id: prompt
        property var request: null
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(Style.space(384), (parent?.width ?? 420) - Style.space(24))
        padding: Style.space(K1.group)
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onOpened: cancel.forceActiveFocus(Qt.TabFocusReason)
        onClosed: request = null
        background: Rectangle { color: K1.dialog; border.color: K1.accent; border.width: 2 }
        contentItem: Column {
            // The popup's visual item already exposes the dialog role.
            Binding {
                target: prompt.contentItem.parent
                property: "Accessible.name"
                value: question.text
            }
            spacing: Style.space(K1.group)
            ResourceLabel {
                id: question
                width: parent.width
                text: actions.monitor.t(prompt.request?.action === "quit" ? "confirmQuit" : "confirmForceQuit")
                    .arg(actions.entry?.name ?? "").arg(actions.entry?.pid ?? "")
                wrapMode: Text.Wrap
                elide: Text.ElideNone
            }
            Row {
                anchors.right: parent.right
                spacing: Style.space(K1.gap)
                LunaButton {
                    text: prompt.request ? actions.monitor.t(prompt.request.action) : ""
                    width: Math.min(implicitWidth, (question.width - parent.spacing) / 2)
                    Accessible.description: question.text
                    onClicked: {
                        const request = prompt.request
                        prompt.close()
                        if (actions.available) job.run(request)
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
