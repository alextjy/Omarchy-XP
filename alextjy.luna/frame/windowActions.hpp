#pragma once

namespace Luna::Snap {

enum class CornerAction { Off, Start, Expose, ShowDesktop, RestoreDesktop, Previous, Next };

struct Options {
    bool edgeSnap = true, dragRestore = true, resizeAdjacent = true;
    bool focusAfterSnap = false, movePointer = false;
    bool preview = true, gestures = true, invert = false, wheel = false;
    bool taskButtons = true, emptyBar = true, hotkeys = false;
    int distance = 8, corner = 48, gap = 0, thickness = 4, opacity = 72;
    int threshold = 36, pinch = 30, timeout = 800;
    int holdTime = 350, turnAngle = 25;
    int grid = 0, keyboard = 0, outline = 0;
    Input::ModifierMask anywhere = Input::HL_MODIFIER_META;
    Input::ModifierMask displays = Input::HL_MODIFIER_ALT;
    Input::ModifierMask spaces = Input::HL_MODIFIER_CTRL;
    Input::ModifierMask thirds = Input::HL_MODIFIER_SHIFT;
    std::array<Action, 8> edges = defaultEdges;
    std::array<CornerAction, 4> hotCorners{};
    int hotCornerDelay = 350;
    std::array<Action, 8> swipes = {Action::LeftHalf, Action::RightHalf, Action::Maximize, Action::Minimize,
                                   Action::TopLeft, Action::TopRight, Action::BottomLeft, Action::BottomRight};
    Action inward = Action::Close, outward = Action::Fullscreen, middle = Action::Center;
    std::array<Action, 4> buttons = {Action::CycleBack, Action::CycleForward, Action::Activate, Action::Minimize};
    std::array<Action, 4> bar = {Action::CycleBack, Action::CycleForward, Action::Restore, Action::Minimize};
    Action buttonIn = Action::CloseApp, buttonOut = Action::Launch;
    Action barIn = Action::Center, barOut = Action::None;

    void load(lua_State* lua) {
        auto flag = [&](const char* key, bool& value) {
            if (lua_getfield(lua, 1, key) == LUA_TBOOLEAN)
                value = lua_toboolean(lua, -1);
            lua_pop(lua, 1);
        };
        auto number = [&](const char* key, int& value, int low, int high, int table = 1) {
            lua_getfield(lua, table, key);
            if (lua_isinteger(lua, -1))
                value = std::clamp<lua_Integer>(lua_tointeger(lua, -1), low, high);
            lua_pop(lua, 1);
        };
        auto choice = [&](const std::string& key, const auto& names, auto& value, int table = 1) {
            if (lua_getfield(lua, table, key.c_str()) == LUA_TSTRING) {
                const auto found = std::ranges::find(names, std::string_view(lua_tostring(lua, -1)));
                if (found != names.end())
                    value = static_cast<std::remove_reference_t<decltype(value)>>(found - names.begin());
            }
            lua_pop(lua, 1);
        };
        auto modifier = [&](const char* key, Input::ModifierMask& value) {
            constexpr std::array names{"disabled", "Ctrl", "Alt", "Shift", "Super"};
            constexpr std::array masks{Input::HL_MODIFIER_NONE, Input::HL_MODIFIER_CTRL, Input::HL_MODIFIER_ALT,
                                       Input::HL_MODIFIER_SHIFT, Input::HL_MODIFIER_META};
            int index = -1;
            choice(key, names, index);
            if (index >= 0)
                value = masks[index];
        };
        flag("edgeSnap", edgeSnap);
        flag("dragRestore", dragRestore);
        flag("resizeAdjacent", resizeAdjacent);
        flag("focusAfterSnap", focusAfterSnap);
        flag("movePointer", movePointer);
        flag("preview", preview);
        flag("gestures", gestures);
        flag("invert", invert);
        flag("wheel", wheel);
        flag("taskButtons", taskButtons);
        flag("emptyBar", emptyBar);
        flag("hotkeys", hotkeys);
        bool unsnapAll = true;
        flag("unsnapAll", unsnapAll);
        if (!unsnapAll)
            barIn = Action::None;
        number("distance", distance, 1, 40);
        number("corner", corner, 8, 160);
        number("gap", gap, 0, 32);
        number("thickness", thickness, 1, 12);
        number("opacity", opacity, 10, 100);
        number("threshold", threshold, 10, 120);
        number("pinch", pinch, 10, 60);
        number("timeout", timeout, 300, 2000);
        number("holdTime", holdTime, 150, 1500);
        number("turnAngle", turnAngle, 5, 90);
        choice("grid", std::array{"2x2", "3x2", "3x3"}, grid);
        choice("keyboard", std::array{"arrows", "WASD", "IJKL"}, keyboard);
        choice("outline", std::array{"blue", "green", "gold", "white"}, outline);
        modifier("anywhere", anywhere);
        modifier("displays", displays);
        modifier("spaces", spaces);
        modifier("thirds", thirds);
        for (size_t i = 0; i < directions.size(); ++i) {
            choice(std::string("edge") + directions[i], actionNames, edges[i]);
            if (edges[i] > Action::Maximize)
                edges[i] = defaultEdges[i];
            choice(std::string("swipe") + directions[i], actionNames, swipes[i]);
        }
        choice("pinchIn", actionNames, inward);
        choice("pinchOut", actionNames, outward);
        choice("middleClick", actionNames, middle);
        for (size_t i = 0; i < buttons.size(); ++i) {
            choice(std::string("button") + directions[i], actionNames, buttons[i]);
            choice(std::string("bar") + directions[i], actionNames, bar[i]);
        }
        choice("buttonIn", actionNames, buttonIn);
        choice("buttonOut", actionNames, buttonOut);
        choice("barIn", actionNames, barIn);
        choice("barOut", actionNames, barOut);
        if (lua_istable(lua, 3)) {
            constexpr std::array actions{"disabled", "openStart", "expose", "showDesktop", "restoreDesktop", "switchPrev", "switchNext"};
            number("delay", hotCornerDelay, 150, 1500, 3);
            for (size_t i = 0; i < hotCorners.size(); ++i)
                choice(std::string("edge") + directions[TopLeft + i], actions, hotCorners[i], 3);
        }
    }
};

static Options options;

static bool eligible(PHLWINDOW window) {
    return validMapped(window) && window->m_workspace && !window->onSpecialWorkspace() && !window->isHidden()
        && !window->backend().traits().overrideRedirect && window->layoutTarget() && window->layoutTarget()->space()
        && !(window->m_state & Desktop::View::WINDOW_STATE_PINNED)
        && !window->m_ruleApplicator->m_tagKeeper.isTagged("pip");
}

static bool isSnapped(const SP<Frame>& frame) {
    const auto window = frame->window();
    return !frame->placement.original.empty() && validMapped(window) && window->isFloating() && window->layoutTarget() && !Fullscreen::controller()->isFullscreen(window)
        && frame->placement.snapped == window->layoutTarget()->position();
}

// Floating target positions describe the client. The grid includes the
// non-client area, even before a tiled or maximized window becomes floating.
static SBoxExtents margins(const SP<Frame>& frame) {
    if (frame->currentMode(true) == Frame::Mode::Hidden)
        return {};
    return {{border, caption}, {border, border}};
}

static CBox clientBox(const CBox& outer, SBoxExtents decoration) {
    return {outer.pos() + decoration.topLeft, outer.size() - decoration.topLeft - decoration.bottomRight};
}

static CBox outerBox(const CBox& client, SBoxExtents decoration) {
    return {client.pos() - decoration.topLeft, client.size() + decoration.topLeft + decoration.bottomRight};
}

static Vector2D constrain(PHLWINDOW window, Vector2D size) {
    const auto low = window->minSize().value_or(Vector2D{}).getComponentMax({MIN_WINDOW_SIZE, MIN_WINDOW_SIZE});
    const auto high = window->maxSize().value_or(Math::VECTOR2D_MAX).getComponentMax(low);
    return size.clamp(low, high);
}

static void afterSnap(const SP<Frame>& frame) {
    const auto window = frame->window();
    if (options.focusAfterSnap && Desktop::focusState()->window() != window)
        Desktop::focusState()->fullWindowFocus(window, Desktop::FOCUS_REASON_CLICK);
    if (options.movePointer) {
        const auto client = window->geometricBox(Desktop::View::IGeometric::GEOMETRIC_GOAL);
        const auto point = frame->currentMode() == Frame::Mode::Hidden ? client.middle() : Vector2D{client.middle().x, client.y - caption / 2};
        Pointer::mgr()->warpTo(point);
        g_pInputManager->simulateMouseMovement();
    }
}

static void expose(PHLMONITOR monitor) {
    if (monitor)
        (void)Config::Actions::event("luna-expose,open," + monitor->m_name);
}

struct Destination {
    Action action = Action::None;
    Grid grid;
    PHLMONITORREF monitor;

    CBox bounds(const SP<Frame>& frame) const {
        const auto output = monitor.lock();
        if (!output || !frame || !eligible(frame->window()))
            return {};
        const auto window = frame->window();
        const auto work = output->logicalBoxMinusReserved().round();
        if (action == Action::Maximize)
            return work;
        if (action == Action::Fullscreen)
            return output->logicalBox();
        const auto decoration = margins(frame);
        if (action == Action::Center || action == Action::Restore) {
            // The layout decides the new bounds when a window returns to
            // tiling. Its former rectangle may now belong to another tile.
            if (action == Action::Restore && (!isSnapped(frame) || frame->placement.tiled))
                return {};
            const auto original = isSnapped(frame) ? frame->placement.original : window->layoutTarget()->position();
            const auto size = constrain(window, original.size());
            return fitToWorkArea(outerBox({original.pos(), size}, decoration), work, action == Action::Center);
        }
        if (!isCell(action) || !frame->enabled(Part::Maximize))
            return {};
        auto box = cell(work, action, grid, options.gap);
        auto client = clientBox(box, decoration);
        if (client.w <= 0 || client.h <= 0)
            return {};
        const auto adjusted = constrain(window, client.size()) - client.size();
        // Hold the near screen edge when a client imposes a size limit.
        if (action == Action::RightHalf || action == Action::TopRight || action == Action::BottomRight)
            box.x -= adjusted.x;
        if (action == Action::BottomHalf || action == Action::BottomLeft || action == Action::BottomRight)
            box.y -= adjusted.y;
        return {box.pos().getComponentMax(work.pos()), box.size() + adjusted};
    }

    void apply(const SP<Frame>& frame, CBox beforeDrag = {}, bool wasTiled = false) const {
        const auto output = monitor.lock();
        if (!frame || !validMapped(frame->window()) || !output || action == Action::None || g_pSessionLockManager->isSessionLocked())
            return;
        if (action == Action::Expose) {
            expose(output);
            return;
        }
        const auto window = frame->window();
        if (action == Action::Close) {
            activate(frame, Part::Close);
            return;
        }
        if (action == Action::HideApp || action == Action::CloseApp) {
            const auto id = window->metadata().appID();
            if (id.empty())
                return;
            const auto windows = Desktop::windowState()->windows();
            for (const auto& other : windows) {
                if (!validMapped(other) || other->metadata().appID() != id || other->backend().parent())
                    continue;
                if (action == Action::HideApp)
                    minimize(other);
                else
                    (void)Config::Actions::closeWindow(other);
            }
            return;
        }
        if (!eligible(window))
            return;
        if (action == Action::Minimize) {
            minimize(window);
            return;
        }
        if (action == Action::Previous || action == Action::Next) {
            (void)Config::Actions::moveToWorkspace(action == Action::Previous ? "r-1" : "r+1", false, window);
            return;
        }
        if (!frame->enabled(Part::Maximize) && action != Action::Center && action != Action::Restore)
            return;
        const auto& fullscreen = Fullscreen::controller();
        if (window->m_monitor != output) {
            if (!output->m_activeWorkspace || !Config::Actions::moveToWorkspace(output->m_activeWorkspace, true, window))
                return;
            Desktop::focusState()->fullWindowFocus(window, Desktop::FOCUS_REASON_WORKSPACE_CHANGE);
        }
        // Maximize captures the current floating box for its own Restore
        // command. Give it the pre-drag box, not a position off the edge.
        if (action == Action::Maximize && !beforeDrag.empty() && window->isFloating() && !fullscreen->isFullscreen(window)) {
            const auto decoration = margins(frame);
            const auto box = fitToWorkArea(outerBox(beforeDrag, decoration), output->logicalBoxMinusReserved(), false);
            g_layoutManager->setTargetGeom(clientBox(box, decoration), window->layoutTarget());
        }
        if (action == Action::Maximize) {
            setMaximized(frame, true);
            afterSnap(frame);
            return;
        }
        if (action == Action::Fullscreen) {
            (void)Config::Actions::fullscreenWindow(Fullscreen::FSMODE_FULLSCREEN, false, window);
            return;
        }
        if (fullscreen->isFullscreen(window)) {
            if (fullscreen->isFullscreen(window, Fullscreen::FSMODE_MAXIMIZED))
                setMaximized(frame, false);
            else
                fullscreen->setFullscreenMode(window, Fullscreen::FSMODE_NONE);
            if (action == Action::Restore)
                return;
        }
        const auto target = window->layoutTarget();
        if (action == Action::Restore && isSnapped(frame) && frame->placement.tiled) {
            g_layoutManager->changeFloatingMode(target);
            if (!window->isFloating())
                frame->placement = {};
            return;
        }
        const auto outer = bounds(frame);
        if (outer.empty())
            return;
        if (beforeDrag.empty()) {
            const bool snapped = isSnapped(frame);
            beforeDrag = snapped ? frame->placement.original : target->position();
            wasTiled = snapped ? frame->placement.tiled : !window->isFloating();
        }
        if (!window->isFloating())
            g_layoutManager->changeFloatingMode(target);
        if (!window->isFloating() || !target->space())
            return;
        const auto box = clientBox(outer, margins(frame));
        g_layoutManager->setTargetGeom(box, target);
        frame->placement = isCell(action) ? Placement{beforeDrag, target->position(), wasTiled} : Placement{};
        Desktop::windowState()->raise(window);
        if (action != Action::Restore)
            afterSnap(frame);
    }
};

static Grid gestureGrid(Input::ModifierMask modifiers) {
    if (options.grid == 2 || ((modifiers & options.thirds) && (modifiers & options.spaces)))
        return {3, 3};
    if (options.grid == 1 || (modifiers & options.thirds))
        return {3, 2};
    return {};
}

static Destination middleClick(const SP<Frame>& frame) {
    const auto grid = gestureGrid(g_pInputManager->getModsFromAllKBs());
    return {grid.columns == 3 ? Action::Middle : options.middle, grid, frame->window()->m_monitor};
}

struct Preview {
    CBox box;
    PHLMONITORREF output;
    CBox button;
    PHLMONITORREF pointerOutput;
    Action icon = Action::None;

    void indicate(Action action, Vector2D point) {
        const auto monitor = action == Action::None ? nullptr : State::monitorState()->query().vec(point).run();
        const auto next = monitor ? gestureButton(point, monitor->logicalBox(), buttonSize) : CBox{};
        if (next == button && pointerOutput == monitor && action == icon)
            return;
        if (!button.empty())
            g_pHyprRenderer->damageBox(button);
        icon = action;
        button = next;
        pointerOutput = monitor;
        if (!button.empty())
            g_pHyprRenderer->damageBox(button);
    }

    static Action previewAction(Action action, const SP<Frame>& frame) {
        // Pinching the empty taskbar restores all snapped windows.
        if (!frame)
            return action == Action::Center ? Action::Restore : action;
        if (!validMapped(frame->window()))
            return Action::None;
        const bool resize = isCell(action) || action == Action::Maximize || action == Action::Fullscreen;
        if ((resize && !frame->enabled(Part::Maximize)) || (action == Action::Minimize && !frame->enabled(Part::Minimize)))
            return Action::None;
        if (action == Action::Activate && frame->minimized)
            return Action::Restore;
        if (action == Action::Restore && !frame->minimized && !isSnapped(frame) && !Fullscreen::controller()->isFullscreen(frame->window()))
            return Action::None;
        if (action == Action::Fullscreen && Fullscreen::controller()->isFullscreen(frame->window(), Fullscreen::FSMODE_FULLSCREEN))
            return Action::Restore;
        return action;
    }

    void show(const Destination& destination, const SP<Frame>& frame, bool fingers = false) {
        const auto action = previewAction(destination.action, frame);
        const bool captionAction = action == Action::Minimize || action == Action::Close || action == Action::HideApp || action == Action::CloseApp;
        // The snap preview can be disabled independently of touchpad feedback.
        if (fingers || (options.preview && captionAction))
            indicate(action, g_pInputManager->getMouseCoordsInternal());
        else
            indicate(Action::None, {});
        const auto next = options.preview && action == destination.action ? destination.bounds(frame) : CBox{};
        if (box == next && output == destination.monitor)
            return;
        if (!box.empty())
            g_pHyprRenderer->damageBox(box);
        box = next;
        output = destination.monitor;
        if (!box.empty())
            g_pHyprRenderer->damageBox(box);
    }

    void clear() { show({}, nullptr); }

    void render(const Event::SRenderStageEvent& event) const {
        if (event.stage != RENDER_LAST_MOMENT || !event.context ||
            g_pSessionLockManager->isSessionLocked())
            return;
        auto& context = event.context->get();
        const auto scale = event.monitor->m_scale;
        if (!box.empty() && event.monitor == output)
            drawArea(context, box.pos() - event.monitor->m_position, scale);
        if (!button.empty() && event.monitor == pointerOutput) {
            const Painter painter{context, button.pos() - event.monitor->m_position, scale, 1};
            painter.image(skin->gestures[static_cast<size_t>(icon)], {0, 0, button.w, button.h});
        }
    }

    void drawArea(Render::CRenderContext& context, Vector2D origin, float scale) const {
        const auto area = CBox{origin, box.size()}.scale(scale).round();
        const double line = std::min<double>({std::round(options.thickness * scale), area.w / 2, area.h / 2});
        constexpr std::array colors{K1::argb(K1::outlineBlue), K1::argb(K1::outlineGreen),
                                    K1::argb(K1::outlineGold), K1::argb(K1::paper)};
        const auto outline = CHyprColor{colors[options.outline]}.modifyA(options.opacity / 100.F);
        const auto shade = CHyprColor{K1::argb(K1::black)}.modifyA(0.28F);
        auto paint = [&](CBox rect, const CHyprColor& color) {
            if (!rect.empty())
                g_pHyprRenderer->addPassElement(context, makeUnique<CRectPassElement>(CRectPassElement::SRectData{.box = rect, .color = color}));
        };
        const double innerHeight = area.h - line * 2;
        paint({area.x + line, area.y + line, area.w - line * 2, innerHeight}, shade);
        paint({area.x, area.y, area.w, line}, outline);
        paint({area.x, area.y + area.h - line, area.w, line}, outline);
        paint({area.x, area.y + line, line, innerHeight}, outline);
        paint({area.x + area.w - line, area.y + line, line, innerHeight}, outline);
    }
};

static Preview preview;

static void rememberDragStart(const SP<Frame>& frame);

// From the menu, size a snapped window towards the inside of the screen.
// The same edge is used for the pointer, touchscreen and arrow keys.
static ::Layout::eRectCorner sizeCorner(const SP<Frame>& frame) {
    const auto output = frame->window()->m_monitor.lock();
    if (!options.resizeAdjacent || !isSnapped(frame) || !output)
        return ::Layout::CORNER_BOTTOMRIGHT;
    const auto box = outerBox(frame->placement.snapped, margins(frame));
    const auto offset = box.middle() - output->logicalBoxMinusReserved().middle();
    if (offset.y > 1)
        return offset.x > 1 ? ::Layout::CORNER_TOPLEFT : ::Layout::CORNER_TOPRIGHT;
    return offset.x > 1 ? ::Layout::CORNER_BOTTOMLEFT : ::Layout::CORNER_BOTTOMRIGHT;
}

// Track only shared dividers. A manual move or a resize outside this
// interaction breaks the link to the saved grid position.
static void resizeAdjacent(const SP<Frame>& frame, ::Layout::eRectCorner edge) {
    const auto window = frame->window();
    auto& saved = frame->placement.snapped;
    if (saved.empty() || !window->isFloating())
        return;
    const auto current = window->layoutTarget()->position();
    if (!options.resizeAdjacent || saved == current)
        return;
    std::vector<SP<Frame>> frames;
    std::vector<Pane> panes;
    const auto add = [&](const SP<Frame>& item) {
        const auto decoration = margins(item);
        const auto padding = decoration.topLeft + decoration.bottomRight;
        frames.push_back(item);
        panes.push_back({outerBox(item->placement.snapped, decoration), constrain(item->window(), {}) + padding,
                         constrain(item->window(), Math::VECTOR2D_MAX) + padding});
    };
    add(frame);
    for (const auto& other : Desktop::windowState()->windows()) {
        if (other == window || !eligible(other) || other->m_workspace != window->m_workspace)
            continue;
        if (const auto neighbor = frameOf(other); neighbor && isSnapped(neighbor))
            add(neighbor);
    }
    const auto grip = direction(::Layout::edgeLeft(edge), ::Layout::edgeRight(edge), ::Layout::edgeTop(edge), ::Layout::edgeBottom(edge));
    resizeDivider(panes, outerBox(current, margins(frame)), options.gap, grip);
    for (size_t i = 0; i < panes.size(); ++i) {
        const auto& item = frames[i];
        if (!eligible(item->window()))
            continue;
        const auto target = item->window()->layoutTarget();
        const auto client = clientBox(panes[i].box, margins(item));
        if (client != target->position())
            g_layoutManager->setTargetGeom(client, target);
        item->placement.snapped = target->position();
    }
}

} // namespace Luna::Snap
