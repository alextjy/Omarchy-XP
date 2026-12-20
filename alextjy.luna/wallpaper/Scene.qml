pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: scene
    required property string name
    required property url imageUrl
    required property size decodeSize
    property real seconds: 0
    property bool playing: false
    property bool onBattery: false
    onNameChanged: seconds = 0
    readonly property int rate: {
        switch (name) {
        case "bliss": case "red-moon-desert": return onBattery ? 12 : 20
        case "follow": case "azul": return onBattery ? 20 : 30
        default: return onBattery ? 15 : 30
        }
    }

    // Keep all geometry at its rest pose until the still has dissolved.
    readonly property bool sharedImage: name === "red-moon-desert" || name === "autumn"
    readonly property real intro: 1
    readonly property real fade: Math.min(1, Math.max(0, (seconds-.12)/(intro-.12)))
    readonly property real motion: Math.max(0,seconds-intro)
    readonly property real ramp: Math.min(1,motion/1.82)
    readonly property real strength: ramp*ramp*(3-2*ramp)
    // Only the opening uses absolute time. Reduce the clock in double
    // precision before sending it to the GPU. A frame can straddle the seam.
    // Two circuits of the 4320 px cloud field give 7.2, 8 or 9.6 px/s.
    readonly property real period: {
        switch (name) {
        case "bliss": return 1200
        case "stonehenge": return 1080
        case "azul": return 900
        default: return 480
        }
    }
    readonly property real cycle: (motion % period) / period
    // Each leaf can take up to 34 seconds to detach for the first time.
    readonly property real warmup: name === "autumn" ? 36 : 2
    readonly property bool ready: plate.status === Image.Ready && world.status === Loader.Ready
        && (fade >= 1 || still.status === Image.Ready)

    Timer {
        property double last: 0
        interval: Math.round(1000 / scene.rate)
        running: scene.playing && scene.ready
        repeat: true
        onRunningChanged: last = Date.now()
        onTriggered: {
            const now = Date.now()
            const dt = Math.max(0, Math.min(now - last, interval * 2)) / 1000
            last = now
            // Keep the opening and first leaf releases out of the loop.
            // Carry any fraction of the tick beyond the boundary forward.
            const next = scene.seconds + dt
            scene.seconds = next >= scene.period + scene.intro + scene.warmup
                ? next - scene.period : next
        }
    }

    Image {
        id: still
        z: 2
        anchors.fill: parent
        source: scene.fade < 1 ? scene.imageUrl : ""
        sourceSize: scene.decodeSize
        fillMode: Image.PreserveAspectCrop
        opacity: 1-scene.fade*scene.fade*(3-2*scene.fade)
        asynchronous: true
    }
    Image {
        id: plate
        anchors.fill: parent
        source: scene.sharedImage ? scene.imageUrl : scene.name ? scene.name + ".webp" : ""
        sourceSize: scene.decodeSize
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        // The opaque light pass already covers these entire views.
        visible: scene.ready && (scene.name === "home" || scene.name === "red-moon-desert")
        cache: scene.sharedImage
    }

    component Material: Image {
        visible: false
        cache: false
    }
    Material {
        id: weather
        source: scene.name === "follow" ? "irradiance.png" : "weather.png"
    }

    // All positions, roots and joints are in the same 3840 x 2160 camera.
    // Match Qt's integer crop rectangle on every output, including HiDPI.
    Loader {
        id: world
        active: plate.status === Image.Ready
        visible: scene.ready
        readonly property int columns: plate.implicitWidth
        readonly property int rows: plate.implicitHeight
        readonly property real sx: scene.width / Math.max(1, columns)
        readonly property real sy: scene.height / Math.max(1, rows)
        readonly property int cropWidth: Math.max(1, sx < sy ? Math.floor(sx / sy * columns) : columns)
        readonly property int cropHeight: Math.max(1, sy < sx ? Math.floor(sy / sx * rows) : rows)
        x: -Math.ceil((columns-cropWidth)/2) * scene.width/cropWidth
        y: -Math.ceil((rows-cropHeight)/2) * scene.height/cropHeight
        transform: Scale {
            xScale: scene.width / world.cropWidth * world.columns / 3840
            yScale: scene.height / world.cropHeight * world.rows / 2160
        }
        sourceComponent: {
            switch (scene.name) {
            case "bliss": case "stonehenge": return meadow
            case "home": return home
            case "red-moon-desert": return desert
            case "follow": return follow
            case "autumn": return autumn
            case "azul": return azul
            default: return null
            }
        }
    }

    component Surface: ShaderEffect {
        required property string program
        property vector4d bounds: Qt.vector4d(0, 0, 3840, 2160)
        property vector4d params: Qt.vector4d(0, 0, 0, 0)
        property var atlas: null
        property var guide: null
        readonly property var plate: scene.baseImage
        readonly property var weather: scene.air
        readonly property real cycle: scene.cycle
        readonly property real period: scene.period
        readonly property real strength: scene.strength
        x: bounds.x
        y: bounds.y
        width: bounds.z
        height: bounds.w
        vertexShader: program + ".vert.qsb"
        fragmentShader: program + ".frag.qsb"
    }
    readonly property var baseImage: plate
    readonly property var air: weather

    component Light: Surface {
        blending: false
        mesh: Qt.size(72, 36)
    }
    component Cloud: Light {
        program: "sky"
        mesh: Qt.size(110, 54)
        atlas: Material { source: scene.name ? scene.name + "-sky.png" : "" }
        guide: Material { source: scene.name === "bliss" ? "ridge.png" : "" }
    }
    component Population: Surface {
        mesh: Qt.size(1, 4 * params.x - 1)
    }

    Component {
        id: meadow
        Item {
            id: field
            readonly property bool rocks: scene.name === "stonehenge"
            Cloud {
                id: sky
                bounds: Qt.vector4d(0, 0, 3840, field.rocks ? 1152 : 1472)
                params: field.rocks ? Qt.vector4d(.988,.988,1,-1) : Qt.vector4d(.972,.969,.976,0)
            }
            Light {
                program: "pasture"
                atlas: sky.atlas
                bounds: Qt.vector4d(0,sky.height,3840,2160-sky.height)
                params: Qt.vector4d(.12, field.rocks ? .155 : .065, field.rocks ? 1 : 0,
                                    field.rocks ? 1718 : 1480)
                mesh: Qt.size(160, field.rocks ? 78 : 34)
            }
            Material {
                id: sward
                source: field.rocks ? "sward.png" : ""
                smooth: false
            }
            Repeater {
                model: field.rocks ? sward.implicitHeight / 3 : 0
                delegate: Surface {
                    required property int index
                    program: "grass"
                    atlas: sward
                    bounds: Qt.vector4d(0,1690,3840,510)
                    params: Qt.vector4d(sward.implicitWidth, index, sward.implicitHeight, 0)
                    mesh: Qt.size(1, 6 * sward.implicitWidth - 1)
                }
            }
            Repeater {
                model: field.rocks ? 0 : 2
                delegate: Population {
                    required property int index
                    program: "blade"
                    bounds: Qt.vector4d(0,1930,3840,248)
                    params: Qt.vector4d(7500,7500*index,.72,0)
                }
            }
        }
    }

    Component {
        id: home
        Item {
            Material { id: flowers; source: "flowers.png" }
            Material { id: herbs; source: "herbs.png" }
            Material { id: geranium; source: "geranium.png" }
            Light {
                program: "glass"
                bounds: Qt.vector4d(2130,352,462,229)
                mesh: Qt.size(10, 5)
            }
            Repeater {
                // Bloom bounds, root and calyx in the camera plane.
                model: [[58,102,43,39,118,289,81,130], [125,47,130,93,224,231,191,115],
                        [285,88,60,82,310,237,324,107], [312,20,133,103,326,245,374,84],
                        [460,55,51,76,451,219,487,116], [550,201,129,106,552,344,610,265]]
                delegate: Surface {
                    required property var modelData
                    program: "flower"
                    atlas: flowers
                    mesh: Qt.size(12, 40)
                    bounds: Qt.vector4d(890+modelData[0],1200+modelData[1],modelData[2],modelData[3])
                    params: Qt.vector4d(890+modelData[4],1200+modelData[5],890+modelData[6],1200+modelData[7])
                }
            }
            Repeater {
                model: [[7,76,95,76,94,111],[107,41,85,48,184,76],
                        [185,26,68,54,240,70],[248,21,74,49,298,62],
                        [342,4,104,64,429,60],[454,66,106,68,468,107],
                        [5,179,123,73,115,211]]
                delegate: Surface {
                    required property var modelData
                    program: "herb"
                    atlas: geranium
                    bounds: Qt.vector4d(890+modelData[0],1370+modelData[1],modelData[2],modelData[3])
                    params: Qt.vector4d(890+modelData[4],1370+modelData[5],1,0)
                    mesh: Qt.size(9,7)
                }
            }
            Repeater {
                model: [[0,218,160],[218,440,322],[440,687,527],[687,920,773],
                        [1400,1620,1532],[1620,1686,1649],[1686,1832,1746],[1832,2012,1868],
                        [2012,2171,2025],[2171,2260,2150],[2260,2376,2235],[2376,2536,2420]]
                delegate: Surface {
                    required property var modelData
                    program: "herb"
                    atlas: herbs
                    bounds: Qt.vector4d(modelData[0],1400,modelData[1]-modelData[0],760)
                    params: Qt.vector4d(modelData[2],1960,0,0)
                    mesh: Qt.size(3, 6)
                }
            }
            Population {
                program: "sprig"
                atlas: Material { source: "sprigs.png" }
                params: Qt.vector4d(7000,0,0,0)
            }
        }
    }

    Component {
        id: desert
        Item {
            Material { id: relief; source: "saltation.png" }
            Light {
                program: "spindrift"
                bounds: Qt.vector4d(0,384,3840,816)
                atlas: relief
                mesh: Qt.size(112,28)
            }
            Population {
                program: "sand"
                params: Qt.vector4d(4600,0,0,0)
                atlas: relief
            }
        }
    }

    Component {
        id: follow
        Item {
            Light { program: "seabed"; atlas: scene.air; mesh: Qt.size(140,72) }
            Material { id: tang; source: "tang.png" }
            Material { id: butterfly; source: "butterfly.png" }
            Material { id: tangBody; source: "tang-sections.png" }
            Material { id: butterflyBody; source: "butterfly-sections.png" }
            Repeater {
                model: [[-516,504],[-357,1168],[310,554],[1525,515],
                        [1071,760],[105,952],[716,1376],[1730,1215],[2440,500]]
                delegate: Surface {
                    required property int index
                    required property var modelData
                    readonly property bool leader: index === 8
                    program: "fish"
                    atlas: leader ? butterfly : tang
                    guide: leader ? butterflyBody : tangBody
                    bounds: Qt.vector4d(modelData[0],modelData[1],leader ? 980 : 750,leader ? 910 : 560)
                    params: Qt.vector4d(index*2.39,leader ? 1 : 0,(8-index)*.007,0)
                    mesh: Qt.size(88,48)
                }
            }
            Population { program: "plankton"; params: Qt.vector4d(235,0,0,0) }
        }
    }

    Component {
        id: autumn
        Item {
            Material { id: maple; source: "maple.png" }
            Material { id: falling; source: "fall.png" }
            Light {
                program: "canopy"
                mesh: Qt.size(120,72)
            }
            Population {
                program: "twig"
                params: Qt.vector4d(6600,0,0,0)
                atlas: Material { source: "twigs.png" }
                guide: maple
            }
            Repeater {
                model: 2
                delegate: Surface {
                    required property int index
                    program: "drift"
                    params: Qt.vector4d(24,0,1-index,Math.min(scene.warmup,scene.motion))
                    mesh: Qt.size(8,10*params.x-1)
                    atlas: falling
                    guide: maple
                }
            }
        }
    }

    Component {
        id: azul
        Item {
            Cloud {
                params: Qt.vector4d(.945,.973,.969,1)
                bounds: Qt.vector4d(0,0,3840,1600)
            }
            Light {
                program: "ocean"
                bounds: Qt.vector4d(0,1584,3840,576)
                mesh: Qt.size(256,112)
                atlas: Material { source: "lagoon.png" }
                guide: rig
            }
            Material { id: rig; source: "rig.png" }
            Surface {
                program: "palm"
                bounds: Qt.vector4d(2118,1134,980,504)
                atlas: Material { source: "fronds.png" }
                mesh: Qt.size(98,40)
            }
            Surface {
                program: "yacht"
                bounds: Qt.vector4d(490,1260,350,400)
                atlas: rig
                guide: Material { source: "canvas.png" }
                mesh: Qt.size(35,40)
            }
        }
    }
}
