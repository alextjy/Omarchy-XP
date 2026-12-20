import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell.Services.UPower

// One listener per shell, including when multiple monitors have a taskbar.
Item {
    id: sounds
    required property var shell
    readonly property var notifications: shell?.services?.["omarchy.notifications"] ?? null
    readonly property string directory: Quickshell.env("HOME") + "/.config/omarchy/plugins/alextjy.luna/sounds/stereo/"
    property bool audible: false

    function play(name) {
        if (!audible || !/^[a-z-]+$/.test(name)) return
        if (name.startsWith("dialog-")) {
            attention.stop()
            dialogShown.restart()
        }
        Quickshell.execDetached(["pw-play", "--media-role=Event", "--latency=20ms", directory + name + ".wav"])
    }

    Process {
        command: ["gsettings", "get", "org.gnome.desktop.sound", "event-sounds"]
        running: true
        stdout: StdioCollector { onStreamFinished: sounds.audible = text.trim() !== "false" }
    }
    Process {
        command: ["gsettings", "monitor", "org.gnome.desktop.sound", "event-sounds"]
        running: true
        stdout: SplitParser { onRead: line => sounds.audible = !line.endsWith("false") }
    }

    Connections {
        target: Hyprland
        function onRawEvent(event) {
            if (event.name === "urgent" && !dialogShown.running) attention.restart()
            if (event.name !== "custom") return
            switch (event.data) {
            case "luna-sound,minimize":
                restore.stop()
                sounds.play("window-minimized")
                break
            case "luna-sound,restore": restore.restart(); break
            case "luna-sound,bell": sounds.play("bell"); break
            }
        }
    }
    // Hyprland clears and reapplies maximization around workspace moves.
    Timer { id: restore; interval: 35; onTriggered: sounds.play("window-unminimized") }
    // Qt also marks a newly opened question dialog as demanding attention.
    Timer { id: attention; interval: 110; onTriggered: sounds.play("window-attention") }
    Timer { id: dialogShown; interval: 500 }

    Connections {
        target: sounds.shell?.shutdownCover ?? null
        function onActiveChanged() {
            if (target.active) sounds.play("system-shutdown")
        }
    }
    Connections {
        target: sounds.shell
        function onSessionLockedChanged() {
            sounds.play(target.sessionLocked ? "desktop-logout" : "desktop-login")
        }
    }
    Connections {
        target: sounds.notifications
        ignoreUnknownSignals: true
        // Only a newly visible toast changes arriving. Replacements, quiet
        // notifications and restored history never reach this point.
        function onArrivingChanged() {
            const note = target.refs?.[target.arriving]
            if (!note || target.doNotDisturb || note.hints?.["suppress-sound"]) return
            const category = note.hints?.category
            if (note.appIcon === "battery-caution") sounds.play("battery-low")
            else if (category === "email.arrived") sounds.play("message-new-email")
            else if (category === "device.error") sounds.play("device-added-error")
            else if (category === "transfer.complete") sounds.play("complete")
            else if (category === "call.incoming") sounds.play("phone-incoming-call")
            else if (category === "call.outgoing") sounds.play("phone-outgoing-calling")
            else if (category === "im.received") sounds.play("message")
            else sounds.play(note.urgency === 2 ? "dialog-error" : "message-new-instant")
        }
    }

    readonly property bool critical: !!UPower.displayDevice?.isPresent &&
        UPower.displayDevice.state === UPowerDeviceState.Discharging && UPower.displayDevice.percentage <= 0.05
    onCriticalChanged: if (critical) play("battery-caution")
    Connections {
        target: UPower
        function onOnBatteryChanged() {
            if (UPower.displayDevice?.isPresent)
                sounds.play(UPower.onBattery ? "device-removed" : "device-added")
        }
    }
    Process {
        // Filter out the separate interfaces of a composite USB device.
        command: ["udevadm", "monitor", "--udev", "--subsystem-match=usb/usb_device"]
        running: true
        stdout: SplitParser {
            onRead: line => {
                if (/^UDEV.*\]\s+add\s/.test(line)) sounds.play("device-added")
                else if (/^UDEV.*\]\s+remove\s/.test(line)) sounds.play("device-removed")
            }
        }
    }
}
