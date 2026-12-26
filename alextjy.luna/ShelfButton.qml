import qs.Commons
import "../k1/qml" as Kit

Kit.ToolAction {
    property string image
    metrics: Style
    artwork: image ? Qt.resolvedUrl(image) : ""
}
