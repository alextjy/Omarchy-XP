pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: clock
    required property var api
    readonly property bool analog: api.spec.template === "analog-clock"
    readonly property date time: {
        const now = api.now
        if (api.options.offset == null) return now
        return new Date(now.getTime() + (now.getTimezoneOffset() + api.options.offset) * 60000)
    }
    readonly property bool seconds: api.options.seconds !== false
    readonly property string format: (api.options.twelveHour ? "h:mm" : "hh:mm")
        + (seconds ? ":ss" : "") + (api.options.twelveHour ? " AP" : "")

    Rectangle {
        id: face
        visible: clock.analog
        anchors.centerIn: parent
        width: Math.min(parent.width, parent.height)
        height: width
        radius: width / 2
        border.color: "#225eaa"
        border.width: Math.max(2, width * .028)
        gradient: Gradient {
            GradientStop { position: 0; color: "#abcdfb" }
            GradientStop { position: .32; color: "#ffffff" }
            GradientStop { position: 1; color: "#dae8ff" }
        }
        Repeater {
            model: clock.analog ? 60 : 0
            delegate: Rectangle {
                required property int index
                width: face.width * (index % 5 ? .006 : .014)
                height: face.height * (index % 5 ? .025 : .05)
                color: index % 5 ? "#6c92bf" : "#164d93"
                x: (face.width - width) / 2
                y: face.height * .05
                transform: Rotation {
                    origin.x: parent.width / 2
                    origin.y: face.height * .45
                    angle: parent.index * 6
                }
            }
        }
        Repeater {
            model: clock.analog ? 12 : 0
            delegate: Text {
                required property int index
                text: index || 12
                x: face.width * (.5 + .345 * Math.sin(index * Math.PI / 6)) - width / 2
                y: face.height * (.5 - .345 * Math.cos(index * Math.PI / 6)) - height / 2
                font.family: clock.api.fontFamily
                font.bold: true
                font.pixelSize: face.width * .093
                color: "#10336c"
            }
        }
        component Hand: Rectangle {
            x: (face.width - width) / 2
            y: face.height / 2 - height
            transformOrigin: Item.Bottom
            color: "#10336c"
            radius: width / 2
        }
        Hand {
            width: face.width * .039
            height: face.height * .225
            rotation: clock.time.getHours() * 30 + clock.time.getMinutes() * .5
        }
        Hand {
            width: face.width * .027
            height: face.height * .32
            rotation: clock.time.getMinutes() * 6 + clock.time.getSeconds() * .1
        }
        Hand {
            visible: clock.seconds
            color: "#de351d"
            width: Math.max(1, face.width * .012)
            height: face.height * .412
            rotation: clock.time.getSeconds() * 6
        }
        Rectangle {
            anchors.centerIn: parent
            width: face.width * .07
            height: width
            radius: width / 2
            color: "#f75819"
        }
    }
    Column {
        visible: !clock.analog
        width: parent.width
        anchors.verticalCenter: parent.verticalCenter
        WidgetText {
            api: clock.api
            width: parent.width
            height: clock.height * .57
            text: clock.time.toLocaleTimeString(api.locale, clock.format)
            font.bold: true
            fontSizeMode: Text.Fit
            font.pixelSize: height
        }
        WidgetText {
            api: clock.api
            width: parent.width
            height: clock.height * .3
            text: api.options.label || clock.time.toLocaleDateString(api.locale, Locale.LongFormat)
            color: api.accent
        }
    }
}
