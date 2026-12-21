import QtQml
import "Settings.js" as Settings
import "ResourceStats.js" as Stats

// Run with qml -a core. Read private values from stdin, never from argv.
QtObject {
    Component.onCompleted: {
        try {
            const input = new XMLHttpRequest()
            input.open("GET", "file:///dev/stdin", false)
            input.send()
            const data = JSON.parse(input.responseText)
            const args = data.request
            const result = data.processes
                ? {items: Stats.processRows(data.processes, args.search ?? "", !!args.grouped,
                                           args.sort ?? "cpu", args.descending ?? true, args.scope ?? "all")}
                : Settings.edit(data.values, args, null)
            console.log(JSON.stringify(result))
        } catch (error) {
            console.log(JSON.stringify({error: "invalid"}))
        }
        Qt.quit()
    }
}
