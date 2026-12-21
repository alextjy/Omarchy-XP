import QtQuick
import QtQuick.Controls

AbstractButton {
    id: button
    required property var api
    implicitWidth: api.dp(56)
    implicitHeight: api.dp(27)
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    background: Rectangle {
        radius: button.api.dp(4)
        border.color: button.visualFocus || button.hovered ? "#ff9d13" : "#35649a"
        border.width: button.visualFocus ? 2 : 1
        gradient: Gradient {
            GradientStop { position: 0; color: button.down ? "#bed4ef" : "white" }
            GradientStop { position: 1; color: button.hovered ? "#d6eaff" : "#e4e1d7" }
        }
    }
    contentItem: WidgetText {
        api: button.api
        text: button.text
        pixels: 13
        color: button.enabled ? "#113769" : "#8890a1"
        style: Text.Normal
    }
}
