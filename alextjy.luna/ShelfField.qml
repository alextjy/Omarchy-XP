import QtQuick
import QtQuick.Controls
import qs.Commons

TextField {
    id: field
    height: Style.space(29)
    leftPadding: Style.space(6)
    rightPadding: leftPadding
    selectByMouse: true
    Accessible.name: placeholderText
    Accessible.role: Accessible.EditableText
    Accessible.editable: !readOnly
    font.family: Style.font.family
    font.pixelSize: Style.font.body
    color: "#142744"
    placeholderTextColor: "#607292"
    selectionColor: "#316ac5"
    selectedTextColor: "white"
    background: Rectangle {
        color: "#ffffff"
        border.color: field.activeFocus ? "#316ac5" : "#98afd1"
    }
}
