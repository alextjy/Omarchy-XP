import QtQuick
import QtQuick.Controls
import qs.Commons

CheckBox {
    id: option
    property bool wrapLabel: false
    // Keep the indicator bound to the accepted value, even when saving
    // a preference fails or a rule conflicts with another binding.
    signal picked(bool next)
    nextCheckState: () => checkState
    onClicked: picked(!checked)
    padding: 0
    spacing: Style.space(6)
    implicitHeight: wrapLabel ? Math.max(Style.space(24), label.implicitHeight) : Style.space(24)
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    indicator: Image {
        anchors.verticalCenter: parent.verticalCenter
        width: Style.space(13)
        height: width
        source: "art/checkbox.png"
        readonly property int frame: (option.checked ? 4 : 0) + (!option.enabled ? 3 : option.down ? 2 : option.hovered ? 1 : 0)
        sourceClipRect: Qt.rect(0, frame * 13, 13, 13)
        smooth: false
    }
    contentItem: Text {
        id: label
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        verticalAlignment: Text.AlignVCenter
        leftPadding: option.indicator.width + option.spacing
        text: option.text
        wrapMode: option.wrapLabel ? Text.Wrap : Text.NoWrap
        elide: option.wrapLabel ? Text.ElideNone : Text.ElideRight
        color: option.enabled ? "black" : "#77776d"
        LunaFocus {
            visible: option.visualFocus
            x: label.leftPadding - 2
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(label.width - x, Math.ceil(label.paintedWidth) + 4)
            height: Math.ceil(label.paintedHeight) + 2
        }
        LunaTip {
            visible: option.hovered && label.truncated
            text: option.text
        }
    }
}
