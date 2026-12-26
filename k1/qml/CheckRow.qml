pragma ComponentBehavior: Bound
import QtQuick
import "Tokens.js" as K1

Check {
    id: option
    width: parent.width
    wrapLabel: true
    implicitHeight: Math.max(option.metrics.space(K1.row), label.implicitHeight + option.metrics.space(K1.inset))
    Binding {
        target: option.indicator
        property: "x"
        value: option.width - option.indicator.width - option.metrics.space(K1.gap)
    }
    contentItem: Text {
        id: label
        Accessible.ignored: true
        text: option.text
        textFormat: Text.PlainText
        font.family: option.metrics.font.family
        font.pixelSize: option.metrics.font.body
        leftPadding: option.metrics.space(K1.tight)
        rightPadding: option.indicator.width + option.metrics.space(K1.group)
        color: option.enabled ? K1.text : K1.disabled
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
    }
    background: Rectangle {
        color: option.down ? K1.mark : option.hovered ? K1.hover : "transparent"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: K1.rule }
        FocusRing { anchors.fill: parent; anchors.margins: 2; visible: option.visualFocus; ink: K1.focus }
    }
}
