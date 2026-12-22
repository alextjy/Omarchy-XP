#pragma once

#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/protocols/InputCapture.hpp>
#include <hyprland/src/protocols/ShortcutsInhibit.hpp>
#include <hyprutils/utils/ScopeGuard.hpp>
#include "recognition.hpp"

namespace Luna::Snap {

struct Drag {
    // The compositor may end a drag without a release. Escape vetoes a
    // pending drop even if the physical button is released afterwards.
    enum class Drop { Pending, Released, Cancelled };
    Drop drop = Drop::Pending;
    WP<Frame> frame;
    WP<Frame> pressed;
    Vector2D start;
    CBox original;
    bool wasTiled = false;
    Destination destination;

    void press() {
        if (g_layoutManager->dragController()->target() || g_pSessionLockManager->isSessionLocked())
            return;
        *this = {};
        if (!options.edgeSnap && !options.resizeAdjacent && !options.dragRestore)
            return;
        start = g_pInputManager->getMouseCoordsInternal();
        const auto window = Desktop::viewState()->hitTest().windowAt(start,
            Desktop::View::ALLOW_FLOATING | Desktop::View::INPUT_EXTENTS | Desktop::View::RESERVED_EXTENTS);
        if (!eligible(window) || Fullscreen::controller()->isFullscreen(window))
            return;
        if (const auto owner = frameOf(window))
            rememberDragStart(owner);
    }

    void update() {
        const auto& drag = g_layoutManager->dragController();
        const auto target = drag->target();
        if (!target || drop == Drop::Cancelled || g_pSessionLockManager->isSessionLocked())
            return;
        const auto window = target->window();
        if (!eligible(window))
            return;
        const auto owner = frameOf(window);
        if (!owner)
            return;
        if (drag->mode() != MBIND_MOVE) {
            resizeAdjacent(owner, pointer.grab.owner == owner ? pointer.grab.edge : ::Layout::CORNER_NONE);
            return;
        }
        // Menu Move finishes on a click or Enter, without a held button.
        if (pointer.grab.fromMenu() || (!pointer.grab.dragging() && !drag->dragThresholdReached()))
            return;
        const auto point = g_pInputManager->getMouseCoordsInternal();
        if (!frame && !pointer.grab.dragging() && pressed == owner) {
            if (point.distance(start) < 3)
                return;
            // The client or a compositor binding started this move. Preserve
            // the relative grab point as the window leaves its grid cell.
            const auto snapped = owner->placement.snapped;
            owner->placement = {};
            if (options.dragRestore && !snapped.empty() && window->isFloating()) {
                const auto fraction = ((start - snapped.pos()) / snapped.size()).clamp({}, {1, 1});
                auto box = CBox{point - fraction * original.size(), original.size()}.round();
                g_layoutManager->setTargetGeom(box, target);
                target->warpPositionSize();
                if (drag->updateDragWindow())
                    return;
            }
        }
        if (!options.edgeSnap)
            return;
        const auto monitor = State::monitorState()->query().vec(point).run();
        frame = owner;
        destination = {};
        if (monitor && owner->enabled(Part::Maximize)) {
            const auto zone = edgeAt(monitor->logicalBox(), point, options.distance, options.corner);
            if (zone != Neutral)
                destination = {options.edges[zone], {}, monitor};
        }
        preview.show(destination, owner);
    }

    void release() {
        update();
        if (drop == Drop::Pending)
            drop = Drop::Released;
    }

    void cancel() {
        drop = Drop::Cancelled;
        preview.clear();
    }

    void end() {
        const auto owner = frame.lock();
        const auto result = destination;
        const bool commit = drop == Drop::Released && options.edgeSnap;
        const auto before = pressed == owner ? original : CBox{};
        const bool tiled = pressed == owner && wasTiled;
        *this = {};
        preview.clear();
        if (commit && owner)
            result.apply(owner, before, tiled);
    }
};

static Drag drag;

// Native client moves need the position at button-down. For a Luna caption
// drag we can also sample it immediately after leaving maximized mode.
static void rememberDragStart(const SP<Frame>& frame) {
    drag.pressed = frame;
    if (!isSnapped(frame))
        frame->placement = {};
    drag.wasTiled = frame->placement.tiled || !frame->window()->isFloating();
    drag.original = frame->placement.original.empty() ? frame->window()->layoutTarget()->position() : frame->placement.original;
}

struct TaskArea {
    CBox area;
    CBox controls;
    std::vector<std::pair<double, double>> groups;

    bool overGroup(const Vector2D& point) const {
        return area.containsPoint(point) && std::ranges::any_of(groups, [&](const auto& span) {
            return point.x >= span.first && point.x < span.second;
        });
    }
};

static std::map<std::string, TaskArea> taskAreas;

static void restoreTask(PHLWINDOW window, bool silent = false) {
    if (!validMapped(window) || !window->m_workspace || window->m_workspace->addressableName() != "special:minimized")
        return;
    const auto tags = window->m_ruleApplicator->m_tagKeeper.getTags();
    for (const auto& tag : tags) {
        if (!tag.starts_with("omarchy-minimized-from-"))
            continue;
        const auto id = tag.substr(std::string_view("omarchy-minimized-from-").size());
        if (id.empty() || id.find_first_not_of("0123456789") != std::string::npos)
            continue;
        if (Config::Actions::moveToWorkspace(id, silent, window))
            (void)Config::Actions::tag("-" + tag, window);
        return;
    }
}

static void activateTask(PHLWINDOW window) {
    restoreTask(window, true);
    if (!validMapped(window) || !window->m_workspace || window->m_workspace->addressableName() == "special:minimized")
        return;
    if (!window->isFloating())
        stackArrival(window, window->m_workspace);
    Desktop::focusState()->fullWindowFocus(window, Desktop::FOCUS_REASON_DISPATCH_FOCUSWINDOW);
    Desktop::windowState()->raise(window);
}

static void taskGesture(const SP<Frame>& frame, PHLMONITOR monitor, Action action) {
    const auto workspace = monitor->m_activeWorkspace;
    if (!workspace || action == Action::None)
        return;
    if (action == Action::Expose) {
        expose(monitor);
        return;
    }
    const auto target = frame ? frame->window() : nullptr;
    const auto windows = Desktop::windowState()->windows();
    if (action == Action::CycleBack || action == Action::CycleForward) {
        std::vector<PHLWINDOW> candidates;
        for (const auto& window : windows) {
            if (!validMapped(window) || !window->m_workspace || window->backend().parent())
                continue;
            if (target) {
                if (target->metadata().appID().empty() || window->metadata().appID() != target->metadata().appID())
                    continue;
                if (!eligible(window) && window->m_workspace->addressableName() != "special:minimized")
                    continue;
            } else if (!eligible(window) || window->m_workspace != workspace)
                continue;
            candidates.push_back(window);
        }
        if (candidates.empty())
            return;
        std::ranges::sort(candidates, {}, [](const auto& w) { return w->metadata().stableID(); });
        const auto active = Desktop::focusState()->window();
        auto current = std::ranges::find(candidates, active);
        if (current == candidates.end() && target)
            current = std::ranges::find(candidates, target);
        const auto size = candidates.size();
        const auto offset = action == Action::CycleForward ? 1 : size - 1;
        const auto first = action == Action::CycleForward ? 0 : size - 1;
        const auto index = current == candidates.end() ? first : (current - candidates.begin() + offset) % size;
        activateTask(candidates[index]);
    } else if (target) {
        if (action == Action::Launch) {
            (void)Config::Actions::event(std::format("luna-launch,{},{:x}", monitor->m_name, target));
        } else if (action == Action::Activate || (action == Action::Restore && frame->minimized)) {
            activateTask(target);
        } else {
            if (action == Action::Fullscreen)
                activateTask(target);
            else if (frame->minimized && (isCell(action) || action == Action::Maximize || action == Action::Center))
                restoreTask(target);
            Destination{action, {}, target->m_monitor}.apply(frame);
        }
    } else {
        const auto tag = "omarchy-minimized-from-" + workspace->addressableName();
        for (const auto& window : windows) {
            if (!validMapped(window) || window->backend().parent())
                continue;
            if (action == Action::Minimize && window->m_workspace == workspace)
                minimize(window);
            else if (action == Action::Restore && window->m_ruleApplicator->m_tagKeeper.isTagged(tag))
                restoreTask(window);
            else if (action == Action::Center && window->m_workspace == workspace) {
                if (auto other = frameOf(window); other && isSnapped(other))
                    Destination{Action::Restore, {}, monitor}.apply(other);
            }
        }
    }
}

static bool inputBlocked() {
    return g_pSessionLockManager->isSessionLocked() || g_pSeatManager->m_seatGrab ||
        (PROTO::shortcutsInhibit && PROTO::shortcutsInhibit->isInhibited()) ||
        (PROTO::inputCapture && PROTO::inputCapture->isCaptured());
}

static bool forwarding = false;

// Match Tasks.qml's pointer policy for the duration of one dispatch.
// Restoring a minimized window can also switch workspaces or outputs.
static void withoutPointerWarp(const auto& dispatch) {
    static const CConfigValue<Config::BOOL> noWarps("cursor:no_warps");
    static const CConfigValue<Config::INTEGER> workspaceWarp("cursor:warp_on_change_workspace");
    static const CConfigValue<Config::INTEGER> monitorWarp("cursor:warp_on_monitor_change");
    const Hyprutils::Utils::CScopeGuard restore{[disabled = *noWarps, workspaceMode = *workspaceWarp,
                                                 monitorMode = *monitorWarp, follow = options.movePointer] {
        *noWarps.ptr() = disabled;
        *workspaceWarp.ptr() = workspaceMode;
        *monitorWarp.ptr() = monitorMode;
        options.movePointer = follow;
    }};
    *noWarps.ptr() = true;
    *workspaceWarp.ptr() = 0;
    *monitorWarp.ptr() = 0;
    options.movePointer = false;
    dispatch();
}

struct Gesture : GestureInput {
    WP<Frame> owner;
    PHLMONITORREF monitor;
    PHLWORKSPACEREF workspace;
    int axes = 0;
    std::array<bool, 5> pressedKeys{};
    Vector2D delta;
    Direction directionHint = Neutral;
    double rotation = 0;
    Input::ModifierMask modifiers = Input::HL_MODIFIER_NONE;
    Destination destination;
    SP<CEventLoopTimer> timer;

    void reset() {
        if (timer)
            timer->updateTimeout(std::nullopt);
        source = Source::Idle;
        target = Target::None;
        owner.reset();
        monitor.reset();
        workspace.reset();
        axes = 0;
        pressedKeys = {};
        delta = {};
        directionHint = Neutral;
        rotation = 0;
        destination = {};
        preview.clear();
    }

    void cancel() {
        if (target == Target::None)
            return;
        interrupt();
        if (source == Source::Idle)
            reset();
        else {
            preview.clear();
            timer->updateTimeout(std::nullopt);
        }
    }

    bool begin(Source kind) {
        if (!options.gestures || pointer.grab.active() || g_layoutManager->dragController()->target()
            || inputBlocked() || g_pInputManager->hasHeldButtons())
            return false;
        const auto point = g_pInputManager->getMouseCoordsInternal();
        const auto output = State::monitorState()->query().vec(point).run();
        if (!output)
            return false;
        modifiers = g_pInputManager->getModsFromAllKBs();
        if (const auto layer = panelAt(point, output)) {
            const auto area = taskAreas.find(output->m_name);
            if (layer->m_namespace != "omarchy-bar" || area == taskAreas.end() || !area->second.area.containsPoint(point))
                return false;
            if (!area->second.overGroup(point)) {
                if (!options.emptyBar || (kind == Source::Pinch && options.barIn == Action::None && options.barOut == Action::None))
                    return false;
                target = Target::EmptyBar;
            } else {
                if (!options.taskButtons || (kind == Source::Pinch && options.buttonIn == Action::None && options.buttonOut == Action::None))
                    return false;
                for (const auto& window : Desktop::windowState()->windows()) {
                    const auto frame = frameOf(window);
                    if (!frame)
                        continue;
                    const auto slot = frame->taskButtons.find(output->m_name);
                    if (slot != frame->taskButtons.end() && slot->second.w > 1 && point.x >= slot->second.x
                        && point.x < slot->second.x + slot->second.w) {
                        owner = frame;
                        break;
                    }
                }
                if (!owner)
                    return false;
                target = Target::TaskButton;
            }
        } else {
            if (kind == Source::Pinch && options.inward == Action::None && options.outward == Action::None)
                return false;
            const auto hit = hitTest(point);
            auto frame = hit.edge == ::Layout::CORNER_NONE ? hit.frame : nullptr;
            if (!frame && (modifiers & options.anywhere)) {
                const auto window = Desktop::viewState()->hitTest().windowAt(point, Desktop::View::ALLOW_FLOATING);
                if (eligible(window) && !window->hasPopupAt(point))
                    frame = frameOf(window);
            }
            if (!frame || !eligible(frame->window()))
                return false;
            owner = frame;
            target = Target::Window;
        }
        monitor = output;
        workspace = output->m_activeWorkspace;
        source = kind;
        if (modifiers)
            Keybinds::mgr()->shadowBinds();
        (void)Config::Actions::event("luna-frame,hide");
        return true;
    }

    Destination resolve(Direction dir) const {
        if (dir == Neutral || !monitor)
            return {};
        const auto output = monitor.lock();
        if (onBar()) {
            if (dir >= TopLeft)
                return {};
            return {target == Target::EmptyBar ? options.bar[dir] : options.buttons[dir], {}, output};
        }
        if (modifiers & options.displays) {
            constexpr std::array cardinal{Math::DIRECTION_LEFT, Math::DIRECTION_RIGHT, Math::DIRECTION_UP, Math::DIRECTION_DOWN};
            if (dir >= TopLeft)
                return {};
            const auto next = State::monitorState()->query().relativeTo(output).inDirection(cardinal[dir]).run();
            if (!next || next == output)
                return {};
            return {Action::Center, {}, next};
        }
        if ((modifiers & options.spaces) && !(modifiers & options.thirds) && dir < TopLeft) {
            constexpr std::array actions{Action::Previous, Action::Next, Action::TopHalf, Action::BottomHalf};
            return {actions[dir], {}, output};
        }
        const auto grid = gestureGrid(modifiers);
        if (grid.columns == 3)
            return {gridCells[dir], grid, output};
        return {options.swipes[dir], {}, output};
    }

    void finish(bool commit) {
        const auto frame = owner.lock();
        const auto output = monitor.lock();
        const auto result = destination;
        const bool task = onBar();
        const bool twoFingers = source == Source::Fingers || source == Source::Pinch;
        const auto window = frame ? frame->window() : nullptr;
        const bool valid = target != Target::None && result.action != Action::None && output && output->m_activeWorkspace == workspace &&
            (target == Target::EmptyBar || (task ? validMapped(window) : eligible(window) && window->m_workspace == workspace)) &&
            (source != Source::Keyboard || window == Desktop::focusState()->window());
        reset();
        if (!commit || !valid || inputBlocked())
            return;
        if (!task) {
            result.apply(frame);
            return;
        }
        if (!twoFingers) {
            taskGesture(frame, output, result.action);
            return;
        }

        withoutPointerWarp([&] { taskGesture(frame, output, result.action); });
    }

    void axis(IPointer::SAxisEvent event, Event::SCallbackInfo& info) {
        const bool wheel = event.source == WL_POINTER_AXIS_SOURCE_WHEEL && options.wheel;
        if (forwarding || info.cancelled || (!wheel && event.source != WL_POINTER_AXIS_SOURCE_FINGER))
            return;
        const auto kind = wheel ? Source::Wheel : Source::Fingers;
        if (source == Source::Idle && event.delta != 0)
            begin(kind);
        if (source != kind)
            return;
        info.cancelled = true;
        // libinput emits a separate zero delta for each active axis.
        const int axis = 1 << event.axis;
        if (event.delta == 0) {
            axes &= ~axis;
            if (!axes)
                finish(true);
            return;
        }
        axes |= axis;
        if (target == Target::None)
            return;
        const bool inverted = event.relativeDirection == WL_POINTER_AXIS_RELATIVE_DIRECTION_INVERTED;
        const double value = inverted != options.invert ? -event.delta : event.delta;
        if (event.axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL)
            delta.x += value;
        else
            delta.y += value;
        directionHint = swipe(delta, wheel ? 10 : options.threshold, onBar() || (modifiers & options.displays), directionHint);
        destination = resolve(directionHint);
        preview.show(destination, owner.lock(), !wheel);
        timer->updateTimeout(std::chrono::milliseconds(wheel ? 150 : options.timeout));
    }

    void pinchUpdate(double scale, double angle) {
        if (target == Target::None)
            return;
        rotation += angle;
        const auto input = pinch(scale, rotation, options.pinch, options.turnAngle);
        Action action = Action::None;
        if (input == "contract")
            action = target == Target::EmptyBar ? options.barIn : target == Target::TaskButton ? options.buttonIn : options.inward;
        else if (input == "expand")
            action = target == Target::EmptyBar ? options.barOut : target == Target::TaskButton ? options.buttonOut : options.outward;
        destination = {action, {}, monitor};
        preview.show(destination, owner.lock(), true);
        timer->updateTimeout(std::chrono::milliseconds(options.timeout));
    }

    // Hold two directions together for a corner. Defer the first action
    // until release so that Down + Left never minimizes the window first.
    void shortcut(IKeyboard::SKeyEvent event, Event::SCallbackInfo& info) {
        constexpr std::array<std::array<uint32_t, 5>, 3> keys{{
            {KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_BACKSPACE},
            {KEY_A, KEY_D, KEY_W, KEY_S, KEY_BACKSPACE},
            {KEY_J, KEY_L, KEY_I, KEY_K, KEY_BACKSPACE}}};
        const auto& layout = keys[options.keyboard];
        const auto found = std::ranges::find(layout, event.keycode);
        if (found == layout.end())
            return;
        const auto index = found - layout.begin();
        if (event.state == WL_KEYBOARD_KEY_STATE_RELEASED) {
            if (pressedKeys[index]) {
                info.cancelled = true;
                pressedKeys[index] = false;
                if (std::ranges::none_of(pressedKeys, std::identity{}))
                    finish(true);
            }
            return;
        }
        const auto mods = g_pInputManager->getModsFromAllKBs();
        if (!(mods & Input::HL_MODIFIER_CTRL) || !(mods & Input::HL_MODIFIER_ALT))
            return;
        if (source == Source::Idle) {
            const auto window = Desktop::focusState()->window();
            if (!eligible(window))
                return;
            const auto frame = frameOf(window);
            if (!frame || !window->m_monitor)
                return;
            owner = frame;
            monitor = window->m_monitor;
            workspace = monitor->m_activeWorkspace;
            source = Source::Keyboard;
            target = Target::Window;
            modifiers = mods & ~(Input::HL_MODIFIER_CTRL | Input::HL_MODIFIER_ALT);
            Keybinds::mgr()->shadowBinds();
        }
        if (source != Source::Keyboard)
            return;
        info.cancelled = true;
        consumedKeys.insert(event.keycode);
        pressedKeys[index] = true;
        const bool left = pressedKeys[Left], right = pressedKeys[Right];
        const bool up = pressedKeys[Up], down = pressedKeys[Down];
        const auto grid = gestureGrid(modifiers);
        if (pressedKeys.back() || (left && right) || (up && down))
            destination = {grid.columns == 3 ? Action::Middle : Action::Center, grid, monitor};
        else
            destination = resolve(direction(left, right, up, down));
        preview.show(destination, owner.lock());
        timer->updateTimeout(std::chrono::milliseconds(options.timeout));
    }
};

static Gesture gesture;
static bool defaultBindings = false;

struct HotCorners {
    SP<CEventLoopTimer> timer;
    PHLMONITORREF monitor;
    PHLWORKSPACEREF workspace;
    Direction corner = Neutral;

    void cancel() {
        // Keep the visit latched even after a click or a completed action.
        // Showing the desktop can itself generate another pointer motion.
        if (timer && timer->armed())
            timer->updateTimeout(std::nullopt);
    }

    static bool available(PHLMONITOR output) {
        const auto layer = Touch::focusedLayer();
        return output && output->m_dpmsStatus && output->m_activeWorkspace && !output->m_activeSpecialWorkspace
            && !Fullscreen::controller()->hasFullscreen(output) && !inputBlocked() && !pointer.grab.active()
            && pointer.contacts.empty() && !g_pInputManager->m_lastInputTouch && !g_pInputManager->hasHeldButtons()
            && !g_pInputManager->isConstrained() && g_pInputManager->m_exclusiveKeyboardLSes.empty()
            && !g_layoutManager->dragController()->target()
            && gesture.source == Gesture::Source::Idle && (!layer || layer->m_namespace == "luna-desktop");
    }

    void move(Vector2D point) {
        if (!timer)
            return;
        const auto output = State::monitorState()->query().vec(point).run();
        const auto next = output ? hotCornerAt(output->logicalBox(), point) : Neutral;
        if (next == corner && (next == Neutral || monitor == output))
            return;
        cancel();
        corner = next;
        monitor = output;
        if (corner == Neutral || options.hotCorners[corner - TopLeft] == CornerAction::Off || !available(output))
            return;
        workspace = output->m_activeWorkspace;
        timer->updateTimeout(std::chrono::milliseconds(options.hotCornerDelay));
    }

    void trigger() const {
        const auto output = monitor.lock();
        if (corner == Neutral || !available(output) || output->m_activeWorkspace != workspace ||
            hotCornerAt(output->logicalBox(), g_pInputManager->getMouseCoordsInternal()) != corner)
            return;
        const auto action = options.hotCorners[corner - TopLeft];
        if (action == CornerAction::Expose)
            expose(output);
        else if (action == CornerAction::Start)
            (void)Config::Actions::event("luna-start," + output->m_name);
        else if (action == CornerAction::ShowDesktop || action == CornerAction::RestoreDesktop) {
            withoutPointerWarp([&] {
                taskGesture(nullptr, output, action == CornerAction::ShowDesktop ? Action::Minimize : Action::Restore);
            });
        } else if (action == CornerAction::Previous || action == CornerAction::Next) {
            withoutPointerWarp([&] {
                if (output != Desktop::focusState()->monitor() && !Config::Actions::focusMonitor(output))
                    return;
                (void)Config::Actions::changeWorkspace(action == CornerAction::Previous ? "r-1" : "r+1");
            });
        }
    }

    void stop() {
        if (timer)
            g_pEventLoopManager->removeTimer(timer);
        *this = {};
    }

    void configure() {
        if (std::ranges::all_of(options.hotCorners, [](auto action) { return action == CornerAction::Off; })) {
            stop();
            return;
        }
        if (timer) {
            // Changes must not rearm a corner until the pointer leaves.
            cancel();
            return;
        }
        timer = makeShared<CEventLoopTimer>(std::nullopt, [this](auto, void*) { trigger(); }, nullptr);
        g_pEventLoopManager->addTimer(timer);
    }
};

static HotCorners hotCorners;

// A global close dispatcher also targets the client behind an exclusive
// settings dialog. Only close the window that owns keyboard focus.
static bool closeFocusedWindow() {
    const auto mods = g_pInputManager->getModsFromAllKBs() & ~(Input::HL_MODIFIER_CAPS | Input::HL_MODIFIER_MOD2);
    if (!defaultBindings || mods != Input::HL_MODIFIER_ALT || pointer.grab.button || g_layoutManager->dragController()->target())
        return false;
    const auto focus = Desktop::focusState();
    const auto window = focus->window();
    if (!validMapped(window) || !window->wlSurface() || !focus->surface() ||
        focus->surface() != window->wlSurface()->resource() || g_pSeatManager->m_state.keyboardFocus != focus->surface() ||
        !g_pInputManager->m_exclusiveKeyboardLSes.empty() || !Keybinds::mgr()->currentSubmap().empty() ||
        Keybinds::mgr()->findConflictingBind(XKB_KEY_F4, mods))
        return false;
    return static_cast<bool>(Config::Actions::closeWindow(window));
}

static void keyEvent(IKeyboard::SKeyEvent event, Event::SCallbackInfo& info) {
    if (event.state == WL_KEYBOARD_KEY_STATE_RELEASED && consumedKeys.erase(event.keycode)) {
        if (gesture.source == Gesture::Source::Keyboard)
            gesture.shortcut(event, info);
        info.cancelled = true;
        return;
    }
    if (info.cancelled || inputBlocked())
        return;
    if (event.state == WL_KEYBOARD_KEY_STATE_PRESSED && event.keycode == KEY_F4 &&
        (consumedKeys.contains(KEY_F4) || closeFocusedWindow())) {
        consumedKeys.insert(KEY_F4);
        info.cancelled = true;
        return;
    }
    if (event.state == WL_KEYBOARD_KEY_STATE_PRESSED && event.keycode == KEY_ESC) {
        if (gesture.target != Gesture::Target::None) {
            gesture.cancel();
            info.cancelled = true;
        } else if (drag.frame) {
            drag.cancel();
            info.cancelled = true;
        }
        if (info.cancelled)
            consumedKeys.insert(KEY_ESC);
    }
    if (!options.gestures || !options.hotkeys || pointer.grab.button || g_layoutManager->dragController()->target()
        || g_pSeatManager->m_seatGrab)
        return;
    gesture.shortcut(event, info);
}

static std::vector<CHyprSignalListener> listeners;

static void start() {
    auto& events = Event::bus()->m_events;
    auto& controller = g_layoutManager->dragController()->m_events;
    listeners.push_back(controller.motion.listen([] { drag.update(); }));
    listeners.push_back(controller.ended.listen([] { drag.end(); }));
    listeners.push_back(events.input.keyboard.focus.listen([](auto) { gesture.cancel(); }));
    listeners.push_back(events.workspace.active.listen([](auto) {
        if (gesture.monitor && gesture.monitor->m_activeWorkspace != gesture.workspace)
            gesture.cancel();
        if (hotCorners.monitor && hotCorners.monitor->m_activeWorkspace != hotCorners.workspace)
            hotCorners.cancel();
    }));
    listeners.push_back(events.render.stage.listen([](const auto& event) { preview.render(event); }));
    listeners.push_back(events.input.mouse.move.listen([](Vector2D point, Event::SCallbackInfo& info) {
        if (!info.cancelled)
            hotCorners.move(point);
        if (preview.icon != Action::None)
            preview.indicate(preview.icon, point);
    }));
    auto interrupt = [](const auto&, auto&) { hotCorners.cancel(); };
    listeners.push_back(events.input.mouse.button.listen(interrupt));
    listeners.push_back(events.input.mouse.axis.listen(interrupt));
    listeners.push_back(events.input.keyboard.key.listen(interrupt));
    listeners.push_back(events.input.touch.down.listen(interrupt));
    listeners.push_back(events.gesture.swipe.begin.listen(interrupt));
    listeners.push_back(events.gesture.pinch.begin.listen([](auto event, auto& info) {
        hotCorners.cancel();
        if (!forwarding && !info.cancelled && event.fingers == 2) {
            if (gesture.source != Gesture::Source::Idle)
                gesture.reset();
            if (gesture.begin(Gesture::Source::Pinch))
                info.cancelled = true;
        }
    }));
    listeners.push_back(events.gesture.pinch.update.listen([](auto event, auto& info) {
        if (gesture.source == Gesture::Source::Pinch) {
            info.cancelled = true;
            gesture.pinchUpdate(event.scale, event.rotation);
        }
    }));
    listeners.push_back(events.gesture.pinch.end.listen([](auto event, auto& info) {
        if (gesture.source == Gesture::Source::Pinch) {
            const bool commit = !event.cancelled && !info.cancelled;
            info.cancelled = true;
            gesture.finish(commit);
        }
    }));
    auto cancelInteractions = [] {
        hotCorners.cancel();
        gesture.cancel();
        if (drag.frame)
            drag.cancel();
        pointer.clearTouches();
    };
    listeners.push_back(g_pSessionLockManager->m_events.lock.listen(cancelInteractions));
    listeners.push_back(events.monitor.layoutChanged.listen(cancelInteractions));
    gesture.timer = makeShared<CEventLoopTimer>(std::nullopt, [](auto, void*) {
        if (gesture.source == Gesture::Source::Wheel)
            gesture.finish(true);
        else
            gesture.cancel();
    }, nullptr);
    g_pEventLoopManager->addTimer(gesture.timer);
}

static int configure(lua_State* lua) {
    if (lua_istable(lua, 1)) {
        defaultBindings = lua_toboolean(lua, 2);
        options = {};
        options.load(lua);
        hotCorners.configure();
        gesture.cancel();
        if (drag.frame && options.edgeSnap)
            drag.update();
        else if (drag.frame)
            drag.cancel();
    }
    return 0;
}

static void stop() {
    listeners.clear();
    hotCorners.stop();
    gesture.reset();
    if (gesture.timer) {
        g_pEventLoopManager->removeTimer(gesture.timer);
        gesture.timer.reset();
    }
    taskAreas.clear();
    defaultBindings = false;
    consumedKeys.clear();
    drag = {};
}

} // namespace Luna::Snap
