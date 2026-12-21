#pragma once

namespace Luna {

struct Hit {
    SP<Frame> frame;
    Part part = Part::None;
    ::Layout::eRectCorner edge = ::Layout::CORNER_NONE;

    bool snapButton() const {
        return (part == Part::Maximize || part == Part::Restore) && frame && Snap::eligible(frame->window())
            && frame->enabled(Part::Maximize);
    }
};

static Hit hitTest(Vector2D point) {
    if (g_pSessionLockManager->isSessionLocked() || g_pSeatManager->m_seatGrab)
        return {};
    const auto query = Desktop::viewState()->hitTest();
    const auto window = query.windowAt(point, Desktop::View::ALLOW_FLOATING | Desktop::View::INPUT_EXTENTS | Desktop::View::RESERVED_EXTENTS);
    if (!validMapped(window))
        return {};
    const auto frame = frameOf(window);
    if (!frame || frame->mode == Frame::Mode::Hidden)
        return {};
    const auto box = frame->bounds(window->presentation().renderPresentation());
    const auto local = point - box.pos();
    const bool maximized = frame->mode == Frame::Mode::Maximized;
    const bool side = local.x < border || local.x >= box.w - border;
    const bool bottom = local.y >= box.h - border;
    if (local.y >= caption && !side && !bottom)
        return {};
    // Hyprland extends the frontmost window's resize area across the
    // divider. Honor that grab, with the same single axis on either side.
    const bool divider = Snap::options.resizeAdjacent && Snap::isSnapped(frame);
    if ((!divider && !box.containsPoint(point)) || window->hasPopupAt(point))
        return {};
    const auto monitor = State::monitorState()->query().vec(point).run();
    if (!monitor || panelAt(point, monitor))
        return {};
    static const auto resize = CConfigValue<Config::INTEGER>("general:resize_on_border");
    if (!maximized && window->isFloating() && *resize && frame->enabled(Part::Maximize)) {
        if (local.y < border) {
            if (local.x < 12)
                return {frame, Part::None, ::Layout::CORNER_TOPLEFT};
            if (local.x >= box.w - 12)
                return {frame, Part::None, ::Layout::CORNER_TOPRIGHT};
            return {frame, Part::None, ::Layout::CORNER_TOP};
        }
        if (bottom) {
            if (local.x < 12)
                return {frame, Part::None, ::Layout::CORNER_BOTTOMLEFT};
            if (local.x >= box.w - 12)
                return {frame, Part::None, ::Layout::CORNER_BOTTOMRIGHT};
            return {frame, Part::None, ::Layout::CORNER_BOTTOM};
        }
        if (local.x < border)
            return {frame, Part::None, ::Layout::CORNER_LEFT};
        if (local.x >= box.w - border)
            return {frame, Part::None, ::Layout::CORNER_RIGHT};
    }
    if (local.y >= caption || !box.containsPoint(point))
        return {};
    return {frame, Layout(box.w, maximized).hit(local, maximized)};
}

// A press belongs to its originating button until release, even if the
// frame disappears. A menu drag instead owns a geometry rollback point.
struct FrameGrab {
    enum class Phase { Idle, Pressed, Dragging, MenuDrag };
    enum class Finish { Commit, Cancel };
    Phase phase = Phase::Idle;
    WP<Frame> owner;
    uint32_t button = 0;
    ::Layout::eRectCorner edge = ::Layout::CORNER_NONE;
    CBox original;
    bool wasTiled = false;
    bool linked = false;

    bool active() const { return phase != Phase::Idle; }
    bool dragging() const { return phase == Phase::Dragging || phase == Phase::MenuDrag; }
    bool fromMenu() const { return phase == Phase::MenuDrag; }

    bool acquireDrag(PHLWINDOW window, ::Layout::eRectCorner corner) {
        edge = corner;
        if (edge == ::Layout::CORNER_NONE)
            g_layoutManager->beginDragTarget(window->layoutTarget(), MBIND_MOVE);
        else
            g_layoutManager->beginDragTarget(window->layoutTarget(), MBIND_RESIZE, edge);
        return g_layoutManager->dragController()->target() == window->layoutTarget();
    }

    void beginDrag(PHLWINDOW window, ::Layout::eRectCorner corner = ::Layout::CORNER_NONE) {
        if (acquireDrag(window, corner))
            phase = Phase::Dragging;
    }

    void beginMenuDrag(const SP<Frame>& frame, bool resize) {
        const auto window = frame->window();
        (void)Config::Actions::focus(window);
        const bool tiled = !window->isFloating();
        if (tiled)
            g_layoutManager->changeFloatingMode(window->layoutTarget());
        if (!window->isFloating())
            return;
        owner = frame;
        original = window->layoutTarget()->position();
        wasTiled = tiled;
        const bool snapped = Snap::isSnapped(frame);
        linked = resize && snapped;
        if (!snapped)
            frame->placement = {};
        if (acquireDrag(window, resize ? Snap::sizeCorner(frame) : ::Layout::CORNER_NONE)) {
            phase = Phase::MenuDrag;
            return;
        }
        *this = {};
        if (tiled && window->isFloating())
            g_layoutManager->changeFloatingMode(window->layoutTarget());
    }

    void windowClosed(PHLWINDOW window) {
        const auto frame = owner.lock();
        if (!fromMenu() || !frame || frame->window() != window)
            return;
        *this = {};
        g_layoutManager->endDragTarget();
    }

    void finishDrag(const SP<Frame>& frame, Finish finish) const {
        const auto window = frame->window();
        if (!window->isFloating() || !window->layoutTarget() || Fullscreen::controller()->isFullscreen(window))
            return;
        if (finish == Finish::Cancel && fromMenu()) {
            g_layoutManager->setTargetGeom(original, window->layoutTarget());
            if (linked)
                Snap::resizeAdjacent(frame, edge);
            if (wasTiled)
                g_layoutManager->changeFloatingMode(window->layoutTarget());
            return;
        }
        if (const auto monitor = window->m_monitor.lock()) {
            const auto work = monitor->logicalBoxMinusReserved();
            const auto decoration = Snap::margins(frame);
            const auto outer = Snap::outerBox(window->layoutTarget()->position(), decoration);
            const auto accessible = Snap::keepCaptionAccessible(outer, work, caption);
            if (accessible != outer)
                g_layoutManager->setTargetGeom(Snap::clientBox(accessible, decoration), window->layoutTarget());
        }
    }
};

struct PointerState {
    using Finish = FrameGrab::Finish;
    FrameGrab grab;
    WP<Frame> hovered, lastClick;
    Part lastPart = Part::None;
    uint32_t lastTime = 0;
    Vector2D start;
    uint32_t menuButton = 0;
    std::optional<int32_t> touch;
    std::set<int32_t> contacts;
    bool frameSequence = false;
    uint32_t touchStart = 0;
    bool lastTouch = false, doubleTap = false;
    CBox touchOutput;
    Vector2D touchPoint;
    CHyprSignalListener cancelTouch, deviceRemoved;
    std::string cursor;

    void setHover(const Hit& hit) {
        auto previous = hovered.lock();
        const auto oldPart = previous ? previous->hover : Part::None;
        if (!grab.button && !touch && (hit.part != oldPart || previous != hit.frame)) {
            if (hit.snapButton() && g_pInputManager->m_exclusiveKeyboardLSes.empty() && !g_pInputManager->hasHeldButtons()
                && !g_layoutManager->dragController()->target()) {
                showPopup(hit.frame, "snapHover", g_pInputManager->getMouseCoordsInternal());
            } else if (hit.part >= Part::Close) {
                constexpr std::array labels{"close", "maximize", "restore", "minimize"};
                const auto index = static_cast<int>(hit.part) - static_cast<int>(Part::Close);
                showPopup(hit.frame, labels[index], g_pInputManager->getMouseCoordsInternal());
            } else if (oldPart >= Part::Close)
                (void)Config::Actions::event("luna-frame,leave");
        }
        if (previous && previous != hit.frame) {
            previous->hover = Part::None;
            previous->damageEntire();
        }
        hovered = hit.frame;
        if (hit.frame && hit.frame->hover != hit.part) {
            hit.frame->hover = hit.part;
            hit.frame->damageEntire();
        }
        std::string shape;
        switch (hit.edge) {
            case ::Layout::CORNER_TOPLEFT: shape = "top_left_corner"; break;
            case ::Layout::CORNER_TOPRIGHT: shape = "top_right_corner"; break;
            case ::Layout::CORNER_TOP: shape = "top_side"; break;
            case ::Layout::CORNER_BOTTOMLEFT: shape = "bottom_left_corner"; break;
            case ::Layout::CORNER_BOTTOMRIGHT: shape = "bottom_right_corner"; break;
            case ::Layout::CORNER_BOTTOM: shape = "bottom_side"; break;
            case ::Layout::CORNER_LEFT: shape = "left_side"; break;
            case ::Layout::CORNER_RIGHT: shape = "right_side"; break;
            default: break;
        }
        if (cursor == shape)
            return;
        cursor = shape;
        if (shape.empty())
            Pointer::Cursor::overrideController->unsetOverride(Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
        else
            Pointer::Cursor::overrideController->setOverride(shape, Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
    }

    void move(Vector2D point) {
        if (grab.dragging())
            return;
        auto frame = grab.owner.lock();
        if (!frame) {
            setHover(hitTest(point));
            return;
        }
        if (grab.button != BTN_LEFT || frame->pressed != Part::Caption) {
            auto hit = hitTest(point);
            setHover(hit.frame == frame && hit.part == frame->pressed ? hit : Hit{});
            return;
        }
        auto window = frame->window();
        if (!validMapped(window) || point.distance(start) < (touch ? 8 : 3))
            return;
        lastClick.reset();
        if (!window->isFloating() && !Snap::options.edgeSnap)
            return;
        const bool maximized = frame->mode == Frame::Mode::Maximized;
        const auto bar = frame->bounds(window->presentation().renderPresentation());
        if (maximized)
            Fullscreen::controller()->setFullscreenMode(window, Fullscreen::FSMODE_NONE);
        Snap::rememberDragStart(frame);
        const bool unsnap = Snap::options.dragRestore && Snap::isSnapped(frame);
        if (window->isFloating() && (maximized || unsnap)) {
            auto box = unsnap ? frame->placement.original : window->layoutTarget()->position();
            box.x = point.x - (box.w + 2 * border) * (start.x - bar.x) / bar.w + border;
            box.y = point.y + caption - (start.y - bar.y);
            g_layoutManager->setTargetGeom(box, window->layoutTarget());
            window->layoutTarget()->warpPositionSize();
        } else if (window->isFloating()) {
            // Hyprland starts tracking at the current cursor position. Apply
            // the motion that crossed our drag threshold before handing over.
            g_layoutManager->moveTarget(point - start, window->layoutTarget());
        }
        frame->placement = {};
        grab.beginDrag(window);
    }

    void down(const Hit& hit, Vector2D point, IPointer::SButtonEvent event) {
        auto frame = hit.frame;
        auto window = frame->window();
        const bool twice = lastTouch == touch.has_value() && lastClick == frame && lastPart == hit.part
            && event.timeMs - lastTime <= 400 && start.distance(point) <= (touch ? 10 : 4);
        lastTouch = touch.has_value();
        doubleTap = twice && lastTouch;
        lastClick.reset();
        grab = {FrameGrab::Phase::Pressed, frame, event.button};
        start = point;
        if (hit.part >= Part::Close)
            (void)Config::Actions::event("luna-frame,hide");
        if (Desktop::focusState()->window() != window || Desktop::focusState()->surface() != window->wlSurface()->resource())
            Desktop::focusState()->fullWindowFocus(window, Desktop::FOCUS_REASON_CLICK);
        Desktop::windowState()->raise(window);
        setHover(hit);
        frame->pressed = hit.part;
        frame->damageEntire();
        if (grab.button != BTN_LEFT)
            return;
        if (hit.edge != ::Layout::CORNER_NONE) {
            grab.beginDrag(window, hit.edge);
        } else if (hit.part == Part::Caption || hit.part == Part::Icon) {
            if (twice) {
                if (doubleTap)
                    return;
                frame->pressed = Part::None;
                activate(frame, hit.part == Part::Icon ? Part::Close : Part::Maximize);
            } else {
                lastClick = frame;
                lastTime = event.timeMs;
                lastPart = hit.part;
            }
        }
    }

    void release(Vector2D point, Finish finish = Finish::Commit) {
        // Ending the compositor drag can synchronously apply a snap and
        // dispatch more window events. Retire the grab before that happens.
        const auto completed = std::exchange(grab, {});
        const auto frame = completed.owner.lock();
        // A cancelled touch may outlive the mapping of its frame.
        if (finish == Finish::Cancel && frame)
            frame->pressed = Part::None;
        if (completed.dragging())
            g_layoutManager->endDragTarget();
        const auto hit = hitTest(point);
        setHover(hit);
        if (!frame || !validMapped(frame->window()))
            return;
        const auto part = std::exchange(frame->pressed, Part::None);
        frame->damageEntire();
        if (completed.dragging()) {
            completed.finishDrag(frame, finish);
            return;
        }
        if (finish == Finish::Cancel || hovered != frame || frame->hover != part || part == Part::None)
            return;
        if (completed.button == BTN_RIGHT)
            showPopup(frame, hit.snapButton() ? "snap" : "menu", point);
        else if (doubleTap && (part == Part::Caption || part == Part::Icon))
            activate(frame, part == Part::Icon ? Part::Close : Part::Maximize);
        else if (completed.button == BTN_MIDDLE)
            Snap::middleClick(frame).apply(frame);
        else if (part == Part::Icon)
            showPopup(frame, "icon", point);
        else
            activate(frame, part);
    }

    void key(IKeyboard::SKeyEvent event, Event::SCallbackInfo& info) {
        if (info.cancelled || g_pSessionLockManager->isSessionLocked())
            return;
        if (event.state == WL_KEYBOARD_KEY_STATE_PRESSED && event.keycode == KEY_ESC &&
            g_pInputManager->m_exclusiveKeyboardLSes.empty() &&
            std::ranges::any_of(Desktop::viewState()->layers(), [](const auto& layer) {
                return validMapped(layer) && layer->m_namespace == "luna-window-menu" &&
                    layer->m_keyboardInteractivity == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE;
            })) {
            // A hover picker leaves keyboard focus with the client.
            (void)Config::Actions::event("luna-frame,hide");
            Snap::consumedKeys.insert(KEY_ESC);
            info.cancelled = true;
            return;
        }
        if (!grab.fromMenu())
            return;
        const auto frame = grab.owner.lock();
        if (!frame || !validMapped(frame->window()))
            return;
        const auto target = frame->window()->layoutTarget();
        const auto& drag = g_layoutManager->dragController();
        if (!target || drag->target() != target) {
            grab = {};
            return;
        }
        Vector2D delta{};
        const auto step = (g_pInputManager->getModsFromAllKBs() & Input::HL_MODIFIER_SHIFT) ? 1 : 8;
        switch (event.keycode) {
            case KEY_LEFTSHIFT:
            case KEY_RIGHTSHIFT: return;
            case KEY_LEFT: delta.x = -step; break;
            case KEY_RIGHT: delta.x = step; break;
            case KEY_UP: delta.y = -step; break;
            case KEY_DOWN: delta.y = step; break;
            case KEY_ENTER:
            case KEY_KPENTER:
            case KEY_ESC: break;
            default:
                release(g_pInputManager->getMouseCoordsInternal());
                return;
        }
        // Consume both halves of an arrow key so releasing it won't end
        // the compositor drag before the next step.
        info.cancelled = true;
        if (event.state != WL_KEYBOARD_KEY_STATE_PRESSED)
            return;
        Snap::consumedKeys.insert(event.keycode);
        if (delta.x || delta.y) {
            auto box = target->position();
            if (drag->mode() == MBIND_MOVE)
                box.translate(delta);
            else {
                const bool left = ::Layout::edgeLeft(grab.edge), top = ::Layout::edgeTop(grab.edge);
                const auto size = Snap::constrain(frame->window(), box.size() + Vector2D{left ? -delta.x : delta.x, top ? -delta.y : delta.y});
                if (left) box.x += box.w - size.x;
                if (top) box.y += box.h - size.y;
                box = CBox{box.pos(), size};
            }
            g_layoutManager->setTargetGeom(box, target);
            if (grab.linked)
                Snap::resizeAdjacent(frame, grab.edge);
            drag->updateDragWindow();
            return;
        }
        release(g_pInputManager->getMouseCoordsInternal(), event.keycode == KEY_ESC ? Finish::Cancel : Finish::Commit);
    }

    void button(IPointer::SButtonEvent event, Event::SCallbackInfo& info) {
        if (touch || (event.button != BTN_LEFT && event.button != BTN_RIGHT && event.button != BTN_MIDDLE))
            return;
        const auto point = g_pInputManager->getMouseCoordsInternal();
        if (event.state == WL_POINTER_BUTTON_STATE_RELEASED) {
            if (menuButton == event.button) {
                menuButton = 0;
                info.cancelled = true;
                return;
            }
            if (grab.button == event.button) {
                info.cancelled = true;
                release(point);
            }
            return;
        }
        if (info.cancelled || grab.button || g_pSessionLockManager->isSessionLocked())
            return;
        if (event.button == BTN_MIDDLE && (!Snap::options.gestures || grab.fromMenu()))
            return;
        if (grab.fromMenu()) {
            // Move and Size from the window menu finish on the next click.
            info.cancelled = true;
            menuButton = event.button;
            release(point);
            return;
        }
        const auto hit = hitTest(point);
        if (!hit.frame || (event.button == BTN_RIGHT && hit.part != Part::Caption && hit.part != Part::Icon && !hit.snapButton())
            || (event.button == BTN_MIDDLE && (hit.part != Part::Caption || Snap::middleClick(hit.frame).action == Snap::Action::None)))
            return;
        info.cancelled = true;
        down(hit, point, event);
    }

    void touchDown(ITouch::SDownEvent event, Event::SCallbackInfo& info) {
        if (!event.device || info.cancelled)
            return;
        if (!contacts.empty()) {
            // The first contact determines who receives the whole sequence.
            // A pinch inside a client can cross onto the Close button.
            contacts.insert(event.touchID);
            if (!frameSequence)
                return;
            info.cancelled = true;
            if (touch)
                finishTouch(Finish::Cancel);
            return;
        }
        if (grab.button || g_pSessionLockManager->isSessionLocked())
            return;
        auto monitor = State::monitorState()->query().name(event.device->m_boundOutput).run();
        if (!monitor)
            monitor = Desktop::focusState()->monitor();
        if (!monitor)
            return;
        touchOutput = {monitor->m_position, monitor->m_size};
        touchPoint = touchPosition(event.pos);
        const auto hit = grab.fromMenu() ? Hit{} : hitTest(touchPoint);
        contacts.insert(event.touchID);
        frameSequence = grab.fromMenu() || hit.frame;
        cancelTouch = event.device->m_touchEvents.cancel.listen([this](ITouch::SCancelEvent e) {
            endContact(e.touchID, e.timeMs, true);
        });
        deviceRemoved = event.device->m_events.destroy.listen([this] { clearTouches(); });
        if (!frameSequence)
            return;
        info.cancelled = true;
        touch = event.touchID;
        touchStart = event.timeMs;
        if (grab.fromMenu()) {
            // Move and Size can be entered from a touch menu. Rebase the
            // grab at this contact instead of jumping to the last mouse position.
            Pointer::mgr()->warpTo(touchPoint);
            g_layoutManager->dragController()->updateDragWindow();
            return;
        }
        // Hyprland's native drag uses the logical pointer as its origin.
        if (hit.edge != ::Layout::CORNER_NONE)
            Pointer::mgr()->warpTo(touchPoint);
        down(hit, touchPoint, {.timeMs = event.timeMs, .button = BTN_LEFT});
    }

    Vector2D touchPosition(Vector2D pos) const {
        return touchOutput.pos() + (pos * touchOutput.size()).clamp({}, touchOutput.size() - Vector2D{.01, .01});
    }

    void touchMove(ITouch::SMotionEvent event, Event::SCallbackInfo& info) {
        if (!frameSequence || !contacts.contains(event.touchID))
            return;
        info.cancelled = true;
        if (touch != event.touchID)
            return;
        touchPoint = touchPosition(event.pos);
        const auto frame = grab.owner.lock();
        if (!grab.dragging() && frame && frame->pressed == Part::Caption && touchPoint.distance(start) < 8)
            return;
        if (grab.dragging() || (frame && frame->pressed == Part::Caption))
            Pointer::mgr()->warpTo(touchPoint);
        if (grab.dragging())
            g_layoutManager->moveMouse(touchPoint);
        else
            move(touchPoint);
    }

    void disconnectTouch() {
        if (contacts.empty()) {
            frameSequence = false;
            cancelTouch.reset();
            deviceRemoved.reset();
        }
    }

    void clearTouches() {
        contacts.clear();
        if (touch)
            finishTouch(Finish::Cancel);
        disconnectTouch();
    }

    bool endContact(int32_t id, uint32_t time, bool cancelled) {
        if (!contacts.erase(id))
            return false;
        if (touch != id) {
            const bool consumed = frameSequence;
            disconnectTouch();
            return consumed;
        }
        const auto frame = grab.owner.lock();
        if (!cancelled && frame && !grab.dragging() && (frame->pressed == Part::Caption || Hit{frame, frame->pressed}.snapButton()) &&
            time - touchStart >= static_cast<uint32_t>(Snap::options.holdTime)) {
            lastClick.reset();
            grab.button = BTN_RIGHT;
        }
        finishTouch(cancelled ? Finish::Cancel : Finish::Commit);
        return true;
    }

    void finishTouch(Finish finish) {
        if (finish == Finish::Cancel)
            lastClick.reset();
        release(touchPoint, finish);
        setHover({});
        touch.reset();
        disconnectTouch();
    }
};

static PointerState pointer;

} // namespace Luna
