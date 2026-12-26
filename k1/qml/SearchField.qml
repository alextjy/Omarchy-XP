import QtQuick
import QtQuick.Controls
import "Tokens.js" as K1

Field {
    id: field
    required property string clearLabel
    property url searchIcon: Icons.source("lens", 16)
    signal clearRequested()
    height: field.metrics.space(K1.buttonHeight)
    leftPadding: field.metrics.space(K1.section)
    rightPadding: clearButton.visible ? clearButton.width : field.metrics.space(K1.tight)
    Accessible.name: placeholderText
    Image {
        x: field.metrics.space(K1.gap)
        anchors.verticalCenter: parent.verticalCenter
        source: field.searchIcon
        width: field.metrics.space(16)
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
        Accessible.name: field.clearLabel
        contentItem: Text {
            text: "×"
            font.family: field.metrics.font.family
            font.pixelSize: field.metrics.space(K1.heading)
            color: clearButton.hovered ? K1.danger : K1.muted
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        onClicked: field.clearRequested()
        Tip {
            metrics: field.metrics
            visible: clearButton.hovered && !clearButton.down
            text: clearButton.Accessible.name
        }
    }
}
