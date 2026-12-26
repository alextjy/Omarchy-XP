pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland

MouseArea {
    id: backdrop
    required property PanelWindow panel
    signal outsidePress(var event)
    anchors.fill: parent
    acceptedButtons: Qt.AllButtons
    onPressed: event => outsidePress(event)

    // Only accept the focus change when this press actually dismisses
    // the overlay. A nested picker may have edits or return to Settings.
    function focusBehind() {
        Hyprland.dispatch("function() if hl.plugin.luna and hl.plugin.luna.dismissMenu then hl.plugin.luna.dismissMenu() end end")
    }

    Connections {
        target: Hyprland
        enabled: backdrop.enabled && backdrop.panel.visible
        function onRawEvent(event) {
            if (event.name !== "custom" || !event.data.startsWith("luna-outside,")) return
            const window = backdrop.panel
            if (event.data === "luna-outside," + window.WlrLayershell.namespace + "," + window.screen?.name)
                backdrop.outsidePress(null)
        }
    }
}
