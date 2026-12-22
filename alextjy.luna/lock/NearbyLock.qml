pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.Commons as Commons
import "Nearby.js" as Nearby

Item {
    id: phone
    required property var host
    required property bool secure
    readonly property bool luna: Commons.Color.shellValues["lock.layout"] === "alextjy.luna"
    readonly property var options: {
        try { return Nearby.normalize(JSON.parse(settings.text).nearby) }
        catch (_) { return Nearby.normalize(null) }
    }
    readonly property string bindingId: luna && options.mode !== "off" ? options.fingerprint : ""
    readonly property bool lidMode: !!bindingId && options.mode === "lid"
    readonly property string policy: JSON.stringify(options)
    readonly property bool watching: !!bindingId && (!host.sessionLocked || ownLock)
    property bool ownLock: false
    property var lidClosed: null
    property double openedAt: 0
    property double touched: 0
    property double since: 0
    property var signalState: Nearby.initial()

    Commons.WatchedFile {
        id: settings
        path: phone.luna ? Commons.I18n.configHome + "/omarchy/luna-settings.json" : ""
    }

    function clearReadings() {
        touched = 0
        since = Date.now()
        signalState = Nearby.initial()
    }

    function reset() {
        ownLock = false
        openedAt = 0
        clearReadings()
    }

    onLidModeChanged: lidClosed = null
    onBindingIdChanged: {
        reset()
        // Replace the process even when one valid phone replaces another.
        radio.active = false
        Qt.callLater(sync)
    }
    onPolicyChanged: reset()
    function sync() {
        radio.active = watching
    }
    onWatchingChanged: Qt.callLater(sync)
    Component.onCompleted: sync()

    Connections {
        target: phone.host
        function onLockRequestedChanged() { phone.reset() }
        function onEnteredPasswordChanged() { if (phone.host.enteredPassword.length) phone.reset() }
        function onAuthenticatingPasswordChanged() { if (phone.host.authenticatingPassword) phone.reset() }
    }

    function status() {
        return {rssi: Nearby.fresh(signalState, Date.now()) ? signalState.level : null,
                armed: signalState.armed, failed: !!radio.item?.failed, lidFailed: !!lid.item?.failed}
    }

    function requestLock() {
        if (!watching || host.sessionLocked || host.currentlyLocked() || host.strandedLock || host.previewVisible) return
        // Claim only the lock requested synchronously here. The standard
        // command also locks 1Password, resets the layout and ends the saver.
        if (host.beginLock()) {
            ownLock = lidMode || options.mode === "auto" || options.mode === "touch"
            Quickshell.execDetached(["omarchy", "system", "lock"])
        }
    }

    function considerLock(now) {
        if (!lidMode && Nearby.shouldLock(signalState, now, idle.isIdle)) requestLock()
    }

    function lidEvent(closed, sleeping, at) {
        if (!lidMode) return
        // Use the first report as a baseline, including startup in clamshell mode.
        // An open switch during suspend is confirmed again by logind on resume.
        if (sleeping && !closed) {
            if (lidClosed === false) reset()
            return
        }
        const previous = lidClosed
        lidClosed = closed
        if (previous === null || previous === closed) return
        clearReadings()
        if (closed) {
            openedAt = 0
            requestLock()
        } else if (ownLock && host.lockRequested) {
            openedAt = at
        }
    }

    function considerReturn(now) {
        if (!ownLock || !secure || !host.lockRequested || host.strandedLock || host.previewVisible
                || !host.passwordPamConfigured || host.authenticatingPassword || host.enteredPassword.length
                || !host.hasRealScreen() || !Nearby.mayReturn(signalState, options.mode, now, touched, openedAt)) return
        settings.reread()
        if (!ownLock || !watching) return
        reset()
        host.finishUnlock()
    }

    function input() {
        if (ownLock && secure && options.mode === "touch") touched = Date.now()
    }

    function sample(fingerprint, rssi, at) {
        if (!watching || (lidMode && lidClosed) || fingerprint !== options.fingerprint || at <= since || at <= signalState.last
                || (ownLock && !secure)) return
        signalState = Nearby.observe(signalState, rssi, at, options)
        if (ownLock) considerReturn(Date.now())
        else considerLock(Date.now())
    }

    Loader {
        id: lid
        active: phone.lidMode
        sourceComponent: NearbyRadio {
            identity: ""
            monitorLid: true
            onLidState: (closed, sleeping, at) => phone.lidEvent(closed, sleeping, at)
            onReset: {
                phone.lidClosed = null
                phone.reset()
            }
        }
    }
    Loader {
        id: radio
        active: false
        sourceComponent: NearbyRadio {
            identity: phone.options.fingerprint
            onDisconnected: {
                phone.touched = 0
                phone.signalState = Nearby.disconnected(phone.signalState)
            }
            onReset: sleep => {
                if (sleep && phone.lidMode) phone.clearReadings()
                else phone.reset()
            }
            onReading: (fingerprint, rssi, at) => phone.sample(fingerprint, rssi, at)
        }
    }
    IdleMonitor {
        id: idle
        timeout: 5
        respectInhibitors: false
        enabled: !!phone.bindingId && !phone.lidMode
        // The compositor can consume a wake gesture before the lock surface
        // receives it, especially while the display is powered down.
        onIsIdleChanged: if (enabled && !isIdle) phone.input()
    }
    Timer {
        interval: 1000
        running: phone.watching
        repeat: true
        property double previous: 0
        onRunningChanged: previous = Date.now()
        onTriggered: {
            const now = Date.now()
            if (phone.lidMode) {
                if (phone.openedAt && (now < phone.openedAt || now - phone.openedAt >= Nearby.lidWindowMs))
                    phone.reset()
            } else if (now < previous || now - previous > 6000) phone.reset()
            previous = now
            phone.considerLock(now)
        }
    }
}
