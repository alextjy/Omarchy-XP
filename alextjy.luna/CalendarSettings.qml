pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons
import qs.Ui as Ui
import "CalendarOptions.js" as Options

Column {
    id: panel
    required property var host
    readonly property var strings: host.strings
    readonly property var options: host.calendar
    readonly property var subscription: host.calendarSubscription
    spacing: Style.space(12)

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
        color: "#384964"
    }

    component Subscription: Item {
        id: row
        required property string label
        signal remove()
        width: parent.width
        height: Math.max(name.implicitHeight, removeButton.height)
        Label {
            id: name
            Accessible.ignored: true
            width: Math.max(0, parent.width - removeButton.width - Style.space(8))
            anchors.verticalCenter: parent.verticalCenter
            text: row.label
            color: "black"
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
        contentItem: LunaCheck {
            text: panel.strings.t("calendar.lunar")
            checked: panel.options.lunar
            onPicked: next => panel.host.setCalendar("lunar", next)
        }
    }

    SettingsSection {
        title: panel.strings.t("calendar.holidays")
        contentItem: Column {
            spacing: Style.space(7)
            Label { text: panel.strings.t("calendar.countryHint") }
            Ui.SearchableDropdown {
                id: picker
                width: parent.width
                rowHeight: Style.space(26)
                popupRowHeight: Style.space(26)
                foreground: "black"
                background: "white"
                accent: "#316ac5"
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
            spacing: Style.space(7)
            Label { text: panel.strings.t("calendar.urlHint") }
            Subscription {
                visible: !!panel.options.url
                label: panel.options.url.split("/")[2] ?? ""
                onRemove: panel.host.setCalendar("url", "")
            }
            TextField {
                id: address
                property bool invalid: false
                width: parent.width
                height: Style.space(27)
                leftPadding: Style.space(5)
                rightPadding: leftPadding
                placeholderText: "https://…  /  webcal://…"
                Accessible.passwordEdit: true
                echoMode: TextInput.Password
                Accessible.name: panel.strings.t("calendar.url")
                Accessible.description: panel.strings.t("calendar.urlHint")
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                font.family: Style.font.family
                font.pixelSize: Style.font.body
                color: "black"
                placeholderTextColor: "#555f72"
                selectionColor: "#316ac5"
                selectedTextColor: "white"
                background: Rectangle {
                    border.color: address.invalid ? "#b32313" : address.activeFocus ? "#003c74" : "#7f9db9"
                }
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
                color: "#923300"
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
            Flow {
                width: parent.width
                spacing: Style.space(7)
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
