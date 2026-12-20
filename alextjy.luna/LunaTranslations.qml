import QtQuick
import qs.Commons

Translations {
    id: root

    // Omarchy may normalize a numeric region such as es-419 to English.
    readonly property string requestedLanguage: I18n.languageFile.text.trim()
    readonly property bool spanish: /^es(?:[-_]Latn)?(?:[-_](?:[a-z]{2}|[0-9]{3}))?(?:\.utf-?8)?$/i.test(requestedLanguage)

    // Set only the base layer so an exact regional catalog still takes priority.
    readonly property Binding spanishFallback: Binding {
        target: root.baseFile
        property: "path"
        when: root.spanish && root.language !== "es-MX"
        value: root.catalogPath("es-MX")
    }
}
