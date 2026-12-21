pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import Quickshell.Io
import qs.Commons
import "PythonHelper.js" as Helper

Column {
    id: panel
    required property var strings
    required property real availableHeight
    property var snapshot: null
    property var draft: null
    property string section: ""
    property string pendingMatch: ""
    property string error: ""
    property string request: ""
    readonly property bool busy: !!request
    readonly property bool saving: request === "save"
    readonly property var schema: draft?.schema
    readonly property bool editing: !!section && raw.text !== sectionText()
    readonly property bool hasDrafts: !!draft && (editing || JSON.stringify(draft) !== JSON.stringify(snapshot.options))
    signal notice()
    signal ready(string key)
    spacing: Style.space(10)

    function t(key) { return strings.t("abcm." + key) }

    function run(action) {
        if (busy) return
        error = ""
        request = action
        worker.command = Helper.command(Qt.resolvedUrl("abcm.py")).concat(action)
        worker.running = true
    }

    function failed(message) {
        request = ""
        error = message
        if (visible) notice()
    }

    function undo() {
        error = ""
        draft = snapshot.options
        raw.text = sectionText()
    }

    function update(group, values) {
        const next = Object.assign({}, schema, {[group]: Object.assign({}, schema[group], values)})
        draft = Object.assign({}, draft, {schema: next})
        error = ""
    }

    function sectionText() {
        return section ? JSON.stringify(schema[section], null, 2) : ""
    }

    function select(key) {
        if (editing) {
            let value
            try {
                value = JSON.parse(raw.text)
            } catch (e) {
                failed(t("invalid"))
                return false
            }
            if (!value || typeof value !== "object" || Array.isArray(value) !== Array.isArray(schema[section])
                    || (section === "switches" && value.some(item => !item || typeof item !== "object"))) {
                failed(t("invalid"))
                return false
            }
            draft = Object.assign({}, draft, {schema: Object.assign({}, schema, {[section]: value})})
        }
        section = key
        raw.text = sectionText()
        raw.cursorPosition = 0
        error = ""
        return true
    }

    function reveal(match) {
        pendingMatch = match
        if (!draft || !match) return
        if (!match.startsWith("abcm.")) match = "abcm.enabled"
        const key = match.slice("abcm.".length)
        if (select(Object.keys(schema).includes(key) ? key : ""))
            ready(section ? "abcm.advanced" : match)
        pendingMatch = ""
    }

    function save() {
        if (!busy && hasDrafts && select(section)) run("save")
    }

    Component.onCompleted: run("get")
    Process {
        id: worker
        stdinEnabled: true
        onStarted: if (panel.saving) {
            write(JSON.stringify({options: panel.draft, revision: panel.snapshot.revision}) + "\n")
        }
        stdout: StdioCollector { waitForEnd: true }
        onRunningChanged: if (!running) Qt.callLater(() => {
            if (!worker.running && panel.busy) panel.failed(panel.t("failed"))
        })
        onExited: {
            let result
            try {
                result = JSON.parse(stdout.text)
            } catch (e) {
                panel.failed(panel.t("failed"))
                return
            }
            if (result.error || !result.options) {
                panel.failed(result.error || panel.t("failed"))
                return
            }
            panel.request = ""
            panel.snapshot = result
            panel.undo()
            if (panel.pendingMatch) panel.reveal(panel.pendingMatch)
        }
    }

    component Note: Text {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: "#464638"
    }

    component Check: LunaCheck {
        required property string key
        wrapLabel: true
        property string group: "abcm"
        width: parent.width
        text: panel.t(key)
        checked: !!panel.schema?.[group]?.[key]
        onPicked: next => panel.update(group, {[key]: next})
    }

    component Mode: LunaCheck {
        required property string key
        wrapLabel: true
        readonly property var modes: panel.schema?.switches ?? []
        width: parent.width
        text: panel.t(key)
        checked: modes.find(item => item?.name === key)?.reset === 1
        onPicked: next => {
            const values = modes.map(item => item?.name === key ? Object.assign({}, item, {reset: Number(next)}) : item)
            panel.draft = Object.assign({}, panel.draft, {schema: Object.assign({}, panel.schema, {switches: values})})
        }
    }

    component SwitchKey: PreferenceChoice {
        required property string key
        caption: panel.t(key)
        selection: panel.schema?.ascii_composer?.switch_key?.[key] ?? "noop"
        choices: (key === "Caps_Lock" ? ["commit_text", "commit_code", "clear", "noop"]
            : ["inline_ascii", "commit_text", "commit_code", "clear", "noop", "set_ascii_mode", "unset_ascii_mode"])
            .map(value => ({value, label: panel.t(value)}))
        onPicked: value => panel.update("ascii_composer", {
            switch_key: Object.assign({}, panel.schema.ascii_composer.switch_key, {[key]: value})
        })
    }

    Note {
        visible: !!text
        color: panel.error ? "#aa1500" : "#164b94"
        text: panel.error || (panel.busy ? panel.t(panel.saving ? "applying" : "loading") : "")
    }
    LunaButton {
        visible: !!panel.error
        text: panel.strings.t("refresh")
        enabled: !panel.busy && !panel.hasDrafts
        onClicked: panel.run("get")
    }
    Column {
        visible: !!panel.draft
        enabled: !panel.busy
        spacing: panel.spacing
        width: panel.width
        SettingsSection {
            title: panel.t("default")
            art: "keyboard"
            contentItem: Column {
                spacing: Style.space(3)
                LunaCheck {
                    width: parent.width
                    wrapLabel: true
                    text: panel.t("enabled")
                    checked: !!panel.draft?.enabled
                    onPicked: next => panel.draft = Object.assign({}, panel.draft, {enabled: next})
                }
                Note { text: panel.t("hint") }
                PreferenceChoice {
                    caption: panel.t("advanced")
                    selection: panel.section
                    choices: ["", ...Object.keys(panel.schema ?? {})].map(value =>
                        ({value, label: value ? panel.t(value) : panel.t("common")}))
                    onPicked: value => panel.select(value)
                }
            }
        }
        SettingsSection {
            visible: !panel.section
            title: panel.t("typing")
            contentItem: Column {
                Mode { key: "simplification" }
                Mode { key: "ascii_mode" }
                Mode { key: "ascii_punct" }
                Check { key: "enable_user_dict"; group: "translator" }
                Check { key: "enable_completion"; group: "translator" }
                Check { key: "stroke_hints" }
                PreferenceChoice {
                    caption: panel.t("page_size")
                    selection: String(panel.schema?.menu?.page_size ?? 5)
                    choices: Array.from({length: 10}, (_, i) => ({value: String(i + 1), label: I18n.formatNumber(i + 1)}))
                    onPicked: value => panel.update("menu", {page_size: Number(value)})
                }
                Check { key: "page_down_cycle"; group: "menu" }
            }
        }
        SettingsSection {
            visible: !panel.section
            title: panel.t("english")
            contentItem: Column {
                spacing: Style.space(3)
                Check { key: "auto_ascii" }
                Note { id: wordLabel; text: panel.t("keywords") }
                TextField {
                    width: parent.width
                    height: Style.space(26)
                    Accessible.name: wordLabel.text
                    text: panel.schema?.abcm?.keywords ?? ""
                    onTextChanged: if (!activeFocus) cursorPosition = 0
                    selectByMouse: true
                    font.family: Style.font.family
                    font.pixelSize: Style.font.body
                    color: "black"
                    selectionColor: "#316ac5"
                    background: Rectangle { border.color: parent.activeFocus ? "#003c74" : "#5277b1" }
                    onTextEdited: panel.update("abcm", {keywords: text})
                }
            }
        }
        SettingsSection {
            visible: !panel.section
            title: panel.t("ascii_composer")
            contentItem: Column {
                SwitchKey { key: "Shift_L" }
                SwitchKey { key: "Shift_R" }
                SwitchKey { key: "Control_L" }
                SwitchKey { key: "Control_R" }
                SwitchKey { key: "Caps_Lock" }
                SwitchKey { key: "Eisu_toggle" }
                Check { key: "good_old_caps_lock"; group: "ascii_composer" }
            }
        }
        SettingsSection {
            visible: !!panel.section
            title: panel.section ? panel.t(panel.section) : ""
            contentItem: Column {
                spacing: Style.space(6)
                Note { text: panel.t("jsonHint") }
                ScrollView {
                    width: parent.width
                    height: Math.max(Style.space(140), panel.availableHeight - Style.space(270))
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.vertical: LunaScrollBar {}
                    background: Rectangle { border.color: raw.activeFocus ? "#003c74" : "#5277b1" }
                    TextArea {
                        id: raw
                        Accessible.name: panel.section ? panel.t(panel.section) : ""
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        tabStopDistance: Style.space(24)
                        font.family: "monospace"
                        font.pixelSize: Style.font.body
                        selectionColor: "#316ac5"
                        color: "black"
                        background: null
                    }
                }
            }
        }
        LunaButton {
            text: panel.t("reset")
            onClicked: {
                panel.draft = panel.snapshot.defaults
                raw.text = panel.sectionText()
                panel.error = ""
            }
        }
    }
}
