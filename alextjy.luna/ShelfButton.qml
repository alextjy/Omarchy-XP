import QtQuick
import QtQuick.Controls
import qs.Commons

AbstractButton {
    id: tool
    property url image
    property string glyph: ""
    property bool selected: false
    implicitWidth: Style.space(26)
    implicitHeight: Style.space(25)
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    Accessible.name: text
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()
    opacity: enabled ? 1 : 0.45
    background: Rectangle {
        radius: 3
        border.color: tool.hovered || tool.selected || tool.visualFocus ? "#3668a9" : "transparent"
        color: tool.down || tool.selected ? "#bad5fb" : tool.hovered || tool.visualFocus ? "#fff2c6" : "transparent"
    }
    contentItem: Item {
        Image {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: tool.down ? 1 : 0
            width: Style.space(16)
            height: width
            source: tool.image
            mipmap: true
        }
        Text {
            Accessible.ignored: true
            anchors.centerIn: parent
            anchors.verticalCenterOffset: tool.down ? 1 : 0
            text: tool.glyph
            textFormat: Text.PlainText
            font.family: Style.font.family
            font.pixelSize: Style.space(21)
            font.bold: true
            color: "#18721e"
        }
    }
    LunaTip { visible: tool.hovered && !tool.down; text: tool.text }
}
