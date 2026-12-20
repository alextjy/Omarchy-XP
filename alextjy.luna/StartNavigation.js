.pragma library

function adjacent(buttons, current, step) {
    const index = current < 0 && step < 0 ? 0 : current
    return buttons[(index + step + buttons.length) % buttons.length]
}

function atIndex(buttons, index) {
    return buttons[Math.max(0, Math.min(index, buttons.length - 1))]
}

// null passes the key on. An empty result consumes it without moving focus.
function resolve(event, groups, cursor, settings, power) {
    if (!groups.length) return null
    const key = event.key
    const selected = cursor ?? [].concat(...groups).find(item => item.hovered)
    const group = Math.max(0, groups.findIndex(entries => entries.includes(selected)))
    const buttons = groups[group]
    const current = buttons.indexOf(selected)
    switch (key) {
    case Qt.Key_Tab:
    case Qt.Key_Backtab: {
        const step = key === Qt.Key_Backtab || (event.modifiers & Qt.ShiftModifier) ? -1 : 1
        const column = adjacent(groups, current < 0 ? -1 : group, step)
        return {target: column[0], trim: true}
    }
    case Qt.Key_Home:
    case Qt.Key_End:
        return {target: buttons[key === Qt.Key_Home ? 0 : buttons.length - 1]}
    case Qt.Key_PageUp:
    case Qt.Key_PageDown: {
        const count = selected?.viewport
            ? Math.max(1, Math.floor(selected.viewport.height / selected.height) - 1) : buttons.length
        return {target: atIndex(buttons, current + (key === Qt.Key_PageDown ? count : -count))}
    }
    case Qt.Key_Up:
    case Qt.Key_Down:
        return {target: adjacent(buttons, current, key === Qt.Key_Up ? -1 : 1)}
    case Qt.Key_Left:
    case Qt.Key_Right: {
        if (key === Qt.Key_Right && selected?.submenu) return {target: selected, expand: true}
        if (buttons.includes(power)) {
            const step = key === Qt.Key_Left ? -1 : 1
            return {target: buttons[(current + step + buttons.length) % buttons.length]}
        }
        const column = buttons.includes(settings) ? groups[0] : groups[1]
        return {target: atIndex(column ?? buttons, current)}
    }
    case Qt.Key_Return:
    case Qt.Key_Enter:
    case Qt.Key_Space:
        if (!selected || event.isAutoRepeat) return {}
        return selected.submenu ? {target: selected, expand: true} : {target: selected, click: true}
    default: {
        if (!(event.text >= " ")) return null
        const letter = event.text.toLowerCase()
        const entries = buttons.slice(current + 1).concat(buttons.slice(0, current + 1))
        return {target: entries.find(item => item.text.toLowerCase().startsWith(letter))}
    }
    }
}
