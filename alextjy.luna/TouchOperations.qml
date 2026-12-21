pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell
import Quickshell.Hyprland
import qs.Commons
import "TouchOptions.js" as Touch
import "ApplicationSearch.js" as Applications

RuleEditor {
    id: page
    required property Flickable viewport
    availableHeight: viewport.height
    section: "touchRules"
    readonly property bool compact: availableHeight < Style.space(440)
    readonly property bool keyboard: draft.device === "touchKeyboard"
    readonly property var shortcut: Touch.parseChord(draft.value)
    readonly property string group: Touch.category(draft.action)
    readonly property var appIds: {
        const ids = Hyprland.toplevels.values.map(item => item.lastIpcObject?.class || item.wayland?.appId)
        for (const rule of rules) ids.push(rule.app)
        return Array.from(new Set(ids.filter(id => id && Touch.validApp(id)))).sort()
    }
    readonly property var appChoices: draft.action === "launchApp"
        ? DesktopEntries.applications.values.filter(entry => !entry.noDisplay && entry.name)
            .map(entry => ({value: entry.id, label: Applications.displayName(entry, strings)}))
            .sort((a, b) => a.label.localeCompare(b.label))
        : []
    spacing: Style.space(compact ? 4 : 8)
    onNewRuleChanged: if (!selection) sample.play()

    function selectMouse() {
        const index = rules.findIndex(rule => rule.device === "touchMouse")
        select(index, Touch.create("touchMouse", "sideButton", "navBack"))
    }

    function changeAction(action) {
        const focusPointer = !["passThrough", "hyperKey"].includes(action) && draft.focusPointer
        edit({action, focusPointer, value: action === "sendKeys" ? "Ctrl+T" : ""})
    }

    function choices(ids) {
        return ids.map(id => ({value: id, label: strings.t(id === "start" ? "openStart" : id)}))
    }

    function triggerName(rule) {
        if (rule.device === "touchKeyboard") return Touch.keyName(rule.trigger, strings)
        const separator = strings.baseLanguage === "zh" ? "" : " · "
        const device = rule.device.startsWith("pad") ? strings.t(rule.device) + separator : ""
        return device + strings.t(Touch.physicalTrigger(rule.trigger, preferences.windows.invert))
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
        readonly property int first: Math.round(spaceLeft * 0.41)
        readonly property int second: spaceLeft - first - spacing
        LabelText {
            id: label
            Accessible.ignored: true
            width: Math.min(Style.space(86), page.width * 0.23)
            height: parent.height
            text: page.strings.t(parent.caption)
        }
    }

    component Modifiers: InputPicker {
        options: Touch.modifiers.map(mod => ({value: mod, label: mod || page.strings.t("noModifiers")}))
    }

    LunaCheck {
        width: page.width
        text: page.strings.t("touchEnabled")
        checked: page.preferences.touchEnabled
        onPicked: next => page.preferences.update({touchEnabled: next})
    }

    RuleList {
        editor: page
        tableHeight: Math.max(Style.space(78), Math.min(Style.space(155),
            page.availableHeight - preview.height - Style.space(page.compact ? 278 : 322)))
        headings: ["touchInput", "touchAction", "touchScope"]
        fields: rule => [Touch.chord(rule.mods, page.triggerName(rule)), Touch.actionName(rule, page.strings, DesktopEntries),
                         rule.app || page.strings.t("allApps")]
    }

    Rectangle {
        id: preview
        width: page.width
        readonly property int stageHeight: Style.space(page.compact ? 76 : 96)
        readonly property bool stacked: replay.visible && sample.implicitWidth + replay.width + Style.space(12) > width
        height: stageHeight + (stacked ? replay.height : 0)
        radius: Style.space(4)
        border.color: "#b5cbe6"
        gradient: Gradient {
            GradientStop { position: 0; color: "#e8f2ff" }
            GradientStop { position: 1; color: "#f7fbff" }
        }
        readonly property string caption: page.triggerName(page.draft)
        readonly property string timing: sample.holding
            ? page.strings.t("unit.milliseconds").arg(I18n.formatNumber(sample.holdTime)) : ""
        readonly property int spaceLeft: Math.max(1, width - (replay.visible && !stacked ? replay.width : 0) - Style.space(12))
        Row {
            x: Math.min((parent.width - width) / 2, preview.spaceLeft - width + Style.space(6))
            y: Math.round((preview.stageHeight - height) / 2)
            spacing: Style.space(16)
            TriggerPreview {
                id: sample
                viewport: page.viewport
                width: Math.min(implicitWidth, preview.spaceLeft)
                height: preview.stageHeight - Style.space(14)
                trigger: Touch.physicalTrigger(page.draft.trigger, page.preferences.windows.invert)
                fingers: Touch.fingerCount(page.draft.device)
                modifiers: page.draft.mods
                compactKeys: preview.width < Style.space(514)
                keyLabel: page.keyboard ? page.triggerName(page.draft) : ""
                holdTime: page.preferences.windows.holdTime
                Accessible.role: Accessible.Button
                Accessible.ignored: !canPlay
                Accessible.onPressAction: play()
                Accessible.name: Touch.chord(modifiers, preview.caption) + (holding ? " · " + preview.timing : "")
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                visible: !page.keyboard && sample.width + parent.spacing + implicitWidth <= preview.spaceLeft
                spacing: Style.space(3)
                LabelText {
                    text: preview.caption
                    font.bold: true
                    color: "#153f91"
                    Accessible.ignored: true
                }
                LabelText {
                    visible: sample.holding
                    text: preview.timing
                    color: "#42628e"
                    Accessible.ignored: true
                }
            }
        }
        AbstractButton {
            id: replay
            x: preview.stacked ? (preview.width - width) / 2 : preview.width - width
            y: preview.stacked ? preview.stageHeight : (preview.height - height) / 2
            visible: !Style.reduceMotion
            text: page.strings.t("replayTrigger")
            Accessible.name: text
            Accessible.onPressAction: if (enabled && visible) click()
            hoverEnabled: true
            focusPolicy: Qt.StrongFocus
            padding: Style.space(12)
            verticalPadding: Style.space(preview.stacked ? 5 : 12)
            onClicked: sample.play()
            Keys.onReturnPressed: click()
            contentItem: LabelText {
                text: replay.text
                Accessible.ignored: true
                font.underline: replay.hovered || replay.visualFocus
                color: replay.down ? "#0a246a" : "#164db2"
                LunaFocus { anchors.fill: parent; anchors.margins: -2; visible: replay.visualFocus }
            }
        }
    }

    Field {
        id: triggerRow
        caption: "touchInput"
        InputPicker {
            width: triggerRow.first
            Accessible.name: page.strings.t("touchInput")
            selection: page.draft.device
            options: page.choices(Touch.devices)
            onChanged: device => {
                const inputs = Touch.inputs(device)
                const trigger = inputs.includes(page.draft.trigger) ? page.draft.trigger
                    : device === "touchKeyboard" ? "F1" : inputs[0]
                page.edit({device, trigger})
                if (!page.keyboard && page.draft.action === "hyperKey") page.changeAction("sendKeys")
            }
        }
        InputPicker {
            width: triggerRow.second - (keyInput.visible ? keyInput.width + triggerRow.spacing : 0)
            Accessible.name: page.strings.t(page.draft.device)
            selection: page.draft.trigger
            options: page.keyboard ? Touch.keyChoices(page.strings) : Touch.inputs(page.draft.device).map(input =>
                ({value: input, label: page.strings.t(Touch.physicalTrigger(input, page.preferences.windows.invert))}))
            onChanged: trigger => page.edit({trigger})
        }
        RecordKey {
            id: keyInput
            contextLabel: page.strings.t(triggerRow.caption)
            strings: page.strings
            visible: page.keyboard
            onCaptured: (mods, key) => page.edit({mods, trigger: key})
        }
    }
    Field {
        id: filterRow
        caption: "inputModifiers"
        Modifiers {
            width: filterRow.spaceLeft
            Accessible.name: page.strings.t("inputModifiers")
            selection: page.draft.mods
            onChanged: mods => page.edit({mods})
        }
    }
    Field {
        id: scopeRow
        caption: "touchScope"
        TextField {
            width: scopeRow.spaceLeft - appPicker.width - scopeRow.spacing
            height: scopeRow.height
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            color: "black"
            padding: Style.space(4)
            maximumLength: 192
            Accessible.name: page.strings.t("touchScope")
            Accessible.description: placeholderText
            placeholderText: page.strings.t("allApps")
            text: page.draft.app
            onTextEdited: page.edit({app: text})
            background: Rectangle { color: "white"; border.color: parent.activeFocus ? "#316ac5" : "#7f9db9" }
        }
        InputPicker {
            id: appPicker
            width: Math.round(scopeRow.spaceLeft * 0.46)
            Accessible.name: page.strings.t("chooseApp")
            selection: page.appIds.includes(page.draft.app) ? page.draft.app : ""
            options: [{value: "", label: page.strings.t("chooseApp")}].concat(page.appIds)
            onChanged: app => page.edit({app})
        }
    }
    Field {
        id: actionRow
        caption: "touchAction"
        InputPicker {
            width: actionRow.first
            Accessible.name: page.strings.t("touchAction")
            selection: page.group
            options: page.choices(Object.keys(Touch.groups))
            onChanged: group => page.changeAction(Touch.groups[group][0])
        }
        InputPicker {
            width: actionRow.second
            Accessible.name: page.strings.t(page.group)
            selection: page.draft.action
            options: page.choices(Touch.groups[page.group].filter(id => page.keyboard || id !== "hyperKey"))
            onChanged: action => page.changeAction(action)
        }
    }
    Field {
        id: shortcutRow
        visible: page.draft.action === "sendKeys"
        caption: "sendKeys"
        Modifiers {
            width: shortcutRow.first
            Accessible.name: page.strings.t(shortcutRow.caption) + " · " + page.strings.t("inputModifiers")
            selection: page.shortcut?.mods ?? ""
            onChanged: mods => page.edit({value: Touch.chord(mods, page.shortcut.key)})
        }
        InputPicker {
            width: shortcutRow.second - keyOutput.width - shortcutRow.spacing
            Accessible.name: page.strings.t("sendKeys")
            options: Touch.keyChoices(page.strings)
            selection: page.shortcut?.key ?? ""
            onChanged: key => page.edit({value: Touch.chord(page.shortcut.mods, key)})
        }
        RecordKey {
            id: keyOutput
            contextLabel: page.strings.t(shortcutRow.caption)
            strings: page.strings
            onCaptured: (mods, key) => page.edit({value: Touch.chord(mods, key)})
        }
    }
    Field {
        id: appRow
        visible: page.draft.action === "launchApp"
        caption: "touchScope"
        InputPicker {
            width: appRow.spaceLeft
            Accessible.name: page.strings.t("launchApp")
            selection: page.draft.value
            options: [{value: "", label: page.strings.t("chooseApp")}].concat(page.appChoices)
            onChanged: value => page.edit({value})
        }
    }
    Field {
        id: scriptRow
        visible: page.draft.action === "runScript"
        caption: "scriptPath"
        TextField {
            width: scriptRow.spaceLeft
            Accessible.name: page.strings.t("scriptPath")
            Accessible.description: placeholderText
            height: parent.height
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            color: "black"
            padding: Style.space(4)
            maximumLength: 1024
            placeholderText: page.strings.t("scriptPathHint")
            text: scriptRow.visible ? page.draft.value : ""
            onTextEdited: page.edit({value: text})
            background: Rectangle { color: "white"; border.color: parent.activeFocus ? "#316ac5" : "#7f9db9" }
        }
    }
    LunaCheck {
        width: page.width
        enabled: !["passThrough", "hyperKey"].includes(page.draft.action)
        text: page.strings.t("focusPointer")
        checked: page.draft.focusPointer
        onPicked: next => page.edit({focusPointer: next})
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
        text: {
            if (page.problem) return page.strings.t(page.problem)
            if (Touch.inputConflict(page.draft, page.preferences.inputOptions)) return page.strings.t("touchInputConflict")
            if (page.draft.trigger === "middleButton") return page.strings.t("middleHint")
            if (page.draft.device === "pad2" && Touch.cardinal.includes(page.draft.trigger))
                return page.strings.t("scrollHint")
            return page.strings.t("inputHint.app")
        }
    }
}
