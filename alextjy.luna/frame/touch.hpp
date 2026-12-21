#pragma once

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <aquamarine/input/Input.hpp>
#include <libinput.h>

namespace Luna::Touch {

constexpr auto modifiers = Input::HL_MODIFIER_CTRL | Input::HL_MODIFIER_ALT | Input::HL_MODIFIER_SHIFT | Input::HL_MODIFIER_META;

struct Rule {
    std::string trigger, app, action;
    uint32_t fingers, key, mods, code, mask, index;
    bool focus;
};

static std::vector<Rule> rules;
static lua_Integer revision = 0;
static std::set<uint32_t> pressedKeys, pressedButtons;
static uint32_t hyperKey = 0;

// Hyprland has a per-device speed, but no touchpad-only sensitivity key.
// Leave its device configuration intact so reset also honors later changes.
static std::optional<double> trackingSpeed;
static int dragMode = 0;

struct Touchpads {
    int devices = 0, fingers = 0;
    uint32_t reservedSwipe = 0;
    double sensitivity = 0;
    bool speedFailed = false;
    bool operator==(const Touchpads&) const = default;
};

static Touchpads touchpads;

static Touchpads applySpeed(std::optional<double> speed) {
    Touchpads pads;
    if (dragMode == LIBINPUT_CONFIG_3FG_DRAG_ENABLED_3FG) pads.reservedSwipe = 3;
    if (dragMode == LIBINPUT_CONFIG_3FG_DRAG_ENABLED_4FG) pads.reservedSwipe = 4;
    const auto previous = std::exchange(trackingSpeed, speed);
    for (const auto& pointer : g_pInputManager->m_pointers) {
        const auto backend = pointer->m_isTouchpad ? pointer->aq() : nullptr;
        const auto device = backend ? backend->getLibinputHandle() : nullptr;
        if (!device)
            continue;
        const double original = std::clamp(Config::mgr()->getDeviceFloat(pointer->m_hlName, "sensitivity", "input:sensitivity"), -1.f, 1.f);
        if (pointer->m_connected) {
            if (!pads.devices) pads.sensitivity = original;
            ++pads.devices;
            pads.fingers = std::max(pads.fingers, libinput_device_config_3fg_drag_get_finger_count(device));
            // Hyprland's swipe event has no device ID. Reserve it only when
            // all connected touchpads actually use the selected drag mode.
            if (libinput_device_config_3fg_drag_get_enabled(device) != dragMode)
                pads.reservedSwipe = 0;
        }
        const double current = libinput_device_config_accel_get_speed(device);
        if (!speed && (!previous || std::abs(current - *previous) > 1e-6))
            continue;
        const double next = speed.value_or(original);
        if (std::abs(current - next) > 1e-6 && libinput_device_config_accel_set_speed(device, next) != LIBINPUT_CONFIG_STATUS_SUCCESS)
            pads.speedFailed = true;
    }
    return pads;
}

static void refreshTouchpads() {
    const auto updated = applySpeed(trackingSpeed);
    if (updated == touchpads) return;
    touchpads = updated;
    (void)Config::Actions::event("luna-touchpad-devices");
}

static int touchpad(lua_State* lua) {
    std::optional<double> speed;
    if (lua_type(lua, 1) == LUA_TNUMBER && std::abs(lua_tonumber(lua, 1)) <= 1)
        speed = lua_tonumber(lua, 1);
    dragMode = lua_tointeger(lua, 2);
    touchpads = applySpeed(speed);
    lua_pushinteger(lua, touchpads.devices);
    lua_pushinteger(lua, touchpads.fingers);
    lua_pushnumber(lua, touchpads.sensitivity);
    lua_pushboolean(lua, touchpads.speedFailed);
    return 4;
}

static PHLLS focusedLayer() {
    return layerForSurface(g_pSeatManager->m_state.keyboardFocus.lock());
}

static bool available() {
    if (rules.empty() || pointer.grab.active() || g_layoutManager->dragController()->target()
        || Snap::inputBlocked() || g_pInputManager->hasHeldButtons())
        return false;
    const auto layer = focusedLayer();
    return !layer || layer->m_namespace == "luna-desktop";
}

static bool overClientArea() {
    const auto point = g_pInputManager->getMouseCoordsInternal();
    const auto output = State::monitorState()->query().vec(point).run();
    return output && !panelAt(point, output) && !hitTest(point).frame;
}

static PHLWINDOW pointedWindow() {
    const auto point = g_pInputManager->getMouseCoordsInternal();
    const auto output = State::monitorState()->query().vec(point).run();
    if (!output || panelAt(point, output))
        return nullptr;
    return Desktop::viewState()->hitTest().windowAt(point, Desktop::View::ALLOW_FLOATING);
}

struct Context {
    PHLWINDOWREF window, pointed;
    PHLMONITORREF monitor;
    PHLWORKSPACEREF workspace;
    std::string app;
    std::optional<std::string> pointedApp;
    uint32_t mods = 0;
    bool hadWindow = false, desktop = false;

    static Context current() {
        const auto active = Desktop::focusState()->window();
        const auto output = Desktop::focusState()->monitor();
        const auto mods = hyperKey ? modifiers : g_pInputManager->getModsFromAllKBs() & modifiers;
        const auto target = std::ranges::any_of(rules, &Rule::focus) ? pointedWindow() : nullptr;
        return {active, target, output, output ? output->m_activeWorkspace : nullptr,
                active ? active->metadata().appID() : "",
                validMapped(target) ? std::make_optional(target->metadata().appID()) : std::nullopt,
                static_cast<uint32_t>(mods), !!active, !!focusedLayer()};
    }

    bool valid() const {
        const auto active = Desktop::focusState()->window();
        return available() && monitor && monitor == Desktop::focusState()->monitor() && monitor->m_activeWorkspace == workspace
            && desktop == !!focusedLayer() && hadWindow == !!active && window.lock() == active
            && (!active || active->metadata().appID() == app);
    }

    bool applies(const Rule& rule) const {
        // Match the original target even if it closed. Falling through to a
        // global rule here could execute a different action on release.
        if (rule.focus)
            return pointedApp && (rule.app.empty() || *pointedApp == rule.app);
        // An empty desktop has no client to receive shortcuts. Workspace
        // commands must still work after "Show desktop" removes focus.
        if (desktop) {
            const auto& action = rule.action;
            return rule.app.empty() && (action == "expose" || action == "start" || action == "launchApp"
                || action == "runScript" || action == "switchPrev" || action == "switchNext" || action.contains('.')
                || action == "showDesktop" || action == "restoreDesktop" || action == "cycleForward" || action == "cycleBack");
        }
        if (rule.app.empty())
            return true;
        return app == rule.app;
    }

    const Rule* match(std::string_view trigger, uint32_t fingers = 0, uint32_t key = 0) const {
        const Rule* fallback = nullptr;
        for (const auto& rule : rules) {
            if (rule.fingers != fingers || rule.trigger != trigger || rule.key != key || rule.mods != mods || !applies(rule))
                continue;
            if (rule.app.empty())
                fallback = &rule;
            else
                return rule.action == "passThrough" ? nullptr : &rule;
        }
        return fallback && fallback->action != "passThrough" ? fallback : nullptr;
    }
};

// Deliver directly to the seat. A generated click or shortcut must never
// enter the input listeners again, even if it is also a configured trigger.
static void send(uint32_t code, uint32_t mask, uint32_t time, bool twice = false) {
    const auto keyboard = g_pSeatManager->m_keyboard.lock();
    const bool mouse = code >= BTN_LEFT && code <= BTN_EXTRA;
    if ((!mouse && (!keyboard || !g_pSeatManager->m_state.keyboardFocus)) || (mouse && !g_pSeatManager->m_state.pointerFocus))
        return;
    if (keyboard) {
        const auto& state = keyboard->m_modifiersState;
        g_pSeatManager->sendKeyboardMods(g_pInputManager->hyprlandModsToXkb(keyboard, Input::ModifierMask(mask)), 0, state.locked, state.group);
    }
    if (mouse) {
        for (int i = 0; i < (twice ? 2 : 1); ++i) {
            g_pSeatManager->sendPointerButton(time + i, code, WL_POINTER_BUTTON_STATE_PRESSED);
            g_pSeatManager->sendPointerButton(time + i, code, WL_POINTER_BUTTON_STATE_RELEASED);
            g_pSeatManager->sendPointerFrame();
        }
    } else {
        g_pSeatManager->sendKeyboardKey(time, code, WL_KEYBOARD_KEY_STATE_PRESSED);
        g_pSeatManager->sendKeyboardKey(time, code, WL_KEYBOARD_KEY_STATE_RELEASED);
    }
    if (keyboard) {
        const auto& state = keyboard->m_modifiersState;
        const auto original = g_pInputManager->hyprlandModsToXkb(keyboard, g_pInputManager->getModsFromAllKBs());
        g_pSeatManager->sendKeyboardMods(original, state.latched, state.locked, state.group);
    }
}

static void perform(const Rule& rule, uint32_t time) {
    using namespace Config::Actions;
    if (rule.mods)
        Keybinds::mgr()->shadowBinds();
    if (rule.focus) {
        const auto target = pointedWindow();
        if (!validMapped(target) || (!rule.app.empty() && rule.app != target->metadata().appID()))
            return;
        Desktop::focusState()->fullWindowFocus(target, Desktop::FOCUS_REASON_CLICK);
        if (Desktop::focusState()->window() != target)
            return;
    }
    const auto active = Desktop::focusState()->window();
    const auto monitor = Desktop::focusState()->monitor();
    const auto& action = rule.action;
    if (action == "start" || action == "launchApp" || action == "runScript")
        (void)event(std::format("luna-touch,{},{}", rule.index, revision));
    else if (action == "sendKeys" && active && rule.code > 0 && rule.code <= KEY_F24)
        send(rule.code, rule.mask, time);
    else if (action == "centerClick")
        send(BTN_MIDDLE, 0, time);
    else if (action == "rightClick")
        send(BTN_RIGHT, 0, time);
    else if (action == "leftClick" || action == "doubleClick" || action == "ctrlClick" || action == "shiftClick") {
        const auto mask = action == "ctrlClick" ? Input::HL_MODIFIER_CTRL :
            action == "shiftClick" ? Input::HL_MODIFIER_SHIFT : Input::HL_MODIFIER_NONE;
        send(BTN_LEFT, static_cast<uint32_t>(mask), time, action == "doubleClick");
    } else if (action == "hyperKey")
        hyperKey = rule.key;
    else if (action == "switchPrev" || action == "switchNext")
        (void)changeWorkspace(action == "switchPrev" ? "r-1" : "r+1");
    else if (action == "toggleFloat")
        (void)floatWindow(TOGGLE_ACTION_TOGGLE);
    else if (action == "togglePin")
        (void)pinWindow(TOGGLE_ACTION_TOGGLE);
    else if (action.contains('.'))
        (void)global("omarchy:" + action);
    else if (monitor) {
        using Snap::Action;
        if (action == "expose")
            Snap::expose(monitor);
        else if (action == "showDesktop" || action == "restoreDesktop")
            Snap::taskGesture(nullptr, monitor, action == "showDesktop" ? Action::Minimize : Action::Restore);
        else if (action == "cycleForward" || action == "cycleBack")
            Snap::taskGesture(nullptr, monitor, action == "cycleForward" ? Action::CycleForward : Action::CycleBack);
        else if (active) {
            const auto found = std::ranges::find(Snap::actionNames, action);
            if (found != Snap::actionNames.end())
                Snap::Destination{static_cast<Action>(found - Snap::actionNames.begin()), {}, active->m_monitor}.apply(frameOf(active));
        }
    }
}

static SP<CEventLoopTimer> timer;

struct Gesture {
    enum class Source { Idle, Swipe, Pinch, Scroll, Hold };
    Source source = Source::Idle;
    Context context;
    uint32_t fingers = 0, startTime = 0;
    std::chrono::steady_clock::time_point last;
    Vector2D delta;
    double rotation = 0, scale = 1;
    int axes = 0;
    bool cancelled = false, captured = false;
    bool passScroll = false;
    std::vector<IPointer::SAxisEvent> pendingScroll;
    Snap::Direction sector = Snap::Neutral;
    std::optional<uint32_t> visibleRule;

    void indicate(const Rule* rule) {
        if (!rule) {
            if (visibleRule)
                (void)Config::Actions::event("luna-touch-preview,hide");
            visibleRule.reset();
            return;
        }
        if (visibleRule == rule->index)
            return;
        const auto point = g_pInputManager->getMouseCoordsInternal();
        const auto output = State::monitorState()->query().vec(point).run();
        if (!output)
            return;
        visibleRule = rule->index;
        const auto local = (point - output->m_position).round();
        (void)Config::Actions::event(std::format("luna-touch-preview,{},{},{},{},{}", rule->index, output->m_name, local.x, local.y, revision));
    }

    void cancel() {
        cancelled = true;
        indicate(nullptr);
        if (timer)
            timer->updateTimeout(std::nullopt);
    }

    void begin(Source kind, uint32_t count, uint32_t time, Context initial) {
        cancel();
        *this = {};
        source = kind;
        fingers = count;
        startTime = time;
        context = std::move(initial);
        last = std::chrono::steady_clock::now();
        if (kind == Source::Hold)
            timer->updateTimeout(std::chrono::milliseconds(Snap::options.holdTime));
        else
            timer->updateTimeout(std::chrono::milliseconds(Snap::options.timeout));
    }

    void check() {
        const auto now = std::chrono::steady_clock::now();
        if (cancelled || (source != Source::Hold && now - last > std::chrono::milliseconds(Snap::options.timeout)) || !context.valid()) {
            cancel();
            return;
        }
        last = now;
        if (source != Source::Hold)
            timer->updateTimeout(std::chrono::milliseconds(Snap::options.timeout));
    }

    std::string_view direction(double distance) {
        constexpr std::array names{"swipeLeft", "swipeRight", "swipeUp", "swipeDown",
                                   "swipeTopLeft", "swipeTopRight", "swipeBottomLeft", "swipeBottomRight", ""};
        if (source == Source::Hold)
            return "holdRelease";
        if (source == Source::Pinch)
            return Snap::pinch(scale, rotation, Snap::options.pinch, Snap::options.turnAngle, distance);
        const auto motion = Snap::options.invert ? -delta : delta;
        sector = Snap::swipe(motion, distance * Snap::options.threshold, source == Source::Scroll, sector);
        return names[sector];
    }

    const Rule* selected() {
        const auto input = direction(1);
        const auto rule = input.empty() ? nullptr : context.match(input, fingers);
        if (rule && rule->focus) {
            const auto target = context.pointed.lock();
            if (!validMapped(target) || target->metadata().appID() != context.pointedApp || target != pointedWindow())
                return nullptr;
        }
        return rule;
    }

    void finish(uint32_t time, bool aborted) {
        const bool timely = source == Source::Hold ? time - startTime >= static_cast<uint32_t>(Snap::options.holdTime)
            : std::chrono::steady_clock::now() - last <= std::chrono::milliseconds(Snap::options.timeout);
        const auto rule = !aborted && !cancelled && timely && context.valid() ? selected() : nullptr;
        cancel();
        *this = {};
        if (rule)
            perform(*rule, time);
    }
};

static Gesture gesture;
using Source = Gesture::Source;

static void begin(Source kind, uint32_t fingers, uint32_t time, Event::SCallbackInfo& info) {
    if (Snap::forwarding || info.cancelled || !available() || (fingers == 2 && !overClientArea()))
        return;
    auto context = Context::current();
    const bool relevant = std::ranges::any_of(rules, [&](const Rule& rule) {
        return rule.fingers == fingers && rule.mods == context.mods && rule.action != "passThrough"
            && rule.trigger != "holdRelease" && rule.trigger.starts_with("swipe") == (kind == Source::Swipe)
            && context.match(rule.trigger, fingers);
    });
    if (!relevant)
        return;
    gesture.begin(kind, fingers, time, std::move(context));
    info.cancelled = true;
}

// We know the finger count at begin, but only learn the direction on
// motion. Forward the accumulated motion of an unbound direction once,
// then leave the remaining updates and end to Hyprland and the client.
static void update(uint32_t time, Event::SCallbackInfo& info) {
    gesture.cancelled |= info.cancelled;
    gesture.check();
    info.cancelled = true;
    if (gesture.cancelled)
        return;
    if (!gesture.captured) {
        const auto input = gesture.direction(.2);
        if (input.empty())
            return;
        gesture.captured = gesture.context.match(input, gesture.fingers);
    }
    if (gesture.captured) {
        gesture.indicate(gesture.selected());
        return;
    }
    gesture.cancel();
    const auto pending = std::exchange(gesture, {});
    Snap::forwarding = true;
    if (pending.source == Source::Swipe) {
        g_pInputManager->onSwipeBegin({pending.startTime, pending.fingers});
        g_pInputManager->onSwipeUpdate({time, pending.fingers, pending.delta});
    } else {
        g_pInputManager->onPinchBegin({pending.startTime, pending.fingers});
        g_pInputManager->onPinchUpdate({time, pending.fingers, pending.delta, pending.scale, pending.rotation});
    }
    Snap::forwarding = false;
}

static void axis(IPointer::SAxisEvent event, Event::SCallbackInfo& info) {
    const bool scrolling = event.source == WL_POINTER_AXIS_SOURCE_FINGER && gesture.source == Source::Scroll;
    if (!scrolling)
        Snap::gesture.axis(event, info);
    if (Snap::forwarding || info.cancelled || (rules.empty() && gesture.source != Source::Scroll))
        return;
    const bool horizontal = event.axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL;
    const bool inverted = event.relativeDirection == WL_POINTER_AXIS_RELATIVE_DIRECTION_INVERTED;
    const double value = inverted ? -event.delta : event.delta;
    if (event.source == WL_POINTER_AXIS_SOURCE_WHEEL && value != 0) {
        const auto trigger = horizontal ? (value < 0 ? "wheelLeft" : "wheelRight") : (value < 0 ? "wheelUp" : "wheelDown");
        const auto context = Context::current();
        if (const auto rule = context.match(trigger); rule && available() && overClientArea()) {
            info.cancelled = true;
            perform(*rule, event.timeMs);
        }
        return;
    }
    if (event.source != WL_POINTER_AXIS_SOURCE_FINGER)
        return;
    if (!scrolling) {
        if (!value || !available() || !overClientArea())
            return;
        auto context = Context::current();
        constexpr std::array directions{"swipeLeft", "swipeRight", "swipeUp", "swipeDown"};
        if (!std::ranges::any_of(directions, [&](auto name) { return context.match(name, 2); }))
            return;
        gesture.begin(Source::Scroll, 2, event.timeMs, std::move(context));
    }
    const int bit = 1 << event.axis;
    if (value == 0)
        gesture.axes &= ~bit;
    else
        gesture.axes |= bit;
    if (gesture.passScroll) {
        if (!gesture.axes)
            gesture = {};
        return;
    }
    gesture.check();
    info.cancelled = true;
    if (horizontal) gesture.delta.x += value;
    else gesture.delta.y += value;
    // Horizontal and vertical samples arrive separately. Wait for enough
    // motion to distinguish a sideways gesture from ordinary scrolling.
    if (!gesture.cancelled && !gesture.captured) {
        const auto input = gesture.direction(std::min(.2, 4. / Snap::options.threshold));
        if (input.empty() && gesture.axes && gesture.pendingScroll.size() < 8) {
            gesture.pendingScroll.push_back(event);
            return;
        }
        if (input.empty() || !gesture.context.match(input, 2)) {
            gesture.cancel();
            gesture.passScroll = true;
            Snap::forwarding = true;
            for (const auto& sample : gesture.pendingScroll)
                g_pInputManager->onMouseWheel(sample);
            Snap::forwarding = false;
            gesture.pendingScroll.clear();
            if (!gesture.axes)
                gesture = {};
            info.cancelled = false;
            return;
        }
        gesture.captured = true;
        gesture.pendingScroll.clear();
    }
    if (!gesture.axes)
        gesture.finish(event.timeMs, false);
    else if (!gesture.cancelled)
        gesture.indicate(gesture.selected());
}

static void button(IPointer::SButtonEvent event, Event::SCallbackInfo& info) {
    if (event.state == WL_POINTER_BUTTON_STATE_RELEASED) {
        if (pressedButtons.erase(event.button))
            info.cancelled = true;
        return;
    }
    gesture.cancel();
    if (info.cancelled || !available())
        return;
    std::string_view trigger;
    switch (event.button) {
        case BTN_LEFT: trigger = "leftButton"; break;
        case BTN_RIGHT: trigger = "rightButton"; break;
        case BTN_MIDDLE: trigger = "middleButton"; break;
        case BTN_SIDE: trigger = "sideButton"; break;
        case BTN_EXTRA: trigger = "extraButton"; break;
        default: return;
    }
    const auto context = Context::current();
    const auto rule = context.match(trigger);
    if (!rule || (event.button == BTN_LEFT && !rule->mods) || !overClientArea())
        return;
    pressedButtons.insert(event.button);
    info.cancelled = true;
    perform(*rule, event.timeMs);
}

static void key(IKeyboard::SKeyEvent event, Event::SCallbackInfo& info) {
    if (event.state == WL_KEYBOARD_KEY_STATE_RELEASED) {
        if (event.keycode == hyperKey)
            hyperKey = 0;
        if (pressedKeys.erase(event.keycode))
            info.cancelled = true;
        return;
    }
    if (info.cancelled)
        return;
    if (event.keycode == KEY_ESC && gesture.source != Source::Idle && !gesture.cancelled) {
        gesture.cancel();
        pressedKeys.insert(event.keycode);
        info.cancelled = true;
        return;
    }
    if (!hyperKey && std::ranges::none_of(rules, [&](const Rule& rule) {
        return rule.key == event.keycode && rule.trigger == "key";
    }))
        return;
    if (!available())
        return;
    const auto context = Context::current();
    const auto rule = context.match("key", 0, event.keycode);
    if (!rule && !hyperKey)
        return;
    info.cancelled = true;
    if (!pressedKeys.insert(event.keycode).second)
        return;
    if (rule)
        perform(*rule, event.timeMs);
    else
        send(event.keycode, static_cast<uint32_t>(modifiers), event.timeMs);
}

static std::vector<CHyprSignalListener> listeners, pointers;
static UP<SEventLoopDoLaterLock> pendingDevices;

// Hold events are emitted on the pointer itself, outside the gesture bus.
static void watchPointers() {
    pointers.clear();
    const bool holds = std::ranges::any_of(rules, [](const auto& rule) { return rule.trigger == "holdRelease"; });
    for (const auto& device : g_pInputManager->m_pointers) {
        if (!device->m_isTouchpad)
            continue;
        // A removed touchpad may never send an axis stop or gesture end.
        pointers.push_back(device->m_events.destroy.listen([] {
            gesture.cancel();
            gesture = {};
            if (Snap::gesture.source == Snap::Gesture::Source::Fingers || Snap::gesture.source == Snap::Gesture::Source::Pinch)
                Snap::gesture.reset();
            (void)Config::Actions::event("luna-touchpad-devices");
        }));
        if (!holds)
            continue;
        pointers.push_back(device->m_pointerEvents.holdBegin.listen([](auto event) {
            if (!available() || !overClientArea())
                return;
            auto context = Context::current();
            if (context.match("holdRelease", event.fingers))
                gesture.begin(Source::Hold, event.fingers, event.timeMs, std::move(context));
        }));
        pointers.push_back(device->m_pointerEvents.holdEnd.listen([](auto event) {
            if (gesture.source == Source::Hold)
                gesture.finish(event.timeMs, event.cancelled);
        }));
    }
}

static void reset() {
    gesture.cancel();
    gesture = {};
    hyperKey = 0;
}

static int configure(lua_State* lua) {
    if (!lua_istable(lua, 1))
        return 0;
    lua_getfield(lua, 1, "revision");
    revision = lua_tointeger(lua, -1);
    lua_pop(lua, 1);
    auto text = [&](const char* name) {
        const auto type = lua_getfield(lua, -1, name);
        const std::string value = type == LUA_TSTRING ? lua_tostring(lua, -1) : "";
        lua_pop(lua, 1);
        return value;
    };
    auto number = [&](const char* name) {
        lua_getfield(lua, -1, name);
        const auto value = lua_tointeger(lua, -1);
        lua_pop(lua, 1);
        return static_cast<uint32_t>(value);
    };
    rules.clear();
    for (int i = 1; i <= 128; ++i) {
        if (lua_rawgeti(lua, 1, i) != LUA_TTABLE) {
            lua_pop(lua, 1);
            break;
        }
        lua_getfield(lua, -1, "focus");
        const bool focus = lua_toboolean(lua, -1);
        lua_pop(lua, 1);
        rules.push_back({text("trigger"), text("app"), text("action"), number("fingers"), number("key"),
                         number("mods"), number("code"), number("mask"), number("index"), focus});
        lua_pop(lua, 1);
    }
    // A settings reload can happen before lift. Finish consuming the
    // captured stream without executing an action from the replacement list.
    hyperKey = 0;
    gesture.cancel();
    if (gesture.source == Source::Hold)
        gesture = {};
    watchPointers();
    return 0;
}

static void start() {
    auto& events = Event::bus()->m_events;
    if (!HyprlandAPI::addLuaFunction(handle, "luna", "touchpad", touchpad))
        throw std::runtime_error("Failed to register Luna touchpad settings");
    // Hyprland reapplies all pointer configurations on input changes.
    listeners.push_back(events.config.props_refreshed.listen([](bool) { refreshTouchpads(); }));
    timer = makeShared<CEventLoopTimer>(std::nullopt, [](auto, void*) {
        if (gesture.source == Source::Hold && !gesture.cancelled && gesture.context.valid())
            gesture.indicate(gesture.selected());
        else
            gesture.cancel();
    }, nullptr);
    g_pEventLoopManager->addTimer(timer);
    listeners.push_back(events.input.mouse.axis.listen(axis));
    listeners.push_back(events.input.mouse.button.listen(button));
    listeners.push_back(events.input.keyboard.key.listen(key));
    listeners.push_back(events.gesture.swipe.begin.listen([](auto event, auto& info) {
        // libinput may still classify a fast start as a swipe. Keep Omarchy
        // and custom swipe bindings intact, consuming just this finger count
        // through release, even if the user changes modes mid-gesture.
        if (touchpads.devices && touchpads.reservedSwipe == event.fingers && !Snap::forwarding) {
            gesture.begin(Source::Swipe, event.fingers, event.timeMs, {});
            gesture.cancel();
            info.cancelled = true;
            return;
        }
        begin(Source::Swipe, event.fingers, event.timeMs, info);
    }));
    listeners.push_back(events.gesture.swipe.update.listen([](auto event, auto& info) {
        if (gesture.source == Source::Swipe) {
            gesture.delta += event.delta;
            update(event.timeMs, info);
        }
    }));
    listeners.push_back(events.gesture.swipe.end.listen([](auto event, auto& info) {
        if (gesture.source == Source::Swipe) {
            gesture.finish(event.timeMs, event.cancelled || info.cancelled);
            info.cancelled = true;
        }
    }));
    listeners.push_back(events.gesture.pinch.begin.listen([](auto event, auto& info) {
        begin(Source::Pinch, event.fingers, event.timeMs, info);
    }));
    listeners.push_back(events.gesture.pinch.update.listen([](auto event, auto& info) {
        if (gesture.source == Source::Pinch) {
            gesture.rotation += event.rotation;
            gesture.scale = event.scale;
            gesture.delta += event.delta;
            update(event.timeMs, info);
        }
    }));
    listeners.push_back(events.gesture.pinch.end.listen([](auto event, auto& info) {
        if (gesture.source == Source::Pinch) {
            gesture.finish(event.timeMs, event.cancelled || info.cancelled);
            info.cancelled = true;
        }
    }));
    listeners.push_back(g_pSessionLockManager->m_events.lock.listen(reset));
    listeners.push_back(events.monitor.layoutChanged.listen([] { gesture.cancel(); }));
    listeners.push_back(events.input.keyboard.focus.listen([](auto) {
        if (gesture.source != Source::Idle)
            gesture.cancel();
    }));
    listeners.push_back(g_pCompositor->m_aqBackend->events.newPointer.listen([](auto) {
        pendingDevices = g_pEventLoopManager->doLaterLock([] {
            watchPointers();
            refreshTouchpads();
        });
    }));
    watchPointers();
}

static void stop() {
    reset();
    if (trackingSpeed && g_pInputManager && Config::mgr()) applySpeed(std::nullopt);
    dragMode = 0;
    touchpads = {};
    if (timer) {
        g_pEventLoopManager->removeTimer(timer);
        timer.reset();
    }
    pendingDevices.reset();
    pointers.clear();
    listeners.clear();
    rules.clear();
    pressedKeys.clear();
    pressedButtons.clear();
}

} // namespace Luna::Touch
