import QtQuick
import qs.Commons

Translations {
    id: root
    readonly property string requestedLanguage: I18n.languageFile.text.trim()

    // Omarchy normalizes numeric regions and POSIX locales to English.
    readonly property string regionalCatalog: {
        const match = /^(es|pt)(?:[-_]Latn)?(?:[-_]([a-z]{2}|[0-9]{3}))?(?:\.utf-?8)?$/i.exec(requestedLanguage)
        if (!match) return ""
        if (match[1].toLowerCase() === "es") return "es-MX"
        return match[2]?.toUpperCase() === "BR" ? "pt-BR" : "pt"
    }

    // Set only the base layer so an exact regional catalog still takes priority.
    readonly property Binding regionalFallback: Binding {
        target: root.baseFile
        property: "path"
        when: root.regionalCatalog !== "" && root.regionalCatalog !== root.language
        value: root.catalogPath(root.regionalCatalog)
    }
}
