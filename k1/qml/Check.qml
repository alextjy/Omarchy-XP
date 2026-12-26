import QtQuick
import QtQuick.Controls
import "Tokens.js" as K1

CheckBox {
    id: option
    property QtObject metrics: Theme
    property bool wrapLabel: false
    // Keep the indicator bound to the accepted value, even when saving
    // a preference fails or a rule conflicts with another binding.
    signal picked(bool next)
    nextCheckState: () => checkState
    onClicked: picked(!checked)
    padding: 0
    spacing: option.metrics.space(K1.gap)
    implicitHeight: Math.max(option.metrics.space(K1.buttonHeight), label.implicitHeight)
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    indicator: CheckMark {
        anchors.verticalCenter: parent.verticalCenter
        metrics: option.metrics
        checked: option.checked
        hot: option.hovered
        down: option.down
    }
    contentItem: Text {
        id: label
        textFormat: Text.PlainText
        font.family: option.metrics.font.family
        font.pixelSize: option.metrics.font.body
        verticalAlignment: Text.AlignVCenter
        leftPadding: option.indicator.width + option.spacing
        text: option.text
        wrapMode: option.wrapLabel ? Text.Wrap : Text.NoWrap
        elide: option.wrapLabel ? Text.ElideNone : Text.ElideRight
        color: option.enabled ? K1.text : K1.disabled
        FocusRing {
            visible: option.visualFocus
            x: label.leftPadding - 2
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(label.width - x, Math.ceil(label.paintedWidth) + 4)
            height: Math.ceil(label.paintedHeight) + 2
        }
        Tip {
            metrics: option.metrics
            visible: option.hovered && label.truncated
            text: option.text
        }
    }
}
