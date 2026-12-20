pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell.Io
import qs.Commons
import "PythonHelper.js" as Helper

Item {
    id: control
    required property var host
    required property string page
    property string hint: ""
    property var snapshot: null
    property var job: null
    property string error: ""
    property bool applied: false
    readonly property bool active: visible && !!Window.window?.visible
    readonly property bool busy: job !== null
    readonly property bool ready: active && !busy && !confirm.visible
    signal completed(string action, string added)

    width: parent.width
    implicitHeight: Math.max(message.implicitHeight, refreshButton.height)
    onActiveChanged: {
        if (active) Qt.callLater(refresh)
        else {
            confirm.close()
            snapshot = null
            // A write already authorized by the user must finish.
            if (job) job.cancelled = true
            if (job?.action === "read") worker.running = false
        }
    }
    Component.onCompleted: if (active) Qt.callLater(refresh)

    function refresh() {
        if (!ready) return
        applied = false
        error = ""
        start({action: "read"})
    }

    function request(operation, question = "", subject = "", accept = "omarchy.apply") {
        if (!ready) return
        if (!question) {
            start(operation)
            return
        }
        confirm.operation = operation
        confirm.question = question
        confirm.subject = subject
        confirm.accept = accept
        confirm.open()
    }

    function start(operation) {
        job = operation
        worker.command = Helper.command(Qt.resolvedUrl("omarchy_control.py"))
            .concat(JSON.stringify(Object.assign({page}, operation)))
        worker.running = true
    }

    function finish(reply) {
        if (!job) return
        const {action, key, cancelled} = job
        job = null
        if (!active) return
        if (cancelled) {
            Qt.callLater(refresh)
            return
        }
        error = reply.error ?? ""
        if (action === "read" || page === "plugins") {
            snapshot = reply.data ?? null
            if (!snapshot && !error) error = "invalid"
        } else if (action === "set") {
            snapshot = Object.assign({}, snapshot, {[key]: reply.value ?? null})
            if (!reply.value && !error) error = "invalid"
        }
        applied = action !== "read" && !error
        if (applied) completed(action, reply.added ?? "")
        else if (error && action !== "read") refreshButton.forceActiveFocus(Qt.TabFocusReason)
    }

    Process {
        id: worker
        stdout: StdioCollector { waitForEnd: true }
        // A launch failure changes running without emitting exited.
        onRunningChanged: if (!running) Qt.callLater(checkStart, control.job)
        function checkStart(operation) {
            if (!running && operation === control.job) control.finish({error: "failed"})
        }
        onExited: code => {
            let reply
            try {
                if (code === 0) reply = JSON.parse(stdout.text)
            } catch (error) {}
            control.finish(reply ?? {error: "failed"})
        }
    }

    LunaButton {
        id: refreshButton
        width: Math.min(implicitWidth, parent.width)
        enabled: control.ready
        anchors.verticalCenter: parent.verticalCenter
        text: control.host.strings.t("refreshReport")
        onClicked: control.refresh()
    }
    Text {
        id: message
        anchors { left: refreshButton.right; leftMargin: Style.space(9); right: parent.right; verticalCenter: parent.verticalCenter }
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: control.busy || !control.error ? "#3e567d" : "#aa1500"
        text: {
            if (control.busy) return control.host.strings.t(control.job.action === "read"
                ? "omarchy.reading" : "omarchy.running")
            if (control.error) return control.host.strings.t("omarchy." + control.error)
            if (control.applied) return control.host.strings.t("omarchy.done")
            return control.hint
        }
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }

    Popup {
        id: confirm
        property var operation
        property string question
        property string subject
        property string accept
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(Style.space(406), Math.max(0, (parent?.width ?? 0) - Style.space(14)))
        padding: Style.space(14)
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            color: "#ece9d8"
            border.color: "#0054e3"
            border.width: 2
            radius: 4
        }
        onOpened: {
            explanation.contentY = 0
            cancelButton.forceActiveFocus(Qt.TabFocusReason)
        }
        contentItem: Column {
            spacing: Style.space(12)
            Keys.onUpPressed: promptBar.decrease()
            Keys.onDownPressed: promptBar.increase()
            Keys.onPressed: event => {
                if (event.key !== Qt.Key_PageUp && event.key !== Qt.Key_PageDown) return
                const step = event.key === Qt.Key_PageUp ? -explanation.height : explanation.height
                const limit = explanation.contentHeight - explanation.height
                explanation.contentY = Math.max(0, Math.min(limit, explanation.contentY + step))
                event.accepted = true
            }
            Flickable {
                id: explanation
                width: parent.width
                height: Math.min(contentHeight, Math.max(Style.space(45),
                    (confirm.parent?.height ?? 0) - cancelButton.height - Style.space(56)))
                contentHeight: prompt.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: LunaScrollBar { id: promptBar }
                Text {
                    id: prompt
                    width: explanation.width - (promptBar.visible ? promptBar.width + Style.space(4) : 0)
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    font.family: Style.font.family
                    font.pixelSize: Style.font.body
                    color: "black"
                    text: confirm.question ? control.host.strings.t("omarchy." + confirm.question).arg(confirm.subject) : ""
                }
            }
            Row {
                id: buttons
                readonly property real buttonWidth: (parent.width - spacing) / 2
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Style.space(8)
                LunaButton {
                    id: acceptButton
                    width: Math.min(implicitWidth, buttons.buttonWidth)
                    text: control.host.strings.t(confirm.accept)
                    Accessible.description: prompt.text
                    KeyNavigation.backtab: cancelButton
                    onClicked: {
                        const confirmed = Object.assign({}, confirm.operation, {confirmed: true})
                        confirm.close()
                        if (control.active && !control.busy) control.start(confirmed)
                    }
                }
                LunaButton {
                    id: cancelButton
                    width: Math.min(implicitWidth, buttons.buttonWidth)
                    text: control.host.strings.t("cancel")
                    primary: true
                    Accessible.description: prompt.text
                    KeyNavigation.tab: acceptButton
                    onClicked: confirm.close()
                }
            }
        }
    }
}
