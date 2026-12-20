import QtQuick
import qs.Commons

Image {
    id: avatar
    readonly property var names: [
        "airplane", "astronaut", "ball", "beach", "butterfly", "car",
        "cat", "chess", "dirt-bike", "dog", "drip", "duck",
        "fish", "frog", "guest", "guitar", "horses", "kick",
        "lift-off", "palm-tree", "pink-flower", "red-flower", "skater", "snowflake"
    ]
    readonly property string saved: {
        const value = choice.text.trim()
        return names.includes(value) || value.startsWith("data:image/png;base64,")
            || value.startsWith("file:///") ? value : names[0]
    }
    property string picture: saved
    source: {
        if (picture.startsWith("data:image/png;base64,") || picture.startsWith("file:///")) return picture
        return Qt.resolvedUrl("avatars/" + (names.includes(picture) ? picture : names[0]) + ".png")
    }
    fillMode: Image.PreserveAspectCrop
    autoTransform: true
    mipmap: true
    clip: true

    WatchedFile {
        id: choice
        path: I18n.configHome + "/omarchy/luna-avatar"
    }
}
