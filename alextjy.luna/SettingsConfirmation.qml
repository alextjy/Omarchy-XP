import QtQuick
import qs.Commons
import "../k1/qml/Tokens.js" as K1

Item {
    id: prompt
    required property var strings
    required property bool modified
    required property bool saving
    property var pending: null
    readonly property string action: pending?.action ?? ""
    readonly property bool resetting: action === "reset"
    readonly property bool uninstalling: action === "uninstall"
    readonly property bool stacked: width - buttons.width < Style.space(240)
    signal leave(string action)
    signal resetRequested()
    signal uninstallRequested()
    signal restorePageFocus()

    visible: !!action
    implicitHeight: stacked ? message.implicitHeight + Style.space(6) + buttons.height
                            : Math.max(message.implicitHeight, buttons.height)
    onModifiedChanged: if (!modified && action && !resetting && !uninstalling) cancel()

    // Leaving with drafts needs consent. Reset and uninstall always need it,
    // even when the last draft is saved while the question is on screen.
    function request(next) {
        if (!next || (saving && next !== "reset")) return
        if (!modified && next !== "reset" && next !== "uninstall") {
            clear()
            leave(next)
            return
        }
        pending = {action: next, focus: pending ? pending.focus : Window.activeFocusItem}
        cancelButton.forceActiveFocus(Qt.TabFocusReason)
    }

    function clear() {
        pending = null
    }

    function cancel() {
        if (!pending) return
        const item = pending.focus
        clear()
        if (item?.visible && item.enabled) item.forceActiveFocus(Qt.TabFocusReason)
        else restorePageFocus()
    }

    function accept() {
        if (resetting) {
            // The caller closes the prompt only after the settings write succeeds.
            resetRequested()
            return
        }
        if (!action || saving) return
        const accepted = action
        clear()
        if (accepted === "uninstall") uninstallRequested()
        else leave(accepted)
    }

    Text {
        id: message
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
        width: prompt.stacked ? parent.width : buttons.x - Style.space(8)
        height: prompt.stacked ? implicitHeight : parent.height
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        font.family: Style.font.family
        font.pixelSize: Style.font.body
        color: K1.text
        text: {
            if (prompt.resetting) return prompt.strings.t("settingsResetPrompt")
            if (prompt.uninstalling) return prompt.strings.t(prompt.modified
                ? "settingsUninstallDiscardPrompt" : "settingsUninstallPrompt")
            return prompt.strings.t("settingsDiscardPrompt")
        }
    }
    Row {
        id: buttons
        anchors { right: parent.right; bottom: parent.bottom }
        spacing: Style.space(K1.gap)
        LunaButton {
            id: confirmButton
            width: Math.min(implicitWidth, prompt.width - buttons.spacing - cancelButton.width)
            enabled: prompt.resetting || !prompt.saving
            text: prompt.strings.t(prompt.resetting ? "settingsReset"
                : prompt.uninstalling ? "settingsUninstallConfirm" : "discardChanges")
            Accessible.description: message.text
            onClicked: prompt.accept()
        }
        LunaButton {
            id: cancelButton
            width: Math.min(implicitWidth, prompt.width * 0.4)
            text: prompt.strings.t("cancel")
            primary: true
            Accessible.description: message.text
            KeyNavigation.tab: prompt.uninstalling ? confirmButton : null
            onClicked: prompt.cancel()
        }
    }
}
