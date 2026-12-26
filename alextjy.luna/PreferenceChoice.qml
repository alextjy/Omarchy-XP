pragma ComponentBehavior: Bound
import QtQuick
import qs.Commons
import "../k1/qml/Tokens.js" as K1

SettingsField {
    id: row
    required property string selection
    required property var choices
    signal picked(string value)
    preferredWidth: Math.max(Style.space(74), Math.ceil(measure.advanceWidth) + Style.space(42))

    TextMetrics {
        id: measure
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        text: picker.currentLabel()
    }
    InputPicker {
        id: picker
        x: row.fieldX
        y: row.fieldY
        width: row.fieldWidth
        rowHeight: Style.space(K1.buttonHeight)
        foreground: row.enabled ? K1.text : K1.disabled
        background: K1.paper
        accent: K1.blue
        Accessible.name: row.caption
        selection: row.selection
        options: row.choices
        onChanged: value => row.picked(value)
    }
}
