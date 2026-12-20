import QtQuick
import qs.Commons

QtObject {
    id: fonts
    // QML takes a single family name. A comma-separated string can resolve
    // to the icon font for the entire label, including Latin characters.
    readonly property string family: {
        if (I18n.language === "zh-CN" && Qt.fontFamilies().includes("SimSun")) return "SimSun"
        if (I18n.language === "zh-TW" && Qt.fontFamilies().includes("PMingLiU")) return "PMingLiU"
        return "Tahoma"
    }
    readonly property string caption: Qt.fontFamilies().includes("Trebuchet MS") ? "Trebuchet MS" : family
    readonly property string heading: Qt.fontFamilies().includes("Franklin Gothic Medium")
        ? "Franklin Gothic Medium" : caption
    readonly property string welcome: Qt.fontFamilies().includes("Arial") ? "Arial" : "Liberation Sans"
    // Register Wine's compatible faces only in this process and only when
    // the system does not already supply Tahoma.
    readonly property bool bundled: !Qt.fontFamilies().includes("Tahoma")
    readonly property FontLoader regular: FontLoader { source: fonts.bundled ? "fonts/tahoma.ttf" : "" }
    readonly property FontLoader bold: FontLoader { source: fonts.bundled ? "fonts/tahomabd.ttf" : "" }
}
