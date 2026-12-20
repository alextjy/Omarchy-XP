import QtQuick
import QtQuick.Controls
import qs.Commons

TextField {
    id: field
    required property var strings
    signal clearRequested()
    height: Style.space(27)
    leftPadding: Style.space(27)
    rightPadding: clearButton.visible ? clearButton.width : Style.space(4)
    Accessible.name: placeholderText
    placeholderTextColor: "#555f72"
    color: "black"
    selectionColor: "#316ac5"
    selectedTextColor: "white"
    font.family: Style.font.family
    font.pixelSize: Style.font.body
    background: Rectangle { border.color: field.activeFocus ? "#003c74" : "#5277b1" }
    Image {
        x: Style.space(6)
        anchors.verticalCenter: parent.verticalCenter
        source: "art/search.png"
        width: Style.space(16)
        height: width
        mipmap: true
    }
    AbstractButton {
        id: clearButton
        visible: field.text.length > 0
        width: parent.height
        height: width
        anchors.right: parent.right
        hoverEnabled: true
        focusPolicy: Qt.NoFocus
        Accessible.name: field.strings.t("settingsClear")
        contentItem: Text {
            text: "×"
            font.family: Style.font.family
            font.pixelSize: Style.space(18)
            color: clearButton.hovered ? "#c43d16" : "#3e567d"
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        onClicked: field.clearRequested()
        LunaTip {
            visible: clearButton.hovered && !clearButton.down
            text: clearButton.Accessible.name
        }
    }
}
