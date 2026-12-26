import qs.Commons
import "../k1/qml" as Kit

Kit.SearchField {
    metrics: Style
    required property var strings
    clearLabel: strings.t("settingsClear")
    searchIcon: Qt.resolvedUrl("art/search.png")
}
