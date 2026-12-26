import QtQuick

LunaField {
    Accessible.name: placeholderText
    Accessible.role: Accessible.EditableText
    Accessible.editable: !readOnly
}
