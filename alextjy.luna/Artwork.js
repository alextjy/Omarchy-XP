.pragma library

function source(key) {
    const explorer = ["drive", "trash", "full", "shared", "projects", "templates", "favorites", "backups", "applications", "archive"]
    return (explorer.includes(key) ? "files/art/" : "art/") + key + ".png"
}
