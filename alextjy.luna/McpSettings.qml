pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Column {
    id: panel
    required property var preferences
    required property var strings
    readonly property string command: "omarchy-xp mcp --settings"
    readonly property string config: JSON.stringify({
        mcpServers: {"omarchy-xp": {command: Quickshell.env("HOME") + "/.local/bin/omarchy-xp", args: ["mcp", "--settings"]}}
    }, null, 2)
    spacing: Style.space(K1.inset)

    component Note: Text {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: enabled ? K1.muted : K1.disabled
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }

    component Access: Column {
        id: access
        required property string key
        required property string hint
        width: parent.width
        spacing: Style.space(K1.tight)
        SettingsCheck {
            id: checkbox
            width: parent.width
            checked: panel.preferences.ready && panel.preferences[access.key]
            text: panel.strings.t(access.key)
            Accessible.description: detail.text
            onPicked: next => panel.preferences.update({[access.key]: next})
        }
        Note {
            id: detail
            leftPadding: Style.space(K1.tight)
            text: panel.strings.t(access.hint)
        }
    }

    SettingsSection {
        title: panel.strings.t("mcpAccess")
        contentItem: Column {
            spacing: Style.space(K1.gap)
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
        contentItem: Column {
            spacing: Style.space(K1.gap)
            Note { text: panel.strings.t("mcpClientHint") }
            Note {
                padding: Style.space(K1.gap)
                color: K1.text
                text: panel.command
                font.family: K1.mono
                Rectangle {
                    anchors.fill: parent
                    z: -1
                    color: K1.paper
                    border.color: K1.field
                }
            }
            Flow {
                width: parent.width
                spacing: Style.space(K1.gap)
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
                color: K1.activeText
                text: panel.strings.t(copied.running ? copied.message : "mcpReconnectHint")
            }
        }
    }
}
