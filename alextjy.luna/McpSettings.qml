pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons

Column {
    id: panel
    required property var preferences
    required property var strings
    readonly property string command: "omarchy-xp mcp --settings"
    readonly property string config: JSON.stringify({
        mcpServers: {"omarchy-xp": {command: Quickshell.env("HOME") + "/.local/bin/omarchy-xp", args: ["mcp", "--settings"]}}
    }, null, 2)
    spacing: Style.space(12)

    component Note: Text {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: enabled ? "#424239" : "#77776d"
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }

    component Access: Column {
        id: access
        required property string key
        required property string hint
        width: parent.width
        spacing: Style.space(2)
        LunaCheck {
            id: checkbox
            width: parent.width
            checked: panel.preferences.ready && panel.preferences[access.key]
            text: panel.strings.t(access.key)
            Accessible.description: detail.text
            onPicked: next => panel.preferences.update({[access.key]: next})
        }
        Note {
            id: detail
            leftPadding: checkbox.indicator.width + checkbox.spacing
            text: panel.strings.t(access.hint)
        }
    }

    SettingsSection {
        title: panel.strings.t("mcpAccess")
        art: "computer"
        contentItem: Column {
            spacing: Style.space(10)
            enabled: panel.preferences.ready
            Access { key: "mcpEnabled"; hint: panel.preferences.ready ? "mcpReadHint" : "settingsError" }
            Access {
                enabled: panel.preferences.mcpEnabled
                key: "mcpThemeWrite"
                hint: "mcpThemeHint"
            }
            Access {
                enabled: panel.preferences.mcpEnabled
                key: "mcpSystemWrite"
                hint: "mcpSystemHint"
            }
        }
    }

    SettingsSection {
        title: panel.strings.t("mcpClient")
        art: "clipboard"
        contentItem: Column {
            spacing: Style.space(9)
            Note { text: panel.strings.t("mcpClientHint") }
            Note {
                padding: Style.space(8)
                color: "black"
                text: panel.command
                Rectangle {
                    anchors.fill: parent
                    z: -1
                    color: "white"
                    border.color: "#7f9db9"
                }
            }
            Flow {
                width: parent.width
                spacing: Style.space(7)
                LunaButton {
                    width: Math.min(implicitWidth, parent.width)
                    text: panel.strings.t("mcpCopyConfig")
                    onClicked: {
                        Quickshell.clipboardText = panel.config
                        copied.message = "mcpConfigCopied"
                        copied.restart()
                    }
                }
                LunaButton {
                    width: Math.min(implicitWidth, parent.width)
                    text: panel.strings.t("mcpCopyCommand")
                    onClicked: {
                        Quickshell.clipboardText = panel.command
                        copied.message = "mcpCommandCopied"
                        copied.restart()
                    }
                }
            }
            Timer { id: copied; property string message; interval: 2000 }
            Note {
                color: "#153f91"
                text: panel.strings.t(copied.running ? copied.message : "mcpReconnectHint")
            }
        }
    }
}
