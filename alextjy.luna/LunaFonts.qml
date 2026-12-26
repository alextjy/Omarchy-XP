import QtQuick
import Quickshell.Io
import qs.Commons
import "../k1/qml" as Kit

QtObject {
    readonly property FileView preferences: FileView {
        path: Qt.resolvedUrl("../k1/fonts/families.json")
        blockAllReads: true
        printErrors: false
    }
    readonly property var families: I18n.parseCatalog(preferences.text())
    readonly property var installed: Qt.fontFamilies()

    // Qt Quick needs one installed family. A comma-separated list can
    // resolve to the shell's icon font, even for ordinary letters.
    readonly property string family: {
        if (Kit.Theme.sans.status === FontLoader.Ready) return Kit.Theme.font.family
        const code = I18n.language
        const local = families[code] ?? families[code.split("-")[0]] ?? []
        return local.concat(families.default ?? []).find(name => installed.includes(name)) ?? "sans-serif"
    }
}
