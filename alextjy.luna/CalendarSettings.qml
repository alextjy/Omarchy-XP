pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import "../k1/qml/Tokens.js" as K1
import qs.Ui as Ui
import "CalendarOptions.js" as Options

Column {
    id: panel
    required property var host
    readonly property var strings: host.strings
    readonly property var options: host.calendar
    readonly property var subscription: host.calendarSubscription
    spacing: Style.space(K1.inset)

    CalendarRequest {
        id: countries
        query: panel.visible ? {picker: true, countries: Options.countries, language: panel.strings.language} : null
    }

    function countryLabel(code) {
        const name = countries.result.names?.[code]
        return name ? name + " (" + code + ")" : code
    }

    component Label: Text {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: K1.muted
    }

    component Subscription: Item {
        id: row
        required property string label
        signal remove()
        width: parent.width
        height: Math.max(Style.space(K1.row), name.implicitHeight + Style.space(12))
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.rule }
        Label {
            id: name
            Accessible.ignored: true
            width: Math.max(0, parent.width - removeButton.width - Style.space(8))
            anchors.verticalCenter: parent.verticalCenter
            text: row.label
            color: K1.text
        }
        LunaButton {
            id: removeButton
            width: Math.min(implicitWidth, parent.width * 0.48)
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: panel.strings.t("calendar.unsubscribe")
            Accessible.name: text + " " + row.label
            onClicked: row.remove()
        }
    }

    SettingsSection {
        title: panel.strings.t("calendar.display")
        contentItem: SettingsCheck {
            text: panel.strings.t("calendar.lunar")
            checked: panel.options.lunar
            onPicked: next => panel.host.setCalendar("lunar", next)
        }
    }

    SettingsSection {
        title: panel.strings.t("calendar.holidays")
        contentItem: Column {
            spacing: Style.space(K1.gap)
            Label { text: panel.strings.t("calendar.countryHint") }
            Ui.SearchableDropdown {
                id: picker
                width: parent.width
                rowHeight: Style.space(K1.buttonHeight)
                popupRowHeight: Style.space(K1.buttonHeight)
                foreground: K1.text
                background: K1.paper
                accent: K1.blue
                triggerLabel: panel.strings.t("calendar.country")
                Accessible.role: Accessible.ComboBox
                Accessible.name: triggerLabel
                Accessible.expandable: true
                Accessible.expanded: popupOpen
                Accessible.focusable: true
                Accessible.focused: !!skin.trigger?.activeFocus
                Accessible.onPressAction: if (visible && enabled) {
                    skin.trigger?.forceActiveFocus()
                    toggle()
                }
                options: Options.countries.filter(code => !panel.options.countries.includes(code))
                    .map(code => ({value: code, label: panel.countryLabel(code)}))
                    .sort((a, b) => a.label.localeCompare(b.label))
                onChanged: code => {
                    value = ""
                    panel.host.setCalendar("countries", panel.options.countries.concat(code))
                }
                SelectorStyle { id: skin; control: picker }
            }
            Repeater {
                model: panel.options.countries
                delegate: Subscription {
                    required property string modelData
                    label: panel.countryLabel(modelData)
                    onRemove: panel.host.setCalendar("countries",
                        panel.options.countries.filter(code => code !== modelData))
                }
            }
        }
    }

    SettingsSection {
        title: panel.strings.t("calendar.url")
        contentItem: Column {
            enabled: !panel.subscription.saving
            spacing: Style.space(K1.gap)
            Label { text: panel.strings.t("calendar.urlHint") }
            Subscription {
                visible: !!panel.options.url
                label: panel.options.url.split("/")[2] ?? ""
                onRemove: panel.host.setCalendar("url", "")
            }
            LunaField {
                id: address
                width: parent.width
                height: Style.space(K1.buttonHeight)
                placeholderText: "https://…  /  webcal://…"
                Accessible.passwordEdit: true
                echoMode: TextInput.Password
                Accessible.name: panel.strings.t("calendar.url")
                Accessible.description: panel.strings.t("calendar.urlHint")
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                onTextChanged: invalid = false
                onAccepted: if (submit.enabled) subscribe()
                Keys.onEscapePressed: event => {
                    event.accepted = !!text
                    clear()
                }

                function subscribe() {
                    const url = Options.subscriptionUrl(text)
                    invalid = !url
                    if (invalid) forceActiveFocus()
                    else panel.host.setCalendar("url", url)
                }
                Connections {
                    target: panel.subscription
                    function onSavedUrl() { address.clear() }
                }
            }
            Label {
                visible: address.invalid || panel.subscription.failed
                text: panel.strings.t(address.invalid ? "calendar.invalid" : "settingsError")
                color: K1.danger
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
            Flow {
                width: parent.width
                spacing: Style.space(K1.gap)
                LunaButton {
                    id: submit
                    width: Math.min(implicitWidth, parent.width)
                    enabled: !!address.text.trim()
                    text: panel.strings.t(panel.options.url ? "calendar.replace" : "calendar.subscribe")
                    onClicked: address.subscribe()
                }
                LunaButton {
                    visible: !!address.text
                    width: Math.min(implicitWidth, parent.width)
                    text: panel.strings.t("cancel")
                    onClicked: address.clear()
                }
            }
        }
    }
}
