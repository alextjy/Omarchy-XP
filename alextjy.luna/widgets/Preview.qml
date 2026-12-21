import QtQuick

Window {
    id: window
    visible: true
    color: "transparent"
    property var input
    width: input?.size[0] ?? 200
    height: input?.size[1] ?? 160

    Component.onCompleted: {
        const request = new XMLHttpRequest()
        request.open("GET", "file:///work/input.json", false)
        request.send()
        input = JSON.parse(request.responseText)
    }

    Loader {
        id: view
        anchors.fill: parent
        active: !!window.input
        onLoaded: if (window.input.spec.checkSettings)
            settings.setSource("file:///package/Settings.qml", {api: item})
        sourceComponent: WidgetCard {
            // Keep an alpha channel for rounded corners in Qt Quick's software renderer.
            opacity: classic ? 0.999 : 1
            spec: window.input.spec
            options: window.input.options
            language: window.input.language
            labels: window.input.labels
            appearance: window.input.style
            payload: window.input.data
            sources: window.input.sources
            player: sources.media?.value ?? null
            preview: window.input.preview
            reading: spec.template === "custom"
                ? Object.assign({}, sources.system?.value, sources.gpu?.value, sources.network?.value)
                : preview ? {cpu: 36, memory: 58, gpu: 18, temperature: 48, upload: 620000,
                download: 1250000, swap: 2, disk: 46, read: 942000, write: 135000,
                history: Array.from({length: 30}, (_, i) => ({cpu: 36 + 16 * Math.sin(i * .7) + (i % 4) * 4}))} : {}
        }
    }
    Loader {
        id: settings
        width: 440
        visible: false
    }

    Timer {
        interval: 220
        running: true
        onTriggered: {
            if (!view.item?.loaded || (window.input.spec.checkSettings && settings.status !== Loader.Ready)) {
                console.error("Widget did not load")
                Qt.exit(1)
                return
            }
            view.grabToImage(image => Qt.exit(image.saveToFile("/work/image.png") ? 0 : 1))
        }
    }
}
