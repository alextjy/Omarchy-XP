import QtQuick
import qs.Commons
import qs.Ui as Ui
import "../k1/qml/Tokens.js" as K1

Ui.Dropdown {
    id: picker
    required property string selection
    rowHeight: Style.space(K1.buttonHeight)
    foreground: K1.text
    background: K1.paper
    accent: K1.blue
    Binding on value { value: picker.selection }
    Accessible.role: Accessible.ComboBox
    Accessible.name: label || currentLabel()
    Accessible.description: currentLabel() === Accessible.name ? "" : currentLabel()
    Accessible.expandable: true
    Accessible.expanded: popupOpen
    Accessible.focusable: true
    Accessible.focused: !!skin.trigger?.activeFocus
    Accessible.onPressAction: if (visible && enabled) {
        skin.trigger?.forceActiveFocus()
        toggle()
    }
    SelectorStyle { id: skin; control: picker }
}
