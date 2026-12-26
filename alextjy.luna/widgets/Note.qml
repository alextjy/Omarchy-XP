import QtQuick
import QtQuick.Controls
import "../../k1/qml" as Kit
import "../../k1/qml/Tokens.js" as K1

Rectangle {
    id: note
    required property var api
    color: K1.noteGold
    border.color: K1.noteEdge
    gradient: Gradient {
        GradientStop { position: 0; color: K1.noteLight }
        GradientStop { position: 1; color: K1.noteGold }
    }
    ScrollView {
        anchors.fill: parent
        anchors.margins: note.api.dp(K1.gap)
        contentWidth: availableWidth
        clip: true
        Kit.Editor {
            id: editor
            padding: 0
            Accessible.name: note.api.title
            color: K1.warmInk
            font.family: note.api.readingFamily
            font.pixelSize: note.api.dp(K1.body)
            placeholderText: note.api.t("write")
            placeholderTextColor: K1.warmText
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
