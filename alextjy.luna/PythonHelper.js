.pragma library

var restartDelay = 5000

// Resolve relative URLs in the calling QML file. The shell can load it via qs:// or file://.
function command(scriptUrl, interpreter = "/usr/bin/python3") {
    const path = decodeURIComponent(scriptUrl.toString().replace(/^(file|qs):\/\//, ""))
    return [interpreter, "-B", path]
}

function readLine(line, label, accept) {
    try {
        accept(JSON.parse(line))
        return true
    } catch (error) {
        console.warn(label, error)
        return false
    }
}
