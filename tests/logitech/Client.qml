import QtQuick

Window {
    width: 640
    height: 400
    visible: true
    color: "white"

    TextInput {
        id: source
        text: "设备 · Device"
    }
    MouseArea {
        anchors.fill: parent
        onClicked: {
            source.selectAll()
            source.copy()
            dialog.show()
        }
    }
    Window {
        id: dialog
        width: 320
        height: 200
        color: "blue"
    }
}
