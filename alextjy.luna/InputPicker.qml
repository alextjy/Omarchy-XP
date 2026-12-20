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
    SelectorStyle { control: picker }
}
