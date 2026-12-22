#pragma once

#include <hyprland/src/protocols/PrimarySelection.hpp>
#include <hyprland/src/protocols/core/DataDevice.hpp>

namespace Luna::Selection {

using namespace std::chrono_literals;

// Only gesture metadata crosses Hyprland's public event socket. The shell
// requests the text directly from Wayland after the gesture has settled.
static std::vector<CHyprSignalListener> listeners;
static std::set<uint32_t> consumed;
static bool automatic = false, holdPaste = false, shelfClipboard = false;
static uint64_t generation = 0, serial = 0;
static PHLWINDOWREF owner;

struct Gesture {
    PHLWINDOWREF window;
    Vector2D start, point;
    Time::steady_tp pressed, released;
    uint64_t initial = 0;
    std::optional<int32_t> contact;
    bool multiple = false, extended = false;
    bool waiting = false, offered = false, keyboard = false;
};
static Gesture gesture;
static std::optional<PHLLSREF> pressedLayer;
static std::optional<int32_t> touched;

static void dismiss() {
    if (touched) {
        g_pSeatManager->sendTouchCancel();
        touched.reset();
    }
    if (gesture.offered)
        (void)Config::Actions::event("luna-clip,hide");
    gesture = {};
}

static bool current() {
    const auto window = gesture.window.lock();
    return validMapped(window) && window == Desktop::focusState()->window() && Sources::available()
        && g_pSeatManager->m_state.keyboardFocus == window->wlSurface()->resource();
}

static PHLWINDOW selectionOwner(bool restoring) {
    const auto source = g_pSeatManager->m_selection.currentPrimarySelection.lock();
    const auto window = Desktop::focusState()->window();
    if (!source || !validMapped(window) || g_pSessionLockManager->isSessionLocked())
        return nullptr;
    const auto primary = dynamicPointerCast<CPrimarySelectionSource>(source);
    // A new selection can also arrive via XWayland. After a theme switch
    // only recover a known Wayland source with one possible owner.
    if (!primary || !primary->m_device)
        return restoring ? nullptr : window;
    const auto client = primary->m_device->client();
    const auto surface = window->wlSurface()->resource();
    if (!surface || surface->client() != client)
        return nullptr;
    if (restoring) {
        for (const auto& other : Desktop::windowState()->windows()) {
            if (other == window || !validMapped(other))
                continue;
            if (const auto resource = other->wlSurface()->resource(); resource && resource->client() == client)
                return nullptr;
        }
    }
    return window;
}

static bool plainTextMime(std::string_view mime) {
    return mime.starts_with("text/plain") || mime == "UTF8_STRING" || mime == "STRING" || mime == "TEXT";
}

static bool fileMime(std::string_view mime) {
    return mime == "text/uri-list" || mime == "x-special/gnome-copied-files";
}

static bool hasText(const WP<IDataSource>& source, bool primary) {
    const auto data = source.lock();
    if (!data)
        return false;
    bool text = false;
    for (const auto& mime : data->mimes()) {
        if (primary && (mime == "x-kde-passwordManagerHint" || fileMime(mime)))
            return false;
        if (plainTextMime(mime))
            text = true;
    }
    return text;
}

static bool ownsClipboard(wl_client* client, const SP<CWLDataSourceResource>& source) {
    if (source->m_device)
        return source->m_device->client() == client;
    // Hyprland 0.57 can leave m_device empty when the client creates its
    // data device first. Match the actual wl_data_source on that client.
    struct Lookup {
        CWLDataSourceResource* source;
        bool found = false;
    } lookup{source.get()};
    wl_client_for_each_resource(client, [](wl_resource* resource, void* data) {
        auto& lookup = *static_cast<Lookup*>(data);
        if (std::string_view(wl_resource_get_class(resource)) != "wl_data_source"
            || !wl_resource_get_user_data(resource) || CWLDataSourceResource::fromResource(resource).get() != lookup.source)
            return WL_ITERATOR_CONTINUE;
        lookup.found = true;
        return WL_ITERATOR_STOP;
    }, &lookup);
    return lookup.found;
}

// Snapshot the focused owner before the clipboard manager's asynchronous
// capture. Only the window address and supported kinds cross the event socket.
static void clipboardChanged() {
    if (!shelfClipboard || g_pSessionLockManager->isSessionLocked())
        return;
    const auto source = g_pSeatManager->m_selection.currentSelection.lock();
    if (!source)
        return;
    bool text = false, image = false, plain = false, attachment = false;
    for (const auto& mime : source->mimes()) {
        if (mime == "x-kde-passwordManagerHint")
            return;
        plain |= plainTextMime(mime);
        text |= mime.starts_with("text/") || plain;
        image |= mime == "image/png";
        attachment |= fileMime(mime) || mime.starts_with("image/");
    }
    if (!text && !image)
        return;

    const auto window = Desktop::focusState()->window();
    const auto surface = validMapped(window) ? window->wlSurface()->resource() : nullptr;
    const auto wayland = dynamicPointerCast<CWLDataSourceResource>(source);
    const bool ownerMatches = surface && (wayland ? ownsClipboard(surface->client(), wayland)
        : source->type() == DATA_SOURCE_TYPE_X11 && window->backend().isX11()
            && g_pSeatManager->m_state.keyboardFocus == surface);
    (void)Config::Actions::event(std::format("luna-shelf,{},{},{},{}", ownerMatches ? std::format("{:x}", window) : "",
        text, image, plain && !attachment));
}

static void offer(bool selection) {
    if (!current())
        return dismiss();
    const auto window = gesture.window.lock();
    const auto monitor = State::monitorState()->query().vec(gesture.point).run();
    if (!monitor)
        return dismiss();
    const auto& seat = g_pSeatManager->m_selection;
    if (selection && (owner != window || !hasText(seat.currentPrimarySelection, true)))
        return;
    const bool paste = hasText(seat.currentSelection, false);
    if (!selection && !paste && !gesture.keyboard)
        return;
    const auto input = g_pInputManager->m_relay.getFocusedTextInput();
    const bool field = input && input->isEnabled() && input->focusedSurface() == g_pSeatManager->m_state.keyboardFocus.lock();
    const bool terminal = window->m_ruleApplicator->m_tagKeeper.isTagged("terminal");
    const auto local = (gesture.point - monitor->m_position).round();
    gesture.offered = true;
    (void)Config::Actions::event(std::format("luna-clip,show,{},{},{:x},{},{},{},{},{},{},{},{},{}", ++serial,
        monitor->m_name, window, local.x, local.y, gesture.point.y > gesture.start.y + 10, gesture.keyboard,
        selection, paste, field, terminal, window->backend().pid()));
}

static void changed() {
    ++generation;
    owner = selectionOwner(false);
    if (!gesture.waiting && !gesture.offered)
        return;
    // Clients publish PRIMARY either while dragging or just after button-up.
    // Coalesce late offers from the same release, never an older selection.
    if (gesture.waiting && Time::steadyNow() - gesture.released < 300ms) {
        if (gesture.offered) {
            (void)Config::Actions::event("luna-clip,hide");
            gesture.offered = false;
        }
        offer(true);
    } else
        dismiss();
}

static PHLLS toolbarAt(Vector2D point) {
    if (!gesture.offered)
        return nullptr;
    const auto monitor = State::monitorState()->query().vec(point).run();
    const auto layer = monitor ? panelAt(point, monitor) : nullptr;
    return layer && layer->m_namespace == "luna-clip" ? layer : nullptr;
}

static void press(Vector2D point, bool left, std::optional<int32_t> contact = {}) {
    const auto previous = gesture;
    dismiss();
    const auto mods = g_pInputManager->getModsFromAllKBs() & Touch::modifiers;
    if (!automatic || !left || (mods & ~Input::HL_MODIFIER_SHIFT) || !Sources::available())
        return;
    const auto monitor = State::monitorState()->query().vec(point).run();
    if (!monitor || panelAt(point, monitor) || hitTest(point).frame)
        return;
    const auto window = Desktop::viewState()->hitTest().windowAt(point, Desktop::View::ALLOW_FLOATING);
    if (!validMapped(window))
        return;
    gesture.window = window;
    gesture.start = gesture.point = point;
    gesture.pressed = Time::steadyNow();
    gesture.initial = generation;
    gesture.contact = contact;
    gesture.extended = !!(mods & Input::HL_MODIFIER_SHIFT);
    gesture.multiple = previous.window == window && gesture.pressed - previous.released < 400ms && point.distance(previous.point) <= 6;
}

static void release(Vector2D point, bool cancelled) {
    if (!gesture.window || gesture.offered || gesture.released != Time::steady_tp{})
        return;
    if (cancelled || !current())
        return dismiss();
    gesture.point = point;
    gesture.released = Time::steadyNow();
    const bool held = gesture.released - gesture.pressed >= 500ms;
    if (gesture.extended || gesture.multiple || point.distance(gesture.start) >= 4 || (held && gesture.contact)) {
        gesture.waiting = true;
        if (generation != gesture.initial)
            offer(true);
    } else if (held && holdPaste && !Sources::hold)
        offer(false);
}

// Hyprland clears the active window on a layer click even for a layer with
// keyboard_interactivity=none. Deliver this one pointer sequence directly.
static void button(IPointer::SButtonEvent event, Event::SCallbackInfo& info) {
    const auto point = g_pInputManager->getMouseCoordsInternal();
    if (event.state == WL_POINTER_BUTTON_STATE_PRESSED) {
        const bool left = !info.cancelled && event.button == BTN_LEFT;
        const auto layer = toolbarAt(point);
        if (!left || !layer || !current())
            return press(point, left && !layer);
        const auto box = layer->surfaceLogicalBox();
        if (!box)
            return;
        pressedLayer = layer;
        g_pSeatManager->setPointerFocus(layer->resource(), point - box->pos());
    } else if (event.button != BTN_LEFT)
        return;
    else if (!pressedLayer) {
        if (!gesture.contact)
            release(point, info.cancelled);
        return;
    }
    info.cancelled = true;
    if (const auto layer = pressedLayer->lock(); layer && g_pSeatManager->m_state.pointerFocus == layer->resource()) {
        g_pSeatManager->sendPointerButton(event.timeMs, event.button, event.state);
        g_pSeatManager->sendPointerFrame();
    } else
        dismiss();
    if (event.state == WL_POINTER_BUTTON_STATE_RELEASED)
        pressedLayer.reset();
}

static void touchDown(const ITouch::SDownEvent& event, Event::SCallbackInfo& info) {
    if (info.cancelled || pointer.contacts.size() != 1 || !pointer.contacts.contains(event.touchID))
        return dismiss();
    const auto layer = toolbarAt(pointer.touchPoint);
    if (!layer)
        return press(pointer.touchPoint, true, event.touchID);
    const auto box = layer->surfaceLogicalBox();
    if (!box || !current())
        return dismiss();
    info.cancelled = true;
    touched = event.touchID;
    g_pSeatManager->sendTouchDown(layer->resource(), event.timeMs, event.touchID, pointer.touchPoint - box->pos());
    g_pSeatManager->sendTouchFrame();
}

static void touchMove(const ITouch::SMotionEvent& event, Event::SCallbackInfo& info) {
    if (touched == event.touchID) {
        info.cancelled = true;
        const auto point = pointer.touchPosition(event.pos);
        const auto layer = toolbarAt(point);
        if (!layer)
            return dismiss();
        if (const auto box = layer->surfaceLogicalBox()) {
            g_pSeatManager->sendTouchMotion(event.timeMs, event.touchID, point - box->pos());
            g_pSeatManager->sendTouchFrame();
        }
    } else if (gesture.contact == event.touchID && !gesture.offered)
        gesture.point = pointer.touchPosition(event.pos);
}

static void touchUp(const ITouch::SUpEvent& event, Event::SCallbackInfo& info) {
    if (touched == event.touchID) {
        info.cancelled = true;
        touched.reset();
        g_pSeatManager->sendTouchUp(event.timeMs, event.touchID);
        g_pSeatManager->sendTouchFrame();
    } else if (gesture.contact == event.touchID)
        release(gesture.point, info.cancelled || !pointer.contacts.contains(event.touchID));
}

static void key(IKeyboard::SKeyEvent event, Event::SCallbackInfo& info) {
    if (event.state == WL_KEYBOARD_KEY_STATE_RELEASED) {
        if (consumed.erase(event.keycode))
            info.cancelled = true;
        return;
    }
    if (!gesture.window || Sources::modifier(event.keycode))
        return;
    // A manually opened bar can be navigated without taking the client's
    // focus. Only consume navigation keys while its surface is actually up.
    const auto mods = g_pInputManager->getModsFromAllKBs() & Touch::modifiers;
    if (gesture.keyboard && gesture.offered && !info.cancelled && current() && !(mods & ~Input::HL_MODIFIER_SHIFT)
        && std::ranges::any_of(Desktop::viewState()->layers(), [](const auto& layer) {
            return validMapped(layer) && layer->m_namespace == "luna-clip";
        })) {
        std::string_view action;
        switch (event.keycode) {
            case KEY_LEFT: action = "left"; break;
            case KEY_RIGHT: action = "right"; break;
            case KEY_TAB: action = mods ? "previous" : "next"; break;
            case KEY_KPENTER: case KEY_ENTER: case KEY_SPACE: action = "accept"; break;
            case KEY_ESC:
                consumed.insert(event.keycode);
                info.cancelled = true;
                return dismiss();
        }
        if (!action.empty()) {
            consumed.insert(event.keycode);
            info.cancelled = true;
            (void)Config::Actions::event(std::format("luna-clip,{},{}", action, serial));
            return;
        }
    }
    dismiss();
}

static int command(lua_State* lua) {
    const std::string_view action = luaL_checkstring(lua, 1);
    if (action == "configure") {
        dismiss();
        automatic = lua_toboolean(lua, 2);
        holdPaste = lua_toboolean(lua, 3);
        shelfClipboard = lua_toboolean(lua, 4);
    } else if (action == "show") {
        dismiss();
        gesture.window = Desktop::focusState()->window();
        gesture.keyboard = true;
        gesture.start = gesture.point = g_pInputManager->getMouseCoordsInternal();
        offer(owner && owner == gesture.window && g_pSeatManager->m_selection.currentPrimarySelection);
    } else if (gesture.offered && lua_tointeger(lua, 2) == static_cast<lua_Integer>(serial)) {
        if (current() && (action == "cut" || action == "paste" || action == "terminalPaste")) {
            const bool terminal = gesture.window->m_ruleApplicator->m_tagKeeper.isTagged("terminal");
            const bool cut = action == "cut";
            const auto mods = Input::HL_MODIFIER_CTRL | (!cut && (terminal || action == "terminalPaste") ? Input::HL_MODIFIER_SHIFT : Input::HL_MODIFIER_NONE);
            if (cut ? !terminal && owner == gesture.window : hasText(g_pSeatManager->m_selection.currentSelection, false))
                Touch::send(cut ? KEY_X : KEY_V, static_cast<uint32_t>(mods), Time::millis(Time::steadyNow()));
        }
        dismiss();
    }
    return 0;
}

static void start() {
    auto& input = Event::bus()->m_events.input;
    owner = selectionOwner(true);
    listeners.push_back(g_pSeatManager->m_events.setPrimarySelection.listen(changed));
    listeners.push_back(g_pSeatManager->m_events.setSelection.listen(clipboardChanged));
    listeners.push_back(g_pSessionLockManager->m_events.lock.listen([] {
        owner.reset();
        dismiss();
    }));
    listeners.push_back(input.keyboard.focus.listen([](auto) {
        if (gesture.offered || gesture.waiting)
            dismiss();
    }));
    listeners.push_back(input.keyboard.key.listen(key));
    listeners.push_back(input.mouse.axis.listen([](auto, auto&) { dismiss(); }));
    listeners.push_back(input.mouse.button.listen(button));
    listeners.push_back(input.mouse.move.listen([](Vector2D point, auto&) {
        if (!gesture.offered || gesture.keyboard || point.distance(gesture.point) < 95)
            return;
        for (const auto& layer : Desktop::viewState()->layers()) {
            if (validMapped(layer) && layer->m_namespace == "luna-clip") {
                if (auto box = layer->surfaceLogicalBox(); box && box->expand(54).containsPoint(point))
                    return;
            }
        }
        dismiss();
    }));
}

static void stop() {
    listeners.clear();
    dismiss();
    owner.reset();
    pressedLayer.reset();
    consumed.clear();
}

} // namespace Luna::Selection
