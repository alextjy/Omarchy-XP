import QtQuick
import "../../k1/qml" as Kit
import "../../k1/qml/Tokens.js" as K1

Kit.ActionButton {
    id: button
    required property var api
    implicitWidth: api.dp(56)
    implicitHeight: api.dp(K1.buttonHeight)
    contentItem: WidgetText {
        api: button.api
        text: button.text
        pixels: K1.caption
        color: button.enabled ? K1.railText : K1.disabled
        style: Text.Normal
    }
}
