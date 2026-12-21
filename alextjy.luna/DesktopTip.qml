import QtQuick
import qs.Commons

LunaTip {
    id: tip
    required property var strings
    property var entry: null
    property point origin
    delay: 0
    x: Math.max(0, Math.min(origin.x + Style.space(8), parent.width - width - margins))
    y: origin.y + Style.space(20) + height + margins <= parent.height
        ? origin.y + Style.space(20) : Math.max(0, origin.y - height - Style.space(4))
    text: entry ? describe(entry) : ""
    onClosed: entry = null

    function fileSize(bytes) {
        if (bytes < 1024) return strings.tn("tipBytes", bytes).arg(I18n.formatNumber(bytes))
        const units = ["KB", "MB", "GB", "TB", "PB"]
        let n = bytes / 1024
        let i = 0
        while (n >= 1024 && i < units.length - 1) {
            n /= 1024
            i++
        }
        return I18n.formatNumber(n, n < 10 ? 2 : n < 100 ? 1 : 0) + " " + units[i]
    }

    function describe(item) {
        const detail = details(item)
        if (item.system || item.link) return detail
        return detail ? item.name + "\n" + detail : item.name
    }

    function details(item) {
        if (item.system) return strings.t("tip." + item.art)
        if (item.link) return strings.t("tipLocation").arg(item.link)
        if (item.entry) {
            const detail = item.entry.comment || item.entry.genericName
            return detail && detail !== item.name ? detail : ""
        }
        const lines = []
        if (item.art === "folder") lines.push(strings.t("tipFolder"))
        else {
            const kind = item.type ? strings.t("tipExtension").arg(item.type.toUpperCase()) : strings.t("tipFile")
            lines.push(strings.t("tipType").arg(kind))
            lines.push(strings.t("tipSize").arg(fileSize(item.size)))
        }
        const date = new Date(item.modified)
        if (!isNaN(date.getTime()))
            lines.push(strings.t("tipModified").arg(date.toLocaleString(Qt.locale(I18n.formatLocale), Locale.ShortFormat)))
        return lines.join("\n")
    }
}
