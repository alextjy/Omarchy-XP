import QtQuick
import QtTest

Item {
    width: 320
    height: 200
    Loader {
        id: editor
        anchors.fill: parent
        active: false
        source: "../capture/Logitech.qml"
        onLoaded: item.start("en", Qt.size(640, 400))
    }
    TextInput { id: target; visible: false }

    TestCase {
        name: "LogitechView"
        when: windowShown

        function start() {
            editor.active = true
            compare(editor.status, Loader.Ready)
            tryVerify(() => editor.item.ready || !!editor.item.problem, 8000)
            compare(editor.item.problem, "")
        }

        function test_dialogClipboardAndReload() {
            start()
            mouseClick(editor.item, 160, 100)
            tryCompare(editor.item, "hasDialog", true)
            tryVerify(() => {
                target.clear()
                target.paste()
                return target.text === "设备 · Device"
            })
            editor.item.closeDialog()
            tryCompare(editor.item, "hasDialog", false)
            editor.active = false
            wait(1)
            start()
            editor.active = false
        }
    }
}
