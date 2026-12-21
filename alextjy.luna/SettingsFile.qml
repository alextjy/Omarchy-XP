import Quickshell.Io

// Missing files can be created. Unreadable data must survive a settings
// change, including automatic writes of desktop icon positions.
FileView {
    enum ReadState { Loading, Missing, Loaded, Blocked }
    required property var defaults
    property var values: defaults
    property int readState: SettingsFile.Loading
    readonly property bool ready: !!path && (readState === SettingsFile.Loaded || readState === SettingsFile.Missing)
    property bool writeFailed: false

    printErrors: false
    watchChanges: true
    atomicWrites: true
    blockWrites: true
    blockAllReads: true
    onPathChanged: {
        readState = SettingsFile.Loading
        writeFailed = false
    }
    onFileChanged: {
        writeFailed = false
        reload()
    }
    onLoaded: {
        let saved
        try {
            saved = JSON.parse(text())
        } catch (error) {
            console.warn("Luna: invalid settings file", error)
        }
        if (!saved || typeof saved !== "object" || Array.isArray(saved) !== Array.isArray(defaults)) {
            readState = SettingsFile.Blocked
            return
        }
        // Do not trigger another layout write when reloading an unchanged file.
        if (JSON.stringify(values) !== JSON.stringify(saved)) values = saved
        readState = SettingsFile.Loaded
    }
    onLoadFailed: error => {
        if (error === FileViewError.FileNotFound) {
            if (Object.keys(values).length) values = defaults
            readState = SettingsFile.Missing
        } else readState = SettingsFile.Blocked
    }
    onSaveFailed: {
        writeFailed = true
        reload()
    }

    function commit(next) {
        // A watcher reload can finish between editing and clicking Save.
        const before = values
        waitForJob()
        if (!ready || values !== before) return false
        writeFailed = false
        setText(JSON.stringify(next, null, 2) + "\n")
        if (writeFailed) return false
        values = next
        readState = SettingsFile.Loaded
        return true
    }
}
