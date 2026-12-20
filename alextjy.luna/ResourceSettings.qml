pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import qs.Commons
import "ResourceStats.js" as Resources
import "ApplicationSearch.js" as Applications

Column {
    id: panel
    required property var preferences
    required property var strings
    readonly property var resourceOptions: preferences.resourceOptions
    spacing: Style.space(7)

    function reveal(metric) {
        return resourceItems.reveal(metric) ? resourceItems : null
    }

    component ResourceChoice: PreferenceChoice {
        required property string option
        caption: panel.strings.t("resource." + option)
        selection: String(panel.resourceOptions[option])
        onPicked: value => panel.preferences.setResourceOptions({[option]: option === "interval" ? Number(value) : value})
    }

    component ResourceCheck: LunaCheck {
        required property string option
        width: parent.width
        text: panel.strings.t("resource." + option)
        checked: panel.resourceOptions[option]
        onPicked: next => panel.preferences.setResourceOptions({[option]: next})
    }

    SettingsSection {
        dense: true
        title: panel.strings.t("resource.title")
        art: "desktop"
        contentItem: Column {
            spacing: Style.space(3)
            ResourceCheck { option: "enabled" }
            ResourceItems {
                id: resourceItems
                width: parent.width
                enabled: panel.resourceOptions.enabled
                preferences: panel.preferences
                strings: panel.strings
            }
            Image {
                width: parent.width
                height: Style.bar.sizeHorizontal
                source: "art/bar.png"
                Loader {
                    anchors.centerIn: parent
                    active: panel.resourceOptions.enabled
                    sourceComponent: ResourceMonitor {
                        preferences: panel.preferences
                        strings: panel.strings
                        availableWidth: parent.parent.width
                    }
                }
            }
            ResourceCheck { option: "horizontal"; enabled: panel.resourceOptions.enabled }
            ResourceChoice {
                enabled: panel.resourceOptions.enabled
                option: "graph"
                choices: Resources.graphs.map(id => ({value: id, label: panel.strings.t("resource." + id)}))
            }
        }
    }
    SettingsSection {
        dense: true
        title: panel.strings.t("resource.format")
        art: "internet"
        contentItem: Column {
            enabled: panel.resourceOptions.enabled
            ResourceChoice {
                option: "interval"
                choices: Resources.intervals.map(ms => ({
                    value: String(ms), label: panel.strings.t("resource.seconds").arg(I18n.formatNumber(ms / 1000))
                }))
            }
            ResourceChoice {
                option: "adapter"
                readonly property string automatic: panel.preferences.resourceSample.adapter ?? ""
                readonly property list<string> adapters: Object.keys(panel.preferences.resourceSample.links ?? {}).sort()
                choices: {
                    const rows = [{value: "", label: automatic
                        ? panel.strings.t("resource.automatic").arg(automatic) : panel.strings.t("resource.auto")}]
                    if (selection && !adapters.includes(selection))
                        rows.push({value: selection, label: panel.strings.t("resource.unavailable").arg(selection)})
                    for (const name of adapters) rows.push(name)
                    return rows
                }
            }
            ResourceChoice {
                option: "unit"
                choices: ["byte", "bit"].map(id => ({value: id, label: panel.strings.t("resource." + id)}))
            }
            ResourceChoice {
                option: "memory"
                choices: Resources.memoryModes.map(id => ({value: id, label: panel.strings.t("resource." + id)}))
            }
        }
    }
    SettingsSection {
        dense: true
        title: panel.strings.t("resource.mouse")
        art: "mouse"
        contentItem: Column {
            enabled: panel.resourceOptions.enabled
            ResourceCheck { option: "tooltip" }
            ResourceChoice {
                option: "app"
                readonly property bool hasBtop: panel.preferences.resourceSample.btop !== false
                readonly property var applications: DesktopEntries.applications.values
                    .filter(app => !app.noDisplay && app.name && app.id !== "btop")
                    .map(app => ({value: "app:" + app.id, label: Applications.displayName(app, panel.strings)}))
                    .sort((a, b) => a.label.localeCompare(b.label))
                choices: {
                    const rows = [{value: "viewer", label: panel.strings.t("resource.viewer")},
                        {value: "btop", label: !hasBtop
                        ? panel.strings.t("resource.unavailable").arg("btop++") : "btop++"},
                        {value: "", label: panel.strings.t("disabled")}]
                    if (selection.startsWith("app:") && !applications.some(app => app.value === selection))
                        rows.push({value: selection, label: panel.strings.t("resource.unavailable").arg(selection.slice(4))})
                    return rows.concat(applications)
                }
            }
        }
    }
}
