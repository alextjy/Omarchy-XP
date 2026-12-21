pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell.Hyprland
import qs.Commons
import "InputOptions.js" as Inputs
import "TouchOptions.js" as Touch

RuleEditor {
    id: page
    required property bool shortcut
    section: shortcut ? "shortcuts" : "rules"
    readonly property var sources: preferences.inputStatus.sources
    readonly property var apps: {
        const ids = Hyprland.toplevels.values.map(item => item.wayland?.appId || item.lastIpcObject?.class)
        return Array.from(new Set(ids.filter(id => id && Touch.validApp(id)))).sort()
    }
    spacing: Style.space(availableHeight < Style.space(450) ? 5 : 8)

    function name(rule) {
        if (rule.kind === "chord") return Touch.chord(rule.mods, Touch.keyName(rule.key, strings))
        return rule.match ?? rule.mods
    }

    function sourceName(id) {
        if (!Inputs.sourceId(id)) return strings.t("input." + id)
        return sources.find(item => item.value === id)?.label ?? strings.t("inputMissing").arg(id.slice(id.indexOf(":") + 1))
    }

    component LabelText: Text {
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: "black"
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    component Field: Row {
        required property string caption
        width: page.width
        height: Style.space(24)
        spacing: Style.space(6)
        readonly property int spaceLeft: width - label.width - spacing
        LabelText {
            id: label
            Accessible.ignored: true
            width: Math.min(page.width * 0.26, Style.space(100))
            height: parent.height
            text: page.strings.t(parent.caption)
        }
    }

    LunaCheck {
        width: page.width
        text: page.strings.t("input.enabled")
        checked: page.preferences.inputOptions.enabled
        onPicked: next => page.preferences.setInputOptions({enabled: next})
    }
    RuleList {
        editor: page
        tableHeight: Math.max(Style.space(80), Math.min(Style.space(176), page.availableHeight - Style.space(330)))
        headings: [page.shortcut ? "touchInput" : "inputScope", page.shortcut ? "sendKeys" : "inputMatch", "inputSource"]
        fields: rule => [page.strings.t("input." + rule.kind), page.name(rule), page.sourceName(rule.source)]
    }
    Rectangle { width: page.width; height: 1; color: "#cbc8b8" }
    Field {
        id: kindRow
        caption: page.shortcut ? "touchInput" : "inputScope"
        InputPicker {
            width: kindRow.spaceLeft
            Accessible.name: page.strings.t(kindRow.caption)
            selection: page.draft.kind
            options: Inputs.choices(page.shortcut ? Inputs.triggers : Inputs.scopes, page.strings)
            onChanged: kind => {
                if (kind === page.draft.kind) return
                if (page.shortcut) page.edit({kind, mods: page.draft.mods || "Ctrl"})
                else page.edit({kind, match: "", punctuation: false, top: "system"})
            }
        }
    }
    Field {
        id: matchRow
        visible: !page.shortcut
        caption: "inputMatch"
        TextField {
            width: matchRow.spaceLeft - (runningApps.visible ? runningApps.width + matchRow.spacing : 0)
            height: matchRow.height
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            color: "black"
            padding: Style.space(4)
            maximumLength: 192
            Accessible.name: page.strings.t("inputMatch")
            Accessible.description: placeholderText
            placeholderText: page.shortcut ? "" : page.strings.t("inputExample." + page.draft.kind)
            text: page.draft.match ?? ""
            onTextEdited: page.edit({match: text})
            background: Rectangle { color: "white"; border.color: parent.activeFocus ? "#316ac5" : "#7f9db9" }
        }
        InputPicker {
            id: runningApps
            visible: page.draft.kind === "app" && page.apps.length > 0
            width: matchRow.spaceLeft * 0.44
            Accessible.name: page.strings.t("chooseApp")
            selection: page.apps.includes(page.draft.match) ? page.draft.match : ""
            options: [{value: "", label: page.strings.t("chooseApp")}].concat(page.apps)
            onChanged: app => page.edit({match: app})
        }
    }
    Field {
        id: keyRow
        visible: page.shortcut
        caption: "sendKeys"
        InputPicker {
            width: record.visible ? Math.round((keyRow.spaceLeft - record.width) * 0.56) : keyRow.spaceLeft
            Accessible.name: page.strings.t("inputModifiers")
            selection: page.draft.mods ?? ""
            options: Touch.modifiers.filter(mod => !!mod || record.visible)
                .map(mod => ({value: mod, label: mod || page.strings.t("noModifiers")}))
            onChanged: mods => page.edit({mods})
        }
        InputPicker {
            visible: record.visible
            width: Math.round((keyRow.spaceLeft - record.width) * 0.44) - keyRow.spacing * 2
            Accessible.name: page.strings.t("touchKeyboard")
            selection: page.draft.key ?? ""
            options: Touch.keyChoices(page.strings)
            onChanged: key => page.edit({key})
        }
        RecordKey {
            id: record
            contextLabel: page.strings.t(keyRow.caption)
            strings: page.strings
            visible: page.draft.kind === "chord"
            onCaptured: (mods, key) => page.edit({mods, key})
        }
    }
    Field {
        id: sourceRow
        caption: "inputSource"
        InputPicker {
            width: sourceRow.spaceLeft
            Accessible.name: page.strings.t("inputSource")
            selection: page.draft.source
            options: Inputs.sourceChoices(page.sources, page.strings, page.shortcut, page.draft.source)
            onChanged: source => page.edit({source})
        }
    }
    Field {
        id: modeRow
        visible: page.draft.kind === "app"
        caption: "inputTop"
        InputPicker {
            width: modeRow.spaceLeft
            Accessible.name: page.strings.t("inputTop")
            selection: page.draft.top ?? "system"
            options: Inputs.choices(Inputs.modes, page.strings)
            onChanged: top => page.edit({top})
        }
    }
    LunaCheck {
        visible: modeRow.visible
        width: page.width
        text: page.strings.t("inputPunctuation")
        checked: page.draft.punctuation ?? false
        onPicked: next => page.edit({punctuation: next})
    }
    Row {
        spacing: Style.space(6)
        LunaButton {
            text: page.strings.t("saveTouch")
            enabled: page.canSave
            primary: enabled
            onClicked: page.save()
        }
        LunaButton {
            text: page.strings.t("cancel")
            enabled: page.canCancel
            onClicked: page.cancel()
        }
    }
    LabelText {
        width: page.width
        wrapMode: Text.Wrap
        color: page.problem ? "#aa1500" : "#464638"
        Accessible.role: page.problem ? Accessible.AlertMessage : Accessible.StaticText
        Accessible.name: text
        text: page.strings.t(page.problem || "inputHint." + page.draft.kind)
    }
}
