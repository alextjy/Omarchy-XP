pragma Singleton
import QtQuick
import "../icons/pearl.js" as Pearl

QtObject {
    readonly property var names: Pearl.names()

    function source(name: string, size: int): url {
        if (!name || size <= 0) return ""
        return "data:image/svg+xml," + encodeURIComponent(Pearl.svg(name, size))
    }
}
