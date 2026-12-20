import QtQuick

// Omarchy passes only the four splash colors to early boot. Keep its own
// window and input handlers underneath, including every unlock retry.
NativeSplash {
  id: window

  Loader {
    anchors.fill: parent
    active: window.colors.background === "#003399"
         && window.colors.foreground === "#ffffff"
         && window.colors.accent === "#a9d2ff"
         && window.colors.error === "#ffbc98"
    visible: (window.shell.phase === "splash" || window.shell.phase === "progress")
          && !window.shell.message
    source: "LunaBoot.qml"
  }
}
