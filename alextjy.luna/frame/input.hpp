#pragma once

#include <hyprland/src/protocols/InputMethodV2.hpp>

namespace Luna::Sources {

struct Binding {
    uint32_t key, mods, index;
    bool twice;
};

struct App {
    bool punctuation;
    std::string top;
};

static std::vector<Binding> bindings;
static std::map<std::string, App> apps;
static std::set<uint32_t> consumed;
static bool hold = false;
static bool watchField = false;
static bool waitingForField = false;
static SP<CEventLoopTimer> timer;
static Vector2D origin;
static std::vector<CHyprSignalListener> listeners;

static bool available() {
    return !g_pSessionLockManager->isSessionLocked() && !g_pSeatManager->m_seatGrab && !Touch::focusedLayer()
        && !pointer.grab.dragging() && !g_layoutManager->dragController()->target()
        && !(PROTO::shortcutsInhibit && PROTO::shortcutsInhibit->isInhibited())
        && !(PROTO::inputCapture && PROTO::inputCapture->isCaptured());
}

static uint32_t modifier(uint32_t code) {
    switch (code) {
        case KEY_LEFTCTRL: case KEY_RIGHTCTRL: return static_cast<uint32_t>(Input::HL_MODIFIER_CTRL);
        case KEY_LEFTALT: case KEY_RIGHTALT: return static_cast<uint32_t>(Input::HL_MODIFIER_ALT);
        case KEY_LEFTSHIFT: case KEY_RIGHTSHIFT: return static_cast<uint32_t>(Input::HL_MODIFIER_SHIFT);
        case KEY_LEFTMETA: case KEY_RIGHTMETA: return static_cast<uint32_t>(Input::HL_MODIFIER_META);
        default: return 0;
    }
}

static void trigger(const Binding& binding) {
    if (binding.mods)
        Keybinds::mgr()->shadowBinds();
    (void)Config::Actions::event("luna-input,key," + std::to_string(binding.index));
}

// Modifier presses and releases must both reach the seat. A tap only counts
// after every modifier has lifted, with no intervening key or mouse action.
struct Taps {
    uint32_t down = 0, chord = 0, start = 0, previous = 0, end = 0;

    void update(const IKeyboard::SKeyEvent& event, uint32_t mod) {
        if (event.state == WL_KEYBOARD_KEY_STATE_PRESSED) {
            if (!down)
                start = event.timeMs;
            down |= mod;
            chord |= mod;
            return;
        }
        if (!(down & mod))
            return;
        down &= ~mod;
        if (down)
            return;
        const auto mask = std::exchange(chord, 0u);
        if (event.timeMs - start <= 300) {
            for (const auto& binding : bindings) {
                if (binding.key || binding.mods != mask)
                    continue;
                if (!binding.twice || (previous == mask && event.timeMs - end <= 400)) {
                    trigger(binding);
                    previous = 0;
                } else {
                    Keybinds::mgr()->shadowBinds();
                    previous = mask;
                    end = event.timeMs;
                }
                return;
            }
        }
        previous = 0;
    }
};

static Taps taps;

static bool topRow(const std::string& mode, uint32_t code, uint32_t time) {
    // Match the laptop legend in both directions, at the seat level only.
    static constexpr uint32_t function[] = {KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6,
                                            KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12};
    static constexpr uint32_t media[] = {KEY_BRIGHTNESSDOWN, KEY_BRIGHTNESSUP, KEY_SCALE, KEY_SEARCH,
                                         KEY_KBDILLUMDOWN, KEY_KBDILLUMUP, KEY_PREVIOUSSONG, KEY_PLAYPAUSE,
                                         KEY_NEXTSONG, KEY_MUTE, KEY_VOLUMEDOWN, KEY_VOLUMEUP};
    static constexpr const char* commands[] = {"brightness.lower", "brightness.raise", "", "menu.apps", "", "",
                                                "ipc.media.previous", "ipc.media.playPause", "ipc.media.next",
                                                "audio.mute-toggle", "audio.lower", "audio.raise"};
    if (mode == "function") {
        const auto key = std::ranges::find(media, code);
        if (key == std::end(media))
            return false;
        Touch::send(function[key - media], 0, time);
        return true;
    }
    const auto key = std::ranges::find(function, code);
    if (mode != "media" || key == std::end(function))
        return false;
    const auto index = key - function;
    if (code == KEY_F3)
        Snap::expose(Desktop::focusState()->monitor());
    else if (code == KEY_F5 || code == KEY_F6)
        (void)Config::Actions::event(code == KEY_F5 ? "luna-input,dimmer" : "luna-input,brighter");
    else
        (void)Config::Actions::global(std::string("omarchy:") + commands[index]);
    return true;
}

static bool punctuation(const IKeyboard::SKeyEvent& event, uint32_t mods) {
    const auto& relay = g_pInputManager->m_relay;
    const auto ime = relay.m_inputMethod.lock();
    // Direct delivery bypasses the Wayland IM grab for ASCII punctuation.
    // Leave the candidate list, paging and pending composition to the IM.
    if (!ime || !ime->hasGrab() ||
        !g_pSeatManager->m_keyboard || (g_pInputManager->getModsFromAllKBs() & Input::HL_MODIFIER_MOD5))
        return false;
    // Hyprland keeps the old string buffer after a commit clears preedit.
    const auto& preedit = ime->m_current.preeditString;
    if (preedit.committed && !preedit.string.empty())
        return false;
    // The seat's last keyboard often belongs to Fcitx. Resolve the symbol
    // on the device actually holding this key, before the IM forwards it.
    for (const auto& keyboard : g_pInputManager->m_keyboards) {
        if (!keyboard->getPressed(event.keycode) || keyboard->getClient() == ime->grabClient())
            continue;
        const auto state = keyboard->m_xkbState ? keyboard->m_xkbState : keyboard->m_xkbSymState;
        if (!state)
            continue;
        const auto symbol = xkb_state_key_get_utf32(state, event.keycode + 8);
        if (symbol > 127 || !std::ispunct(static_cast<unsigned char>(symbol)))
            return false;
        Touch::send(event.keycode, mods, event.timeMs);
        return true;
    }
    return false;
}

static void key(IKeyboard::SKeyEvent event, Event::SCallbackInfo& info) {
    const auto code = event.keycode;
    const bool press = event.state == WL_KEYBOARD_KEY_STATE_PRESSED;
    if (!press && consumed.erase(code)) {
        info.cancelled = true;
        return;
    }
    if (bindings.empty() && apps.empty())
        return;
    if (info.cancelled || !available()) {
        taps = {};
        return;
    }
    if (const auto mod = modifier(code)) {
        if (bindings.empty())
            return;
        // Fcitx relays modifiers through its virtual keyboard. A delayed
        // release can arrive after the next press on the original device.
        if (const auto ime = g_pInputManager->m_relay.m_inputMethod.lock(); ime && ime->hasGrab()) {
            const auto client = ime->grabClient();
            const bool held = std::ranges::any_of(g_pInputManager->m_keyboards, [&](const auto& keyboard) {
                return keyboard->getClient() != client && keyboard->getPressed(code);
            });
            if (held != press)
                return;
        }
        taps.update(event, mod);
        return;
    }
    taps = {};
    if (!press)
        return;
    const auto mods = static_cast<uint32_t>(g_pInputManager->getModsFromAllKBs() & Touch::modifiers);
    for (const auto& binding : bindings) {
        if (binding.key && binding.key == code && binding.mods == mods) {
            info.cancelled = true;
            if (consumed.insert(code).second)
                trigger(binding);
            return;
        }
    }
    const auto window = Desktop::focusState()->window();
    if (apps.empty() || !window || (mods & ~static_cast<uint32_t>(Input::HL_MODIFIER_SHIFT)))
        return;
    const auto found = apps.find(window->metadata().appID());
    if (found == apps.end())
        return;
    const auto& app = found->second;
    if ((!mods && topRow(app.top, code, event.timeMs)) || (app.punctuation && punctuation(event, mods))) {
        consumed.insert(code);
        info.cancelled = true;
    }
}

static int position(lua_State* lua) {
    if (g_pSessionLockManager->isSessionLocked())
        return 0;
    auto point = g_pInputManager->getMouseCoordsInternal();
    auto input = g_pInputManager->m_relay.getFocusedTextInput();
    if (lua_toboolean(lua, 1) && input && input->isEnabled() && input->hasCursorRectangle()) {
        const auto surface = Desktop::View::CWLSurface::fromResource(input->focusedSurface());
        const auto box = surface ? surface->getSurfaceBoxGlobal() : std::nullopt;
        const auto cursor = input->cursorBox();
        if (box && cursor.h > 0 && box->containsPoint(box->pos() + cursor.pos()))
            point = box->pos() + cursor.pos() + Vector2D{0.0, cursor.h};
    }
    if (const auto monitor = State::monitorState()->query().vec(point).run()) {
        const auto local = (point - monitor->m_position).round();
        (void)Config::Actions::event(std::format("luna-input,at,{},{},{}", monitor->m_name, local.x, local.y));
    }
    return 0;
}

static void reset() {
    taps = {};
    waitingForField = false;
    if (timer)
        timer->updateTimeout(std::nullopt);
}

static int configure(lua_State* lua) {
    if (!lua_istable(lua, 1))
        return 0;
    reset();
    bindings.clear();
    apps.clear();
    auto number = [&](const char* name) {
        lua_getfield(lua, -1, name);
        const auto value = static_cast<uint32_t>(lua_tointeger(lua, -1));
        lua_pop(lua, 1);
        return value;
    };
    auto flag = [&](const char* name) {
        lua_getfield(lua, -1, name);
        const bool value = lua_toboolean(lua, -1);
        lua_pop(lua, 1);
        return value;
    };
    auto text = [&](const char* name) {
        const auto type = lua_getfield(lua, -1, name);
        const std::string value = type == LUA_TSTRING ? lua_tostring(lua, -1) : "";
        lua_pop(lua, 1);
        return value;
    };
    hold = flag("hold");
    watchField = flag("watchField");
    waitingForField = watchField;
    auto rows = [&](const char* name, auto read) {
        if (lua_getfield(lua, 1, name) == LUA_TTABLE) {
            for (int index = 1; index <= 128; ++index) {
                const bool valid = lua_rawgeti(lua, -1, index) == LUA_TTABLE;
                if (valid) read();
                lua_pop(lua, 1);
                if (!valid) break;
            }
        }
        lua_pop(lua, 1);
    };
    rows("bindings", [&] { bindings.push_back({number("key"), number("mods"), number("index"), flag("twice")}); });
    rows("apps", [&] { apps[text("app")] = {flag("punctuation"), text("top")}; });
    return 0;
}

static void start() {
    auto& events = Event::bus()->m_events;
    timer = makeShared<CEventLoopTimer>(std::nullopt, [](auto, void*) {
        if (hold && available() && g_pInputManager->getMouseCoordsInternal().distance(origin) <= 6)
            (void)Config::Actions::event("luna-input,show");
    }, nullptr);
    g_pEventLoopManager->addTimer(timer);
    listeners.push_back(g_pSessionLockManager->m_events.lock.listen(reset));
    listeners.push_back(events.input.keyboard.focus.listen([](auto surface) {
        reset();
        waitingForField = watchField && surface;
    }));
    // An app may focus its first text field well after mapping its window.
    // Notify the shell once, after the client has enabled Wayland text input.
    listeners.push_back(events.render.pre.listen([](auto) {
        if (!waitingForField)
            return;
        const auto input = g_pInputManager->m_relay.getFocusedTextInput();
        if (!input || !input->isEnabled() || input->focusedSurface() != g_pSeatManager->m_state.keyboardFocus.lock())
            return;
        waitingForField = false;
        if (const auto window = Desktop::focusState()->window(); window && available())
            (void)Config::Actions::event(std::format("luna-input,field,{:x}", window));
    }));
    listeners.push_back(events.input.keyboard.key.listen(key));
    listeners.push_back(events.input.mouse.button.listen([](auto event, auto& info) {
        taps = {};
        if (!hold)
            return;
        timer->updateTimeout(std::nullopt);
        if (event.button == BTN_LEFT && event.state == WL_POINTER_BUTTON_STATE_PRESSED && !info.cancelled && available()) {
            origin = g_pInputManager->getMouseCoordsInternal();
            timer->updateTimeout(std::chrono::milliseconds(550));
        }
    }));
    listeners.push_back(events.layer.closed.listen([](PHLLS layer) {
        if (layer->m_namespace != "luna-desktop")
            return;
        if (std::ranges::none_of(Desktop::viewState()->layers(), [&](const auto& other) {
                return other != layer && validMapped(other) && other->m_namespace == "luna-desktop";
            })) {
            reset();
            bindings.clear();
            apps.clear();
            hold = false;
            watchField = false;
        }
    }));
}

static void stop() {
    listeners.clear();
    if (timer) {
        g_pEventLoopManager->removeTimer(timer);
        timer.reset();
    }
}

} // namespace Luna::Sources
