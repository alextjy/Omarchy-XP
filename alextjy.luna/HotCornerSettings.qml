pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "HotCornerOptions.js" as Corners

SettingsSection {
    id: panel
    required property var preferences
    required property var strings
    readonly property var choices: Corners.actions.map(id => ({value: id, label: strings.t(id)}))
    title: strings.t("hotCorners")
    art: "pointer"

    function setOption(key, value) {
        preferences.update({hotCorners: Object.assign({}, preferences.values.hotCorners, {[key]: value})})
    }

    contentItem: Column {
        spacing: Style.space(4)
        Text {
            width: parent.width
            text: panel.strings.t("hotCornerHint")
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            color: "black"
        }
        Repeater {
            model: Corners.corners
            delegate: PreferenceChoice {
                required property string modelData
                caption: panel.strings.t(modelData)
                selection: panel.preferences.hotCorners[modelData]
                choices: panel.choices
                onPicked: value => panel.setOption(modelData, value)
            }
        }
        PreferenceChoice {
            caption: panel.strings.t("hotCornerDelay")
            selection: String(panel.preferences.hotCorners.delay)
            choices: Corners.delays.map(ms => ({
                value: String(ms), label: panel.strings.t("unit.milliseconds").arg(I18n.formatNumber(ms))
            }))
            onPicked: value => panel.setOption("delay", Number(value))
        }
    }
}
