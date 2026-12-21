import QtQuick
import QtQuick.Controls

Rectangle {
    id: note
    required property var api
    color: "#fff6b6"
    border.color: "#e1c85c"
    gradient: Gradient {
        GradientStop { position: 0; color: "#fffbcf" }
        GradientStop { position: 1; color: "#ffed90" }
    }
    ScrollView {
        anchors.fill: parent
        anchors.margins: note.api.dp(6)
        contentWidth: availableWidth
        clip: true
        TextArea {
            id: editor
            background: null
            padding: 0
            Accessible.name: note.api.title
            color: "#433c18"
            font.family: note.api.fontFamily
            font.pixelSize: note.api.dp(15)
            wrapMode: TextEdit.Wrap
            textFormat: TextEdit.PlainText
            selectByMouse: true
            placeholderText: note.api.t("write")
            placeholderTextColor: "#827542"
            // Acknowledgements for older saves can arrive while the next sentence is being typed.
            readonly property string savedText: note.api.options.text ?? ""
            Component.onCompleted: text = savedText
            onSavedTextChanged: if (!activeFocus && !debounce.running && text !== savedText) text = savedText
            onTextChanged: {
                if (text.length > 8192) remove(8192, length)
                if (activeFocus) debounce.restart()
            }
            onActiveFocusChanged: if (!activeFocus && debounce.running) commit()
            function commit() {
                debounce.stop()
                if (text !== savedText) note.api.save({text})
            }
            Timer { id: debounce; interval: 400; onTriggered: editor.commit() }
            Component.onDestruction: if (debounce.running) commit()
        }
    }
}
