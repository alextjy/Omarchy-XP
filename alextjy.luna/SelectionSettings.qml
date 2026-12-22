pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "SelectionOptions.js" as Clip

Column {
    id: panel
    required property var host
    readonly property var options: host.selection
    readonly property var strings: host.strings
    spacing: Style.space(12)

    component Note: Text {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: "#384964"
    }

    SettingsSection {
        title: panel.strings.t("general")
        art: "pointer"
        contentItem: Column {
            spacing: Style.space(6)
            LunaCheck {
                width: parent.width
                text: panel.strings.t("clip.auto")
                checked: panel.options.automatic
                onPicked: next => panel.host.setSelection({automatic: next})
            }
            LunaCheck {
                width: parent.width
                text: panel.strings.t("clip.hold")
                checked: panel.options.hold
                enabled: panel.options.automatic && panel.options.items.includes("paste")
                onPicked: next => panel.host.setSelection({hold: next})
            }
            Note { text: panel.strings.t("clip.hint") }
            PreferenceChoice {
                caption: panel.strings.t("clip.engine")
                selection: panel.options.engine
                choices: Object.keys(Clip.engines).map(key => ({value: key, label: key}))
                onPicked: value => panel.host.setSelection({engine: value})
            }
            Note { text: panel.strings.t("clip.exclude") }
            ShelfField {
                id: excluded
                width: parent.width
                text: panel.options.excluded.join(", ")
                Accessible.name: panel.strings.t("clip.exclude")
                placeholderText: "kitty, org.mozilla.firefox"
                onEditingFinished: {
                    const ids = text.split(/[,，،]/).map(id => id.trim()).filter(Boolean)
                    if (ids.join(",") !== panel.options.excluded.join(","))
                        panel.host.setSelection({excluded: [...new Set(ids)]})
                }
                Keys.onEscapePressed: event => {
                    event.accepted = text !== panel.options.excluded.join(", ")
                    if (event.accepted) text = panel.options.excluded.join(", ")
                }
            }
        }
    }
    SettingsSection {
        title: panel.strings.t("clip.actions")
        art: "clipboard"
        contentItem: OrderedChecks {
            strings: panel.strings
            kinds: Clip.kinds(panel.options)
            items: panel.options.items
            label: key => Clip.title(key, panel.options, panel.strings)
            save: items => panel.host.setSelection({items})
        }
    }
    SettingsSection {
        title: panel.strings.t("clip.custom")
        art: "internet"
        contentItem: Column {
            spacing: Style.space(6)
            Note { text: panel.strings.t("clip.template") }
            ShelfField {
                id: site
                width: parent.width
                text: panel.options.template
                placeholderText: "https://en.wikipedia.org/wiki/Special:Search?search={text}"
                Accessible.name: panel.strings.t("clip.template")
                onAccepted: if (apply.enabled) apply.click()
                Keys.onEscapePressed: event => {
                    event.accepted = text !== panel.options.template
                    if (event.accepted) text = panel.options.template
                }
            }
            LunaButton {
                id: apply
                text: panel.strings.t("omarchy.apply")
                enabled: site.text.trim() !== panel.options.template && (!site.text.trim() || Clip.validTemplate(site.text.trim()))
                onClicked: panel.host.setSelection({template: site.text.trim()})
            }
        }
    }
    SettingsSection {
        title: panel.strings.t("clip.local")
        art: "editor"
        contentItem: Column {
            spacing: Style.space(6)
            Note { text: panel.strings.t("clip.localHint").arg(I18n.configHome + "/omarchy/luna-actions") }
            ShelfField {
                id: names
                readonly property string saved: panel.options.local.join(", ")
                readonly property var entries: text.split(/[,，،]/).map(name => name.trim()).filter(Boolean)
                readonly property bool valid: Clip.localNames(entries).length === entries.length
                width: parent.width
                text: saved
                placeholderText: "unique-lines, word-count"
                Accessible.name: panel.strings.t("clip.local")
                onAccepted: if (saveNames.enabled) saveNames.click()
                Keys.onEscapePressed: event => {
                    event.accepted = text !== saved
                    if (event.accepted) text = Qt.binding(() => names.saved)
                }
            }
            Note {
                visible: !names.valid
                color: "#a70000"
                text: panel.strings.t("clip.localInvalid").arg(Clip.maxLocal)
            }
            LunaButton {
                id: saveNames
                text: panel.strings.t("omarchy.apply")
                enabled: names.valid && names.entries.join(", ") !== names.saved
                onClicked: panel.host.setSelection({local: names.entries})
            }
        }
    }
}
