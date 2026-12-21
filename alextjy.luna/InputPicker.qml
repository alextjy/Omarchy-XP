import QtQuick
import qs.Commons
import qs.Ui as Ui

Ui.Dropdown {
    id: picker
    required property string selection
    rowHeight: Style.space(23)
    foreground: "black"
    background: "white"
    accent: "#316ac5"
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
