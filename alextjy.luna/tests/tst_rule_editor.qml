import QtQuick
import QtTest
import ".." as Luna
import "../InputOptions.js" as Inputs
import "../TouchOptions.js" as Touch

TestCase {
    id: testCase
    name: "RuleEditor"

    QtObject {
        id: settings
        property var inputOptions
        property var touchRules
        property bool touchEnabled: true
        property bool writable: true
        function update(changes) {
            if (writable) touchRules = Touch.normalize(changes.touchRules)
            return writable
        }
        function setInputOptions(changes) {
            if (writable) inputOptions = Inputs.normalize(Object.assign({}, inputOptions, changes))
            return writable
        }
    }
    Component {
        id: editor
        Luna.RuleEditor { strings: null; availableHeight: 500; preferences: settings }
    }

    function init() {
        settings.writable = true
        settings.touchRules = [Touch.create("pad3", "swipeRight", "tabNext")]
        settings.inputOptions = Inputs.normalize({enabled: true, rules: [
            {kind: "app", match: "first"}, {kind: "app", match: "second"}
        ], shortcuts: [Inputs.create(true)]})
    }

    function test_draftsFollowTriggers() {
        const page = createTemporaryObject(editor, testCase, {section: "rules"})
        page.edit({match: "pending"})
        page.select(1)
        page.edit({source: "keep"})
        settings.setInputOptions({rules: page.rules.slice().reverse()})
        compare(page.selected, 0)
        page.save()
        verify(page.hasDrafts)
        compare(page.rules[0].source, "keep")
        page.select(1)
        compare(page.draft.match, "pending")
        page.toggle(1, false)
        verify(!page.draft.enabled)
        page.remove()
        verify(page.canUndo)
        page.undoRemove()
        compare(page.draft.match, "pending")
        page.save()
        compare(page.rules[1].match, "pending")
        verify(!page.rules[1].enabled)
        verify(!page.hasDrafts)
    }

    function test_externalChange() {
        const page = createTemporaryObject(editor, testCase, {section: "rules"})
        page.edit({match: "pending"})
        settings.setInputOptions({rules: [{kind: "app", match: "first", source: "keep"}]})
        compare(page.problem, "touchRuleChanged")
        page.save()
        compare(page.rules[0].match, "first")
        page.cancel()
        compare(page.draft.source, "keep")
        verify(!page.hasDrafts)
    }

    function test_removedDraftCanStillBeSelectedAndCancelled() {
        const page = createTemporaryObject(editor, testCase, {section: "rules"})
        page.edit({match: "pending"})
        page.select(1)
        settings.setInputOptions({rules: [page.rules[1]]})
        compare(page.selected, 0)
        compare(page.rows.length, 2)
        page.select(1)
        compare(page.draft.match, "pending")
        compare(page.problem, "touchRuleChanged")
        verify(!page.canRemove && !page.canSave && page.canCancel)
        page.remove()
        page.toggle(page.selected, false)
        page.save()
        compare(page.rules.length, 1)
        verify(page.rules[0].enabled)
        page.cancel()
        compare(page.rows.length, 1)
        compare(page.draft.match, "second")
        verify(!page.hasDrafts)
    }

    function test_newDraftSurvivesLimitAndCanBeDiscarded() {
        const page = createTemporaryObject(editor, testCase, {section: "rules"})
        page.select(-1)
        page.edit({match: "pending"})
        page.select(0)
        const full = []
        for (let i = 0; i < page.limit; ++i) full.push({kind: "app", match: "app" + i})
        settings.setInputOptions({rules: full})
        page.select(-1)
        compare(page.draft.match, "pending")
        verify(!page.canSave && page.canCancel)
        page.cancel()
        verify(!page.hasDrafts)
        page.select(-1)
        compare(page.selected, 0)
    }

    function test_failedWritesKeepDraftAndUndo() {
        for (const section of ["touchRules", "rules", "shortcuts"]) {
            const page = createTemporaryObject(editor, testCase, {section})
            page.edit(page.touch ? {action: "tabPrev"} : {source: page.keyBinding ? "last" : "keep"})
            verify(page.canSave)
            settings.writable = false
            page.save()
            page.remove()
            verify(page.hasDrafts)
            verify(!page.canUndo)
            settings.writable = true
            page.remove()
            verify(page.canUndo)
            settings.writable = false
            page.undoRemove()
            verify(page.canUndo)
            settings.writable = true
            page.undoRemove()
            verify(page.hasDrafts)
            page.save()
            verify(!page.hasDrafts)
            compare(page.problem, "")
        }
    }

    function test_restoredShortcutRespectsTouchBinding() {
        const page = createTemporaryObject(editor, testCase, {section: "shortcuts"})
        page.remove()
        settings.touchRules = [Object.assign(Touch.create("touchKeyboard", "Space", "tabNext"), {mods: "Ctrl+Alt"})]
        page.undoRemove()
        verify(!page.draft.enabled)
        page.toggle(0, true)
        verify(!page.rules[0].enabled)
    }

    function test_newAndDuplicateRules() {
        const page = createTemporaryObject(editor, testCase, {section: "rules"})
        page.select(-1)
        page.edit({match: "first"})
        verify(!page.canSave)
        page.select(0)
        page.select(-1)
        compare(page.draft.match, "first")
        page.edit({kind: "site", match: "https://EXAMPLE.COM/docs/"})
        page.save()
        compare(page.rules[2].match, "example.com/docs")
        verify(!page.hasDrafts)
    }
}
