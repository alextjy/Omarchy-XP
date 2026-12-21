import QtQuick
import Quickshell.Io
import qs.Commons

QtObject {
    readonly property FileView preferences: FileView {
        path: Qt.resolvedUrl("fonts/families.json")
        blockAllReads: true
        printErrors: false
    }
    readonly property var families: I18n.parseCatalog(preferences.text())
    readonly property var installed: Qt.fontFamilies()

    // Qt Quick needs one installed family. A comma-separated list can
    // resolve to the shell's icon font, even for ordinary letters.
    readonly property string family: {
        const code = I18n.language
        const local = families[code] ?? families[code.split("-")[0]] ?? []
        return local.concat(families.default ?? []).find(name => installed.includes(name)) ?? "sans-serif"
    }
}
