pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons

Column {
    id: panel
    required property var strings
    readonly property string installDir: Quickshell.env("HOME") + "/.config/omarchy/themes/omarchy-xp"
    readonly property string language: strings.requestedLanguage
    property string report: ""
    property string status: "reportRunning"
    spacing: Style.space(12)

    FileView {
        id: release
        path: panel.installDir + "/VERSION"
        printErrors: false
    }
    FileView {
        id: manifest
        path: Qt.resolvedUrl("manifest.json")
        printErrors: false
    }

    function handleKey(event, scroll) {
        if (event.modifiers) return false
        const limit = Math.max(0, scroll.contentHeight - scroll.height)
        switch (event.key) {
        case Qt.Key_F5:
            if (!event.isAutoRepeat) refresh()
            break
        case Qt.Key_Home: scroll.contentY = 0; break
        case Qt.Key_End: scroll.contentY = limit; break
        case Qt.Key_PageDown: scroll.contentY = Math.min(limit, scroll.contentY + scroll.height); break
        case Qt.Key_PageUp: scroll.contentY = Math.max(0, scroll.contentY - scroll.height); break
        default: return false
        }
        return true
    }

    function refresh() {
        if (request.active) return
        copied.stop()
        report = ""
        status = "reportRunning"
        request.active = true
    }

    function finish(message, text = "") {
        request.active = false
        report = text
        status = message
    }

    // A request owns its process so late output cannot replace a newer translation.
    onLanguageChanged: {
        request.active = false
        Qt.callLater(refresh)
    }
    Component.onCompleted: Qt.callLater(refresh)

    Loader {
        id: request
        active: false
        sourceComponent: Item {
            id: run
            Component.onDestruction: doctor.running = false

            function checkStart() {
                if (request.item === run && !doctor.running) panel.finish("reportError")
            }
            Timer {
                interval: 15000
                running: true
                onTriggered: panel.finish("reportTimeout")
            }
            Process {
                id: doctor
                command: [panel.installDir + "/luna", "doctor", "--json"]
                running: true
                // Failed launches do not emit exited.
                onRunningChanged: if (!running) Qt.callLater(run.checkStart)
                stdout: StdioCollector { waitForEnd: true }
                onExited: {
                    if (request.item !== run) return
                    // Failed checks can return a complete report with a nonzero exit code.
                    let result
                    try {
                        result = JSON.parse(stdout.text)
                    } catch (error) {
                        panel.finish("reportError")
                        return
                    }
                    if (typeof result?.ok !== "boolean" || typeof result.text !== "string" || !result.text.trim()) {
                        panel.finish("reportError")
                        return
                    }
                    panel.finish(result.ok ? "reportOk" : "reportIssues", result.text)
                }
            }
        }
    }

    component Label: Text {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        font.family: Style.font.family
        font.pixelSize: Style.font.body
    }

    SettingsSection {
        title: panel.strings.t("aboutVersion")
        art: "omarchy"
        contentItem: Text {
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            font.bold: true
            padding: Style.space(7)
            text: {
                let version
                try {
                    version = release.text().trim() || JSON.parse(manifest.text()).version
                } catch (error) {
                    version = ""
                }
                return "Omarchy XP · Luna " + (version || "—")
            }
        }
    }

    SettingsSection {
        title: panel.strings.t("diagnostics")
        contentItem: Column {
            spacing: Style.space(9)
            Flow {
                width: parent.width
                spacing: Style.space(7)
                LunaButton {
                    width: Math.min(implicitWidth, parent.width)
                    text: panel.strings.t("refreshReport")
                    enabled: !request.active
                    Accessible.description: "F5"
                    onClicked: panel.refresh()
                }
                LunaButton {
                    width: Math.min(implicitWidth, parent.width)
                    text: panel.strings.t("copyReport")
                    enabled: !!panel.report
                    onClicked: {
                        Quickshell.clipboardText = panel.report
                        copied.restart()
                    }
                }
            }
            Timer { id: copied; interval: 2000 }
            Label {
                text: panel.strings.t(copied.running ? "reportCopied" : panel.status)
                color: copied.running || request.active || panel.status === "reportOk" ? "#153f91" : "#923300"
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
            Label {
                visible: !!panel.report
                text: panel.report
                padding: Style.space(9)
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                Rectangle {
                    anchors.fill: parent
                    z: -1
                    color: "white"
                    border.color: "#7f9db9"
                }
            }
        }
    }
}
