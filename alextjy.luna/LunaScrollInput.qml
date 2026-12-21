import QtQuick

Loader {
    required property Item viewport
    active: !!viewport
    source: Qt.resolvedUrl("capture/").toString().replace(/^qs:/, "file:") + "Scroll.qml"
}
