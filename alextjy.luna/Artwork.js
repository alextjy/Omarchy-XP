.pragma library

function source(key) {
    if (key === "age") return "art/lock.png"
    if (key === "cryptomator") return "files/art/folder.png"
    if (key === "veracrypt") return "files/art/drive.png"
    const explorer = ["drive", "trash", "full", "shared", "projects", "templates", "favorites", "backups", "applications", "archive"]
    return (explorer.includes(key) ? "files/art/" : "art/") + key + ".png"
}

function fileArt(name, folder, types) {
    if (folder) return "folder"
    const lower = name.toLowerCase()
    if (types.archiveExtensions?.some(extension => lower.endsWith(extension))) return "archive"
    if (types.ageExtensions?.some(extension => lower.endsWith(extension))) return "age"
    if (types.vaultMarkers?.includes(name)) return "cryptomator"
    if (types.volumeExtensions?.some(extension => lower.endsWith(extension))) return "veracrypt"
    const suffix = name.split(".").pop().toLowerCase()
    if (/^(png|jpe?g|bmp|gif|tiff?|ico|webp|svg|avif|heic|heif|jxl)$/.test(suffix)) return "image"
    if (/^(wav|mp3|m4a|flac|ogg|wma|aac|opus|mid)$/.test(suffix)) return "audio"
    if (/^(mkv|mov|mp4|m4v|wmv|avi|webm|mpe?g|ogv|3gp|flv|ts|m2ts)$/.test(suffix)) return "video"
    if (/^(txt|md|rtf|docx?|odt|pdf|csv|log)$/.test(suffix)) return "text"
    if (/^(exe|com|desktop|appimage)$/.test(suffix)) return "app"
    if (/^(ini|cfg|conf|toml|yaml|json|xml)$/.test(suffix)) return "config"
    return "file"
}
