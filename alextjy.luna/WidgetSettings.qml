pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "WidgetSources.js" as Sources

Column {
    id: panel
    required property var service
    required property string outputName
    readonly property var settings: service.settings
    readonly property var current: service.instances.find(item => item.key === service.selected) ?? service.instances[0] ?? null
    readonly property var selected: service.find(current?.id)
    readonly property string kind: selected?.template ?? ""
    readonly property var localNames: Sources.subscriptions(selected).map(key => t("source." + key))
        .concat((selected?.localFiles ?? []).map(name => name + ".json"))
    readonly property var feeds: Object.values(selected?.feeds ?? {})
    readonly property var opts: current?.options ?? {}
    readonly property var styles: choices(["classic", "glass", "minimal"])
    readonly property var alpha: [100, 90, 80, 70, 60, 50, 40, 30].map(n => ({value: String(n), label: n + "%"}))
    readonly property var installed: service.catalog.filter(spec => !spec.id.startsWith("luna."))
    readonly property string skill: service.snapshot.skill ?? "missing"
    property string removal: ""
    property string packageId: ""
    readonly property var selectedPackage: installed.find(spec => spec.id === packageId) ?? installed[0]
    spacing: Style.space(12)

    function t(key) { return service.strings.t("widget." + key) }
    function choices(keys) { return keys.map(key => ({value: key, label: t(key)})) }
    function patch(values) { if (current) service.patch(current.key, values) }
    function option(values) { patch({options: values}) }
    function canPlace(spec) {
        return !!spec && !spec.broken && (spec.allowMultiple !== false || !service.instances.some(item => item.id === spec.id))
    }
    function place(spec) {
        if (!settings.enabled) service.configure({enabled: true})
        service.run(["place", spec.id, "--screen", outputName])
    }
    function image(kind) {
        return ({"calendar":"desktop", "metrics":"computer", "weather":"internet", "music":"music",
            "note":"editor", "countdown":"updates", "analog-clock":"system", "digital-clock":"config"})[kind] ?? "app"
    }
    onCurrentChanged: removal = ""
    Component.onCompleted: service.run(["list"])

    component Hint: Text {
        width: parent.width
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: "#3a557d"
        wrapMode: Text.Wrap
    }
    component Check: LunaCheck {
        required property string key
        width: parent.width
        text: panel.t(key)
    }
    component Toggle: Check {
        property string field: key
        checked: !!panel.settings[field]
        onPicked: value => panel.service.configure({[field]: value})
    }
    component Field: Row {
        id: row
        required property string caption
        required property string value
        property int maxLength: 128
        signal changed(string next)
        width: parent.width
        spacing: Style.space(6)
        Hint {
            width: row.width * .45 - row.spacing
            height: input.height
            verticalAlignment: Text.AlignVCenter
            text: row.caption
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            color: "black"
        }
        TextField {
            id: input
            width: row.width * .55
            height: Style.space(25)
            padding: Style.space(4)
            selectByMouse: true
            color: "black"
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            maximumLength: row.maxLength
            Accessible.name: row.caption
            background: Rectangle { color: "white"; border.color: input.activeFocus ? "#1966c2" : "#7f9db9" }
            text: row.value
            onEditingFinished: if (text !== row.value) row.changed(text)
        }
    }
    component Actions: Flow {
        width: parent.width
        spacing: Style.space(6)
    }

    Hint {
        visible: !!text
        color: "#ac260c"
        text: panel.service.errorMessage
    }
    SettingsSection {
        title: panel.t("add")
        dense: true
        contentItem: Column {
            spacing: Style.space(6)
            Grid {
                id: catalog
                width: parent.width
                columns: width >= Style.space(354) ? 2 : 1
                spacing: Style.space(6)
                Repeater {
                    model: panel.service.catalog
                    delegate: AbstractButton {
                        id: add
                        required property var modelData
                        width: Math.floor((catalog.width + catalog.spacing) / catalog.columns) - catalog.spacing
                        height: Style.space(35)
                        enabled: panel.canPlace(modelData)
                        text: panel.service.title(modelData)
                        Accessible.name: panel.t("add") + " " + text
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        onClicked: panel.place(modelData)
                        background: Rectangle {
                            color: add.down ? "#c2d8f6" : add.hovered ? "#e5f1ff" : "white"
                            border.color: add.visualFocus ? "#f8a226" : add.hovered ? "#316ac5" : "#b3c5e0"
                            border.width: add.visualFocus ? 2 : 1
                            radius: 3
                        }
                        contentItem: Item {
                            Image {
                                x: Style.space(6)
                                anchors.verticalCenter: parent.verticalCenter
                                width: Style.space(22)
                                height: width
                                source: "art/" + panel.image(add.modelData.template) + ".png"
                                mipmap: true
                            }
                            Hint {
                                x: Style.space(34)
                                width: parent.width - x - Style.space(24)
                                anchors.verticalCenter: parent.verticalCenter
                                text: add.text
                                wrapMode: Text.NoWrap
                                elide: Text.ElideRight
                                color: add.enabled ? "#154289" : "#77776d"
                            }
                            Hint {
                                width: Style.space(20)
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                text: "+"
                                font.bold: true
                                color: add.enabled ? "#1962bd" : "#999999"
                            }
                        }
                    }
                }
            }
        }
    }
    SettingsSection {
        visible: !!panel.current
        title: panel.t("placed")
        dense: true
        contentItem: Column {
            spacing: Style.space(4)
            PreferenceChoice {
                caption: panel.t("edit")
                selection: panel.current?.key ?? ""
                choices: panel.service.instances.map((item, index) => ({value: item.key,
                    label: (index + 1) + ". " + panel.service.title(panel.service.find(item.id)) +
                        (item.options.label ? " · " + item.options.label : "")}))
                onPicked: value => panel.service.selected = value
            }
            PreferenceChoice {
                caption: panel.t("screen")
                selection: panel.current?.screen ?? "primary"
                choices: [{value: "primary", label: panel.t("primary")}].concat(panel.service.outputs.map(name =>
                    ({value: name, label: name})))
                onPicked: value => panel.patch({screen: value, position: null})
            }
            PreferenceChoice {
                caption: panel.t("position")
                selection: panel.current?.position ? panel.t("manual") : panel.current?.anchor ?? ""
                choices: panel.choices(["top-right", "top-left", "bottom-right", "bottom-left", "center"])
                onPicked: value => panel.patch({anchor: value, position: null})
            }
            PreferenceChoice {
                caption: panel.t("style")
                selection: panel.current?.style ?? ""
                choices: [{value: "", label: panel.t("default")}].concat(panel.styles)
                onPicked: value => panel.patch({style: value})
            }
            PreferenceChoice {
                caption: panel.t("opacity")
                selection: String(panel.current?.opacity ?? panel.settings.opacity ?? 100)
                choices: panel.alpha
                onPicked: value => panel.patch({opacity: Number(value)})
            }
            Field {
                visible: panel.selected?.resizable !== false
                caption: panel.t("size")
                value: panel.current?.size.join(" × ") ?? ""
                onChanged: next => {
                    const pair = next.split(/\s*[x×,]\s*/).map(Number)
                    if (pair.length !== 2 || !pair.every(Number.isInteger))
                        panel.service.errorMessage = panel.t("sizeError")
                    else panel.patch({size: pair})
                }
            }
            Check {
                key: "useLocal"
                visible: panel.localNames.length > 0
                enabled: !!panel.settings.localData
                checked: enabled && panel.current?.localData !== false
                onPicked: value => panel.patch({localData: value})
            }
            Hint {
                visible: panel.localNames.length > 0
                text: panel.localNames.join(" · ")
            }
            Check {
                key: "useNetwork"
                visible: panel.kind === "weather" || panel.feeds.length > 0
                enabled: !!panel.settings.network
                checked: enabled && panel.current?.network !== false
                onPicked: value => panel.patch({network: value})
            }
            Hint {
                visible: panel.feeds.length > 0
                text: panel.feeds.join("\n")
            }
            Field {
                visible: panel.kind === "weather"
                caption: panel.t("city")
                value: panel.opts.city ?? ""
                onChanged: next => panel.option({city: next.trim()})
            }
            Hint {
                visible: panel.kind === "weather"
                text: panel.t("weatherHint")
            }
            Check {
                key: "fahrenheit"
                visible: panel.kind === "weather"
                checked: !!panel.opts.fahrenheit
                onPicked: value => panel.option({fahrenheit: value})
            }
            Check {
                key: "lunar"
                visible: panel.kind === "calendar"
                checked: panel.opts.lunar !== false
                onPicked: value => panel.option({lunar: value})
            }
            Field {
                visible: panel.kind === "countdown" || panel.kind === "digital-clock"
                    || (panel.kind === "custom" && typeof panel.opts.label === "string")
                caption: panel.t("label")
                value: panel.opts.label ?? ""
                onChanged: next => panel.option({label: next})
            }
            Field {
                visible: panel.kind === "countdown"
                caption: panel.t("minutes")
                value: String(panel.opts.minutes ?? 25)
                onChanged: next => panel.option({minutes: Number(next), deadline: 0, remaining: Number(next) * 60})
            }
            PreferenceChoice {
                visible: panel.kind.endsWith("-clock")
                caption: panel.t("zone")
                selection: String(panel.opts.offset ?? "local")
                choices: [{value: "local", label: panel.t("local")}].concat(Array.from({length: 105}, (_, i) => {
                    const n = (i - 48) * 15
                    return {value: String(n), label: "UTC" + (n < 0 ? "−" : "+") +
                        Math.floor(Math.abs(n) / 60) + ":" + String(Math.abs(n) % 60).padStart(2, "0")}
                }))
                onPicked: value => panel.option({offset: value === "local" ? null : Number(value)})
            }
            Check {
                key: "seconds"
                visible: panel.kind.endsWith("-clock")
                checked: panel.opts.seconds !== false
                onPicked: value => panel.option({seconds: value})
            }
            Check {
                key: "twelveHour"
                visible: panel.kind === "digital-clock"
                checked: !!panel.opts.twelveHour
                onPicked: value => panel.option({twelveHour: value})
            }
            Loader {
                id: custom
                width: parent.width
                visible: !!entry
                readonly property string entry: panel.selected?.settingsSource ?? ""
                readonly property string instanceKey: panel.current?.key ?? ""
                readonly property QtObject api: QtObject {
                    readonly property var options: panel.opts
                    readonly property string language: panel.service.strings.language
                    readonly property string fontFamily: Style.font.family
                    readonly property color ink: "#0a316d"
                    readonly property color accent: "#1558bd"
                    readonly property bool minimal: false
                    function dp(n) { return Style.space(n) }
                    function t(key) {
                        const labels = panel.selected?.translations
                        return labels?.[language]?.[key] ?? labels?.en?.[key] ?? key
                    }
                    function save(changes) { panel.option(changes) }
                }
                function refresh() {
                    source = ""
                    if (entry) setSource(entry, {api})
                }
                onEntryChanged: Qt.callLater(refresh)
                onInstanceKeyChanged: Qt.callLater(refresh)
                Component.onCompleted: Qt.callLater(refresh)
            }
            Hint {
                visible: custom.status === Loader.Error
                text: panel.t("error")
            }
            Actions {
                Check {
                    key: "hidden"
                    width: implicitWidth
                    checked: !!panel.current?.hidden
                    onPicked: value => panel.patch({hidden: value})
                }
                Check {
                    key: "lock"
                    width: implicitWidth
                    checked: !!panel.current?.locked
                    onPicked: value => panel.patch({locked: value})
                }
            }
            Actions {
                LunaButton {
                    text: panel.t("duplicate")
                    enabled: panel.selected?.allowMultiple !== false
                    onClicked: panel.service.run(["duplicate", panel.current.key])
                }
                LunaButton {
                    text: panel.t("remove")
                    onClicked: panel.service.run(["remove", panel.current.key])
                }
            }
        }
    }
    SettingsSection {
        title: panel.t("platform")
        dense: true
        contentItem: Column {
            Toggle { key: "enabled" }
            Toggle { key: "lockAll"; field: "locked" }
            Check {
                key: "layout"
                enabled: !!panel.settings.enabled && !panel.settings.locked
                checked: panel.service.editing
                onPicked: value => panel.service.editing = value
            }
            Hint { visible: panel.service.editing; text: panel.t("editHint") }
            Toggle { key: "snap" }
            Toggle { key: "avoidIcons" }
            Toggle { key: "powerSave" }
            Toggle { key: "network" }
            Toggle { key: "localData" }
            PreferenceChoice {
                caption: panel.t("style")
                selection: panel.settings.style ?? "classic"
                choices: panel.styles
                onPicked: value => panel.service.configure({style: value})
            }
            PreferenceChoice {
                caption: panel.t("opacity")
                selection: String(panel.settings.opacity ?? 100)
                choices: panel.alpha
                onPicked: value => panel.service.configure({opacity: Number(value)})
            }
        }
    }
    SettingsSection {
        title: panel.t("development")
        dense: true
        contentItem: Column {
            id: project
            spacing: Style.space(6)
            property string template: "custom"
            property var result: null
            property string issue: ""
            readonly property bool ready: folder.text.startsWith("/") && !panel.service.busy && !panel.service.locked
            readonly property var loaded: panel.service.find(result?.installedId)
            function reset() {
                result = null
                issue = ""
                allowFeeds.checked = false
                trust.checked = false
            }
            function submit(action, args) {
                reset()
                panel.service.develop(action, args)
            }
            Connections {
                target: panel.service
                function onPackageFinished(action, directory, result, message) {
                    if (directory !== folder.text) return
                    project.issue = message
                    if (message) return
                    if (action === "install") {
                        panel.packageId = result.installedId
                        panel.removal = ""
                        project.result = {installedId: result.installedId}
                    } else project.result = result
                }
            }
            Hint { text: panel.t("projectHint") }
            TextField {
                id: folder
                width: parent.width
                height: Style.space(25)
                placeholderText: panel.t("path")
                Accessible.name: placeholderText
                selectByMouse: true
                color: "black"
                font.family: Style.font.family
                font.pixelSize: Style.font.body
                padding: Style.space(4)
                onTextChanged: project.reset()
                background: Rectangle { color: "white"; border.color: folder.activeFocus ? "#1966c2" : "#7f9db9" }
            }
            PreferenceChoice {
                caption: panel.t("template")
                selection: project.template
                choices: panel.choices(["custom", ...panel.service.catalog.filter(spec =>
                    spec.id.startsWith("luna.")).map(spec => spec.template)])
                onPicked: value => project.template = value
            }
            Actions {
                LunaButton {
                    text: panel.t("create")
                    enabled: project.ready
                    onClicked: project.submit("create", {directory: folder.text, template: project.template})
                }
                LunaButton {
                    text: panel.t("preview")
                    enabled: project.ready
                    onClicked: project.submit("preview", {target: folder.text})
                }
                LunaButton {
                    text: panel.t("install")
                    enabled: project.ready
                    onClicked: {
                        const args = {directory: folder.text, allowFeeds: allowFeeds.checked}
                        if (trust.checked) Object.assign(args, {trust: true, confirm: true})
                        if (trust.checked || allowFeeds.checked) args.expected = project.result?.digest
                        project.submit("install", args)
                    }
                }
            }
            Hint {
                visible: !!text
                color: project.issue ? "#ac260c" : "#154289"
                text: project.issue || (project.result?.directory ? panel.t("created").arg(project.result.id)
                    : project.result?.image ? panel.t("validated").arg(project.result.id)
                    : project.loaded ? panel.t("loaded").arg(panel.service.title(project.loaded)) : "")
            }
            Image {
                visible: !!project.result?.image
                width: parent.width
                height: Math.min(Style.space(220), implicitHeight)
                source: project.result?.image ?? ""
                cache: false
                fillMode: Image.PreserveAspectFit
                Accessible.role: Accessible.Graphic
                Accessible.name: panel.t("preview")
            }
            Hint {
                visible: !!text
                text: Object.values(project.result?.feeds ?? {}).join("\n")
            }
            Check {
                id: allowFeeds
                key: "allowFeeds"
                wrapLabel: true
                visible: folder.text.startsWith("/") && !trust.checked
                onPicked: value => checked = value
            }
            Check {
                id: trust
                key: "trust"
                wrapLabel: true
                visible: project.result?.template === "custom"
                onPicked: value => checked = value
            }
            LunaButton {
                visible: !!project.loaded
                enabled: panel.canPlace(project.loaded) && !panel.service.busy
                text: panel.t("add")
                onClicked: panel.place(project.loaded)
            }
        }
    }
    SettingsSection {
        title: panel.t("installed")
        dense: true
        contentItem: Column {
            spacing: Style.space(6)
            Hint { visible: !panel.installed.length; text: panel.t("empty") }
            PreferenceChoice {
                visible: !!panel.installed.length
                caption: panel.t("package")
                selection: panel.selectedPackage?.id ?? ""
                choices: panel.installed.map(entry => ({value: entry.id, label: panel.service.title(entry)}))
                onPicked: value => { panel.packageId = value; panel.removal = "" }
            }
            Hint {
                visible: !!panel.selectedPackage
                text: panel.selectedPackage ? [panel.selectedPackage.id, panel.selectedPackage.version,
                    panel.t(panel.selectedPackage.broken ? "error" : panel.selectedPackage.isolated ? "isolated"
                        : panel.selectedPackage.source ? "trusted" : "declarative")].filter(Boolean).join(" · ") : ""
            }
            Actions {
                visible: !!panel.selectedPackage
                LunaButton {
                    text: panel.t("reload")
                    onClicked: panel.service.run(["reload", panel.selectedPackage.id])
                }
                LunaButton {
                    visible: !!panel.selectedPackage?.rollback
                    text: panel.t("rollback")
                    onClicked: panel.service.run(["rollback", panel.selectedPackage.id])
                }
                LunaButton {
                    text: panel.t("uninstall")
                    onClicked: panel.removal = panel.selectedPackage.id
                }
            }
            Hint { visible: !!panel.removal; text: panel.t("confirm").arg(panel.removal) }
            Actions {
                visible: !!panel.removal
                LunaButton {
                    text: panel.t("uninstall")
                    onClicked: {
                        panel.service.run(["uninstall", panel.removal])
                        panel.removal = ""
                    }
                }
                LunaButton { text: panel.service.strings.t("cancel"); onClicked: panel.removal = "" }
            }
        }
    }
    SettingsSection {
        title: "luna-make-widget"
        dense: true
        contentItem: Column {
            spacing: Style.space(6)
            Hint { text: panel.t(panel.skill === "installed" ? "ready" : panel.skill) }
            LunaButton {
                visible: panel.skill !== "external"
                enabled: !panel.service.busy
                text: panel.t(panel.skill === "installed" ? "removeSkill" : panel.skill === "outdated" ? "updateSkill" : "installSkill")
                onClicked: panel.service.run(["skill", panel.skill === "installed" ? "remove" : "install"])
            }
        }
    }
}
