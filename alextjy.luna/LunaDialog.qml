import qs.Commons
import "../k1/qml" as Kit

Kit.DialogFrame {
    required property var strings
    metrics: Style
    // A layer-shell dialog can own the keyboard while its parent window stays active.
    captionActive: true
    closeLabel: strings.t("close")
}
