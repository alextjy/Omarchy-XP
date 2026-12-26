pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Column {
    id: panel
    required property var strings
    readonly property string installDir: Quickshell.env("HOME") + "/.config/omarchy/themes/omarchy-xp"
    readonly property string language: strings.requestedLanguage
    property string report: ""
    property string status: "reportRunning"
    spacing: Style.space(K1.inset)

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
        showHeading: false
        contentItem: Column {
            spacing: Style.space(K1.gap)
            topPadding: Style.space(K1.inset)
            Image {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Style.space(64)
                height: width
                source: "art/omarchy.png"
                mipmap: true
            }
            Label {
                horizontalAlignment: Text.AlignHCenter
                color: K1.ink
                font.pixelSize: Style.space(K1.heading)
                font.weight: Font.DemiBold
                Accessible.role: Accessible.StaticText
                Accessible.name: text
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
    }

    SettingsSection {
        title: panel.strings.t("diagnostics")
        contentItem: Column {
            spacing: Style.space(K1.gap)
            Flow {
                width: parent.width
                spacing: Style.space(K1.gap)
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
                color: copied.running || request.active || panel.status === "reportOk" ? K1.activeText : K1.danger
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
            Label {
                visible: !!panel.report
                text: panel.report
                color: K1.text
                font.family: K1.mono
                font.pixelSize: Style.space(K1.small)
                padding: Style.space(K1.gap)
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                Rectangle {
                    anchors.fill: parent
                    z: -1
                    color: K1.paper
                    border.color: K1.field
                }
            }
        }
    }
}
