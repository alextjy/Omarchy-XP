import qs.Commons
import "../k1/qml" as Kit

Kit.ScrollBar {
    metrics: Style
    id: bar
    LunaScrollInput { viewport: bar.parent }
}
