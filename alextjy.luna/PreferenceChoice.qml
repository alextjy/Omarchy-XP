pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import qs.Commons

Item {
    id: inputRow
    required property string caption
    required property string selection
    required property var choices
    signal picked(string value)
    width: parent.width
    height: Style.space(29)
    Text {
        id: inputLabel
        Accessible.ignored: true
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: enabled ? "black" : "#77776d"
        verticalAlignment: Text.AlignVCenter
        height: parent.height
        width: parent.width - inputChoice.width - Style.space(6)
        text: inputRow.caption
        elide: Text.ElideRight
    }
    InputPicker {
        id: inputChoice
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width * 0.55
        Accessible.name: inputLabel.text
        selection: inputRow.selection
        options: inputRow.choices
        onChanged: value => inputRow.picked(value)
    }
}
