pragma ComponentBehavior: Bound
import QtQuick
import "InputOptions.js" as Inputs
import "TouchOptions.js" as Touch

// Touch bindings, input sources and shortcuts all edit one rule at a
// time. A draft belongs to the original trigger, even if its row moves.
Column {
    required property var strings
    required property var preferences
    required property int availableHeight
    required property string section
    readonly property bool touch: section === "touchRules"
    readonly property bool keyBinding: section === "shortcuts"
    readonly property int limit: touch ? Touch.maxRules : Inputs.maxRules
    readonly property var rules: touch ? preferences.touchRules : preferences.inputOptions[section]

    property var selection: null
    property var drafts: ({})
    property var removed: null
    property var newRule: freshRule()
    readonly property string editKey: keyFor(selection)
    // Keep externally removed drafts reachable for review and cancellation.
    // Only the leading live rows have a corresponding index in preferences.
    readonly property var rows: {
        if (!hasDrafts) return rules
        const live = new Set(rules.map(rule => keyFor(rule)))
        const missing = Object.keys(drafts).filter(key => key !== "new" && !live.has(key))
        return missing.length ? rules.concat(missing.map(key => drafts[key].original)) : rules
    }
    readonly property int selected: selection ? rows.findIndex(rule => keyFor(rule) === editKey) : -1
    readonly property var pending: drafts[editKey]
    readonly property var saved: rules[selected] ?? selection ?? newRule
    readonly property var draft: pending ? Object.assign({}, pending.value, {enabled: saved.enabled}) : saved
    readonly property var candidate: touch || keyBinding ? draft
        : Object.assign({}, draft, {match: Inputs.pattern(draft.kind, draft.match)})
    readonly property string phase: {
        if (!selection) return "new"
        if (!rules[selected]) return "stale"
        if (!pending) return "saved"
        // Enabling a row is independent of editing the rule.
        const original = Object.assign({}, pending.original, {enabled: saved.enabled})
        return JSON.stringify(saved) === JSON.stringify(original) ? "editing" : "stale"
    }
    readonly property bool changed: phase !== "saved"
    readonly property bool hasDrafts: Object.keys(drafts).length > 0
    readonly property bool canAdd: rules.length < limit || !!drafts.new
    readonly property bool canCancel: changed && (!!pending || !!selection || rules.length > 0)
    readonly property bool canRemove: phase === "saved" || phase === "editing"
    readonly property bool canUndo: !!removed && rules.length < limit
        && !rules.some(rule => conflicts(rule, removed.rule))
    readonly property bool canSave: (phase === "editing" || (phase === "new" && rules.length < limit)) && !problem
        && (touch || Inputs.valid(candidate, keyBinding))
    readonly property string problem: {
        if (phase === "stale") return "touchRuleChanged"
        if (touch) {
            const invalid = Touch.error(candidate)
            if (invalid || candidate.app !== candidate.app.trim()) return invalid || "invalidRule"
        } else if (!Inputs.valid(candidate, keyBinding)) {
            return !keyBinding && !candidate.match ? "" : "inputInvalid"
        }
        if (rules.some((rule, i) => i !== selected && conflicts(rule, candidate)))
            return touch ? "duplicateTouch" : "inputDuplicate"
        if (candidate.enabled && blocked(candidate)) return touch ? "touchInputConflict" : "inputTouchConflict"
        return ""
    }

    signal reveal(int index)
    Component.onCompleted: select(0)

    function keyFor(rule) {
        if (!rule) return "new"
        if (touch) return JSON.stringify([rule.device, rule.trigger, rule.mods, rule.app])
        if (keyBinding) return JSON.stringify([rule.kind, rule.mods, rule.kind === "chord" ? rule.key : ""])
        return JSON.stringify([rule.kind, rule.kind === "title" ? rule.match.toLowerCase() : rule.match])
    }

    function conflicts(a, b) {
        return touch ? Touch.sameTrigger(a, b) : Inputs.conflicts(a, b)
    }

    function blocked(rule) {
        if (touch) return Touch.inputConflict(rule, preferences.inputOptions)
        return keyBinding && preferences.touchEnabled
            && preferences.touchRules.some(other => other.enabled && Touch.matchesShortcut(other, rule))
    }

    function freshRule() {
        if (!touch) return Inputs.create(keyBinding)
        const trigger = ["swipeRight", "swipeLeft", "swipeDown", "swipeUp", ...Touch.diagonal]
            .find(input => !rules.some(rule => rule.device === "pad3" && rule.trigger === input && !rule.mods && !rule.app))
        return Touch.create("pad3", trigger ?? "swipeRight", trigger === "swipeLeft" ? "tabPrev" : "tabNext")
    }

    function select(index, suggestion) {
        index = Math.min(index, rows.length - 1)
        if (index < 0 && !canAdd) return
        selection = rows[index] ?? null
        if (index >= 0) reveal(index)
        else if (!pending) newRule = suggestion ?? freshRule()
    }

    function edit(changes) {
        const value = Object.assign({}, draft, changes)
        if (JSON.stringify(value) === JSON.stringify(saved)) {
            clearDraft()
            return
        }
        const original = pending?.original ?? rules[selected] ?? selection
        drafts = Object.assign({}, drafts, {[editKey]: {original, value}})
    }

    function clearDraft() {
        if (!pending) return
        const next = Object.assign({}, drafts)
        delete next[editKey]
        drafts = next
    }

    function cancel() {
        clearDraft()
        select(Math.max(0, selected))
    }

    function storeRules(next) {
        return touch ? preferences.update({touchRules: next}) : preferences.setInputOptions({[section]: next})
    }

    function save() {
        if (!canSave) return
        const next = rules.slice()
        const index = selected < 0 ? next.length : selected
        next[index] = candidate
        if (!storeRules(next)) return
        clearDraft()
        select(index)
    }

    function remove() {
        const index = selected
        if (!canRemove) return
        const undo = {index, rule: rules[index], pending}
        if (!storeRules(rules.filter((_, i) => i !== index))) return
        removed = undo
        clearDraft()
        select(Math.min(index, rules.length - 1))
    }

    function undoRemove() {
        if (!canUndo) return
        const next = rules.slice()
        const index = Math.min(removed.index, next.length)
        const rule = removed.rule
        next.splice(index, 0, blocked(rule) ? Object.assign({}, rule, {enabled: false}) : rule)
        if (!storeRules(next)) return
        if (removed.pending) drafts = Object.assign({}, drafts, {[keyFor(rule)]: removed.pending})
        removed = null
        select(index)
    }

    function toggle(index, enabled) {
        if (!rules[index]) return
        if (enabled && blocked(rules[index])) {
            select(index)
            return
        }
        const next = rules.slice()
        next[index] = Object.assign({}, next[index], {enabled})
        if (storeRules(next)) reveal(index)
    }
}
