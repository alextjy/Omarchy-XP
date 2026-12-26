import QtQuick

// Luna's pushbutton has five frames, each stretched only in its centre.
BorderImage {
    required property bool hot
    required property bool down
    required property bool primary
    property bool available: true
    smooth: false
    border { left: 8; right: 8; top: 9; bottom: 9 }
    source: !available ? "../controls/button-disabled.png" : down ? "../controls/button-down.png"
          : hot ? "../controls/button-hot.png" : primary ? "../controls/button-default.png" : "../controls/button-normal.png"
}
