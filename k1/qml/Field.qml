import QtQuick
import QtQuick.Controls
import "Tokens.js" as K1

TextField {
    id: field
    property QtObject metrics: Theme
    property bool inlineEdit: false
    property bool invalid: false
    selectByMouse: true
    implicitHeight: Math.max(field.metrics.space(K1.buttonHeight), contentHeight + topPadding + bottomPadding)
    padding: field.metrics.space(K1.tight)
    leftPadding: field.metrics.space(K1.gap)
    rightPadding: leftPadding
    placeholderTextColor: K1.muted
    color: enabled ? K1.text : K1.disabled
    selectionColor: K1.mark
    selectedTextColor: K1.selectedText
    font.family: field.metrics.font.family
    font.pixelSize: field.metrics.font.body
    background: Rectangle {
        color: field.inlineEdit && !field.activeFocus ? "transparent" : field.enabled ? K1.paper : K1.dialog
        radius: field.metrics.space(K1.radius)
        border.color: field.invalid ? K1.danger : field.activeFocus ? K1.accent
                       : field.inlineEdit ? "transparent" : K1.field
        border.width: field.activeFocus ? 2 : 1
    }
}
