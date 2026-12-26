import QtQuick
import QtQuick.Controls
import "Tokens.js" as K1

TextArea {
    property QtObject metrics: Theme
    background: null
    textFormat: TextEdit.PlainText
    wrapMode: TextEdit.Wrap
    selectByMouse: true
    padding: metrics.space(K1.tight)
    color: K1.text
    selectionColor: K1.mark
    selectedTextColor: K1.selectedText
    placeholderTextColor: K1.muted
    font.family: metrics.font.family
    font.pixelSize: metrics.font.body
}
