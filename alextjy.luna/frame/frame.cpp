#define WLR_USE_UNSTABLE
#include <hyprland/src/plugins/PluginAPI.hpp>
#include "decoration.hpp"
#include <hyprland/src/config/shared/actions/ConfigActions.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <hyprland/src/desktop/state/ViewState.hpp>
#include <hyprland/src/desktop/state/WindowState.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/view/window/WindowMetadata.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/layout/space/Space.hpp>
#include <hyprland/src/layout/target/WindowTarget.hpp>
#include <hyprland/src/keybinds/Manager.hpp>
#include <hyprland/src/desktop/view/window/WindowFullscreenPolicy.hpp>
#include <hyprland/src/animation/WorkspaceAnimationController.hpp>
#include <hyprland/src/managers/SeatManager.hpp>
#include <hyprland/src/managers/SessionLockManager.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/pointer/PointerManager.hpp>
#include <hyprland/src/pointer/cursor/CursorShapeOverrideController.hpp>
#include <hyprland/src/protocols/LayerShell.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <lua.hpp>
#include <format>
#include <set>
#include <utility>
#include "skin.hpp"
#include "snap.hpp"

namespace Luna {

static HANDLE handle;
static UP<Skin> skin;
namespace Touch {
static PHLLS focusedLayer();
}
static void minimize(PHLWINDOW window);
static bool stackArrival(PHLWINDOW window, PHLWORKSPACE workspace);
} // namespace Luna

#include "animation.hpp"

namespace Luna {

struct Frame : IHyprWindowDecoration {
    explicit Frame(PHLWINDOW window) : IHyprWindowDecoration(window) {}
    PHLWINDOW window() const { return owningWindow(); }

    std::string getDisplayName() override { return "Luna"; }
    eDecorationType getDecorationType() override { return DECORATION_CUSTOM; }
    eDecorationLayer getDecorationLayer() override { return DECORATION_LAYER_OVER; }
    uint64_t getDecorationFlags() override {
        return mode == Mode::Hidden ? 0 : DECORATION_ALLOWS_MOUSE_INPUT | DECORATION_PART_OF_MAIN_WINDOW;
    }

    enum class Mode { Hidden, Normal, Maximized };
    Mode mode = Mode::Hidden;
    CBox geometry;
    Part hover = Part::None;
    Part pressed = Part::None;
    std::map<float, CaptionText> titles;
    std::string appId, appName;
    Texture icon;
    std::map<std::string, CBox> taskButtons;
    CHyprSignalListener stateRequest;
    UP<SEventLoopDoLaterLock> pendingModeChange, pendingArrival, pendingPlacement;
    bool minimized = false;
    bool maximized = false;
    bool displaced = false;
    WindowAnchor launch;
    Snap::Placement placement;

    Mode currentMode(bool asFloating = false) const {
        const auto window = owningWindow();
        if (!validMapped(window) || !window->m_ruleApplicator->decorate().valueOrDefault()
            || window->backend().traits().overrideRedirect || (!asFloating && Fullscreen::controller()->isFullscreen(window, Fullscreen::FSMODE_FULLSCREEN)))
            return Mode::Hidden;
        // A negotiated server frame also needs room on tiled windows.
        // Hyprbar releases every tiled window regardless of negotiation.
        const auto negotiated = negotiatedMode(window);
        if (negotiated == DecorationMode::Client || window->m_ruleApplicator->m_tagKeeper.isTagged("pip"))
            return Mode::Hidden;
        if (!asFloating && !window->isFloating()) {
            if (negotiated != DecorationMode::Server || window->backend().traits().suggestsNoBorder)
                return Mode::Hidden;
        } else if (negotiated == DecorationMode::Unknown) {
            for (const auto& deco : window->presentation().decorations()) {
                if (deco->getDisplayName() == "Hyprbar" && deco->getPositioningInfo().policy == DECORATION_POSITION_ABSOLUTE)
                    return Mode::Hidden;
            }
        }
        return !asFloating && Fullscreen::controller()->isFullscreen(window, Fullscreen::FSMODE_MAXIMIZED) ? Mode::Maximized : Mode::Normal;
    }

    SDecorationPositioningInfo getPositioningInfo() override {
        mode = currentMode();
        if (mode == Mode::Hidden)
            return {.edges = DECORATION_EDGE_TOP};
        // The compositor already reserves its outer border on tiled clients.
        const int edge = mode == Mode::Normal && window()->isFloating() ? border : 0;
        return {.policy = DECORATION_POSITION_STICKY,
                .edges = DECORATION_EDGE_TOP | DECORATION_EDGE_BOTTOM | DECORATION_EDGE_LEFT | DECORATION_EDGE_RIGHT,
                .priority = 10005, .desiredExtents = {{edge, caption}, {edge, edge}}, .reserved = true};
    }

    void onPositioningReply(const SDecorationPositioningReply& reply) override { geometry = reply.assignedGeometry; }

    CBox bounds(const Render::SWindowRenderPresentation& presentation) const {
        return geometry.copy().translate(owningWindow()->getWindowMainSurfaceBox().pos() + presentation.workspaceOffset + presentation.floatingOffset);
    }

    void damageEntire() override {
        const auto window = owningWindow();
        if (!validMapped(window) || geometry.empty())
            return;
        const auto presentation = window->presentation().renderPresentation();
        CRegion frame(bounds(presentation));
        frame.subtract(window->getWindowMainSurfaceBox().translate(presentation.workspaceOffset + presentation.floatingOffset).expand(-1));
        g_pHyprRenderer->damageRegion(frame);
    }

    void onWindowFocus() override { damageEntire(); }

    void updateWindow(PHLWINDOW window) override {
        if (currentMode() == mode)
            return;
        damageEntire();
        hover = pressed = Part::None;
        g_pDecorationPositioner->repositionDeco(this);
        if (auto monitor = window->m_monitor.lock())
            monitor->m_scheduledRecalc = true;
        damageEntire();
    }

    bool enabled(Part part) const {
        const auto window = owningWindow();
        if (part == Part::Minimize)
            return window->m_workspace && window->m_workspace->numberedID().value_or(0) > 0 &&
                !(window->m_state & Desktop::View::WINDOW_STATE_PINNED);
        if (part == Part::Maximize) {
            const auto max = window->maxSize();
            return !max || max != window->minSize();
        }
        return true;
    }

    void draw(Render::CRenderContext& context, PHLMONITOR monitor, const float& alpha, const Render::SWindowRenderPresentation& presentation) override {
        const auto window = owningWindow();
        if (!validMapped(window))
            return;
        updateWindow(window);
        if (mode == Mode::Hidden || geometry.w < 1 || geometry.h < caption)
            return;
        const auto box = bounds(presentation);
        const Painter painter{context, box.pos() - monitor->m_position, monitor->m_scale, alpha};
        const bool focused = window == Desktop::focusState()->window() && !Touch::focusedLayer();
        const bool maximized = mode == Mode::Maximized;
        const auto& images = skin->frames[!focused];
        painter.strip(maximized ? images.maximized : images.normal, 0, box.w);
        if (!maximized && window->isFloating()) {
            const double height = box.h - caption - border;
            painter.image(images.left, {0, caption, border, height});
            painter.image(images.right, {box.w - border, caption, border, height});
            painter.strip(images.bottom, box.h - border, box.w);
        }

        const Layout layout(box.w, maximized);
        const auto& metadata = window->metadata();
        const auto& id = metadata.appID().empty() ? metadata.initialAppID() : metadata.appID();
        const auto iconId = id == "org.quickshell" ? shellIcon(metadata.title()) : std::string_view(id);
        if (appId != iconId) {
            appId = iconId;
            auto app = appInfo(appId);
            appName = std::move(app.name);
            titles.clear();
            icon.reset();
            if (!app.icon.empty()) {
                Hyprgraphics::CImage image(app.icon, {32, 32});
                if (image.success() && image.cairoSurface())
                    icon = g_pHyprRenderer->createTexture(image.cairoSurface()->cairo());
            }
        }
        painter.image(icon ? icon : skin->fallback, layout.icon);
        const auto& fallback = appName.empty() ? metadata.initialTitle() : appName;
        titles[monitor->m_scale].draw(painter, metadata.title(), fallback, layout.textWidth, focused);
        for (const auto& [part, rect] : layout.buttons) {
            if (part == Part::None)
                break;
            int state = focused ? 0 : 4;
            if (!enabled(part))
                state += 3;
            else if (hover == part)
                state += pressed == part ? 2 : 1;
            const int column = static_cast<int>(part) - static_cast<int>(Part::Close);
            painter.image(skin->buttons[state][column], rect);
        }
    }
};

static SP<Frame> frameOf(PHLWINDOW window) {
    if (validMapped(window)) {
        for (const auto& decoration : window->presentation().decorations())
            if (auto frame = dynamicPointerCast<Frame>(decoration))
                return frame;
    }
    return nullptr;
}

static void attach(PHLWINDOW window) {
    if (!validMapped(window) || frameOf(window))
        return;
    auto frame = makeShared<Frame>(window);
    frame->maximized = Fullscreen::controller()->isFullscreen(window, Fullscreen::FSMODE_MAXIMIZED);
    frame->minimized = window->m_workspace && window->m_workspace->addressableName() == "special:minimized";
    frame->stateRequest = window->backend().m_events.stateRequest.listen([weak = window->m_self](const auto& request) {
        if (request.minimized.value_or(false)) {
            if (const auto target = weak.lock(); validMapped(target) && !target->backend().parent())
                minimize(target);
        }
    });
    HyprlandAPI::addWindowDecoration(handle, window, frame);
}

static void minimize(PHLWINDOW window) {
    if (!validMapped(window) || !window->m_workspace || window->onSpecialWorkspace()
        || (window->m_state & Desktop::View::WINDOW_STATE_PINNED) || g_pSessionLockManager->isSessionLocked())
        return;
    const auto workspace = window->m_workspace->numberedID();
    if (!workspace)
        return;
    // Tasks.qml and the Omarchy dock both restore from this workspace tag.
    const auto tags = window->m_ruleApplicator->m_tagKeeper.getTags();
    for (const auto& tag : tags)
        if (tag.starts_with("omarchy-minimized-from-"))
            (void)Config::Actions::tag("-" + tag, window);
    const auto tag = "omarchy-minimized-from-" + std::to_string(*workspace);
    if (Config::Actions::tag("+" + tag, window) && !Config::Actions::moveToWorkspace("special:minimized", true, window))
        (void)Config::Actions::tag("-" + tag, window);
}

// Hyprland's normal covering request clears the previous window. Transfer
// both modes together so the layout keeps every window's own restore size.
static void setMaximized(const SP<Frame>& frame, bool maximize) {
    const auto window = frame->window();
    const auto& controller = Fullscreen::controller();
    if (!window->m_workspace || controller->isFullscreen(window, Fullscreen::FSMODE_FULLSCREEN))
        return;
    frame->pendingArrival.reset();
    if (controller->isFullscreen(window, Fullscreen::FSMODE_MAXIMIZED) != maximize) {
        if (maximize)
            controller->setFullscreenMode(window, Fullscreen::FSMODE_MAXIMIZED, Fullscreen::FSMODE_MAXIMIZED, true,
                                          Fullscreen::FULLSCREEN_MUTATION_TRANSFER);
        else
            controller->setFullscreenMode(window, Fullscreen::FSMODE_NONE);
    }
    // An explicit restore wins over a later maximize in the same dispatch.
    frame->displaced = false;
}

static void activate(const SP<Frame>& frame, Part part) {
    if (!frame->enabled(part))
        return;
    const auto window = frame->window();
    switch (part) {
        case Part::Close: (void)Config::Actions::closeWindow(window); break;
        case Part::Restore: setMaximized(frame, false); break;
        case Part::Maximize: setMaximized(frame, !Fullscreen::controller()->isFullscreen(window, Fullscreen::FSMODE_MAXIMIZED)); break;
        case Part::Minimize: minimize(window); break;
        default: break;
    }
}

// Quickshell owns the translated tooltip and window menu. Its response is
// scoped to the frame that opened the menu, even if focus changes meanwhile.
static WP<Frame> menuFrame;
namespace Snap {
static bool eligible(PHLWINDOW window);
static bool isSnapped(const SP<Frame>& frame);
static Vector2D constrain(PHLWINDOW window, Vector2D size);
static std::set<uint32_t> consumedKeys;
}

static void showPopup(const SP<Frame>& frame, std::string_view kind, Vector2D point) {
    const auto monitor = State::monitorState()->query().vec(point).run();
    if (!monitor)
        return;
    const auto window = frame->window();
    const bool snap = kind == "snap" || kind == "snapHover";
    if (kind == "icon") {
        point = frame->bounds(window->presentation().renderPresentation()).pos() + Vector2D{border, caption};
    } else if (snap) {
        const auto box = frame->bounds(window->presentation().renderPresentation());
        const Layout layout(box.w, frame->mode == Frame::Mode::Maximized);
        point = {box.x + layout.buttons[1].second.middle().x, box.y + caption};
    }
    const bool task = kind == "task";
    if (task || snap || kind == "icon" || kind == "menu")
        menuFrame = frame;
    if (task) {
        const auto work = monitor->logicalBoxMinusReserved();
        point.y = work.y + work.h;
    }
    const auto position = (point - monitor->m_position).round();
    (void)Config::Actions::event(std::format("luna-frame,{},{},{:x},{},{},{},{},{},{},{},{}", kind, monitor->m_name,
        window, position.x, position.y, Fullscreen::controller()->isFullscreen(window),
        frame->enabled(Part::Minimize), frame->enabled(Part::Maximize), Snap::eligible(window), frame->minimized, Snap::isSnapped(frame)));
}

static PHLLS panelAt(Vector2D point, PHLMONITOR monitor) {
    const auto query = Desktop::viewState()->hitTest();
    Vector2D surface;
    PHLLS layer;
    for (auto level : {ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, ZWLR_LAYER_SHELL_V1_LAYER_TOP}) {
        query.layerSurfaceAt(point, &monitor->m_layerSurfaceLayers[level], &surface, &layer);
        if (layer)
            return layer;
    }
    return nullptr;
}

static PHLLS layerForSurface(const SP<CWLSurfaceResource>& resource) {
    const auto surface = Desktop::View::CWLSurface::fromResource(resource);
    const auto view = surface ? surface->view() : nullptr;
    if (!view || view->type() != Desktop::View::VIEW_TYPE_LAYER_SURFACE)
        return nullptr;
    return Desktop::View::CLayerSurface::fromView(view);
}

// With follow_mouse=0, crossing into an unfocused client can leave a panel
// hovered indefinitely. The shelf's input region shrinks to its edge strip.
static void leavePanel(Vector2D point) {
    const auto layer = layerForSurface(g_pSeatManager->m_state.pointerFocus.lock());
    if (!layer || g_pSeatManager->m_seatGrab || g_pInputManager->hasHeldButtons())
        return;
    if (layer->m_namespace == "luna-shelf") {
        if (const auto monitor = layer->m_monitor.lock(); monitor && panelAt(point, monitor) != layer)
            g_pSeatManager->setPointerFocus(nullptr, {});
    } else if (layer->m_namespace == "omarchy-bar") {
        if (const auto box = layer->surfaceLogicalBox(); box && !box->containsPoint(point))
            g_pSeatManager->setPointerFocus(nullptr, {});
    }
}

} // namespace Luna

#include "windowActions.hpp"
#include "pointer.hpp"
#include "gestures.hpp"
#include "touch.hpp"
#include "input.hpp"
#include "selection.hpp"

namespace Luna {

static UP<SEventLoopDoLaterLock> pendingStackFocus;
static CHyprSignalListener opened, rules, title, appClass, motion, button, key, layerClosed;
static CHyprSignalListener touchDown, touchMove, touchUp, moved, resized, closed, focused, opening, bell;
static CHyprSignalListener keyboardFocus, mapped;

// A suspended Wayland client stops drawing even while the compositor is
// capturing it. Resume only the windows currently shown in Luna's previews.
static int previews(lua_State* lua) {
    // Restore Hyprland's own policy, including render_unfocused rules, when
    // the set changes or the last preview disappears.
    static bool resumed = false;
    if (resumed) {
        Desktop::globalWindowController()->updateSuspendedStates();
        resumed = false;
    }
    if (!lua || !lua_istable(lua, 1) || g_pSessionLockManager->isSessionLocked())
        return 0;
    for (const auto& window : Desktop::windowState()->windows()) {
        if (!validMapped(window) || window->m_ruleApplicator->noScreenShare().valueOrDefault())
            continue;
        lua_getfield(lua, 1, std::format("{:x}", window->metadata().stableID()).c_str());
        if (lua_toboolean(lua, -1)) {
            window->setSuspended(false);
            resumed = true;
        }
        lua_pop(lua, 1);
    }
    return 0;
}

static bool previewLayer(PHLLS layer) {
    return layer->m_namespace == "luna-expose" || layer->m_namespace == "luna-task-preview";
}

static bool desktopLayer(PHLLS layer) {
    return layer && layer->m_namespace == "luna-desktop" && layer->m_layer == ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM;
}

static bool menuLayer(PHLLS layer) {
    return layer && (layer->m_namespace == "luna-start" || layer->m_namespace == "luna-menu" || layer->m_namespace == "luna-window-menu");
}

static bool focusBlocked() {
    return pointer.grab.active() || pointer.touch || g_pSeatManager->m_seatGrab ||
        g_pSessionLockManager->isSessionLocked() || g_pInputManager->isConstrained() ||
        g_layoutManager->dragController()->target() || (PROTO::inputCapture && PROTO::inputCapture->isCaptured());
}

// A non-interactive layer is skipped by Hyprland's automatic refocus.
// Reclaim the keyboard only while our closing overlay still owns it.
static void restoreDesktopFocus(PHLLS overlay) {
    const auto monitor = overlay->m_monitor.lock();
    const auto focus = Desktop::focusState();
    if (!monitor || monitor != focus->monitor() || focus->window() || g_pSeatManager->m_state.keyboardFocus != overlay->resource() ||
        focusBlocked() || std::ranges::any_of(g_pInputManager->m_exclusiveKeyboardLSes, [&](const auto& other) { return other != overlay; }))
        return;
    for (const auto& layer : Desktop::viewState()->layers()) {
        if (validMapped(layer) && desktopLayer(layer) && layer->m_monitor == monitor) {
            focus->rawSurfaceFocus(layer->resource());
            return;
        }
    }
}

// The desktop opts out of automatic layer focus. Give its icons the
// keyboard on a real press, even on an initially empty workspace.
static void focusAtPress(Vector2D point, bool dismissedMenu) {
    const auto focus = Desktop::focusState();
    const auto active = focus->window();
    if (focusBlocked() || !g_pInputManager->m_exclusiveKeyboardLSes.empty())
        return;
    const auto monitor = State::monitorState()->query().vec(point).run();
    if (!monitor)
        return;
    const auto query = Desktop::viewState()->hitTest();
    auto layer = panelAt(point, monitor);
    if (layer && layer->m_namespace == "omarchy-bar") {
        // Task buttons check the live focus on release to toggle minimization.
        const auto area = Snap::taskAreas.find(monitor->m_name);
        if (area != Snap::taskAreas.end() && (area->second.controls.containsPoint(point) || area->second.overGroup(point)))
            return;
    } else if (layer && (dismissedMenu || layer->m_namespace == "luna-expose" || layer->m_namespace == "luna-window-menu"
                         || layer->m_namespace == "luna-shelf")) {
        return;
    } else if (!layer) {
        const auto target = query.windowAt(point, Desktop::View::ALLOW_FLOATING | Desktop::View::INPUT_EXTENTS | Desktop::View::RESERVED_EXTENTS);
        if (target) {
            // A menu consumed this press. Activate the window beneath it
            // without replaying the click into its controls or title bar.
            if (dismissedMenu && validMapped(target)) {
                focus->fullWindowFocus(target, Desktop::FOCUS_REASON_CLICK);
                if (focus->window() == target)
                    Desktop::windowState()->raise(target);
            }
            return;
        }
        if (validMapped(active) && active->hasPopupAt(point))
            return;
        Vector2D local;
        query.layerSurfaceAt(point, &monitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM], &local, &layer);
    }
    const bool desktop = desktopLayer(layer);
    if (validMapped(active))
        focus->fullWindowFocus(nullptr, Desktop::FOCUS_REASON_CLICK);
    else if (!desktop)
        return;
    if (!focus->window() && layer && (desktop || layer->m_keyboardInteractivity != ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE))
        focus->rawSurfaceFocus(layer->resource());
}

// The shell knows which presses landed outside the menu. The compositor
// knows where they landed, even if the pointer has moved in the meantime.
// Wayland unmap and the shell's IPC acknowledgement can arrive in either order.
struct MenuPress {
    PHLLSREF owner;
    Vector2D point;
    bool dismissed = false;
};
static std::optional<MenuPress> menuPress;
static UP<SEventLoopDoLaterLock> pendingFocus;

static void finishMenuPress() {
    if (!menuPress || !menuPress->dismissed || menuPress->owner)
        return;
    pendingFocus = g_pEventLoopManager->doLaterLock([point = menuPress->point] { focusAtPress(point, true); });
    menuPress.reset();
}

static int dismissMenu(lua_State*) {
    if (menuPress) {
        menuPress->dismissed = true;
        finishMenuPress();
    }
    return 0;
}

static void beginPress(uint32_t button, Event::SCallbackInfo& info) {
    pendingFocus.reset();
    menuPress.reset();
    if (info.cancelled || focusBlocked() || g_pInputManager->hasHeldButtons() || g_pInputManager->m_exclusiveKeyboardLSes.empty())
        return;
    const auto layer = Touch::focusedLayer();
    if (!menuLayer(layer))
        return;
    const auto point = g_pInputManager->getMouseCoordsInternal();
    const auto output = layer->m_monitor.lock();
    if (!output)
        return;
    menuPress = MenuPress{layer, point};
    if (output->logicalBox().containsPoint(point)) {
        // Start leaves its taskbar exposed. Close on press so the task
        // can receive focus on release. The Start button toggles itself.
        const auto bar = Snap::taskAreas.find(output->m_name);
        if (layer->m_namespace != "luna-start" || bar == Snap::taskAreas.end() ||
            !(bar->second.area.containsPoint(point) || bar->second.controls.containsPoint(point)))
            return;
    } else {
        // The menu's outside MouseArea only covers its own monitor.
        info.cancelled = true;
        pointer.menuButton = button;
    }
    (void)Config::Actions::event(std::format("luna-outside,{},{}", layer->m_namespace, output->m_name));
}

static int anchor(lua_State* lua) {
    if (lua_type(lua, 1) != LUA_TSTRING || !animations.enabled())
        return 0;
    const auto monitor = State::monitorState()->query().name(lua_tostring(lua, 1)).run();
    if (!monitor)
        return 0;
    for (int i = 2; i <= 5; ++i)
        if (!lua_isnumber(lua, i) || !std::isfinite(lua_tonumber(lua, i)))
            return 0;
    const auto work = monitor->logicalBoxMinusReserved();
    CBox rect{lua_tonumber(lua, 2), lua_tonumber(lua, 3), lua_tonumber(lua, 4), lua_tonumber(lua, 5)};
    if (rect.w <= 0 || rect.h <= 0 || rect.w > work.w || rect.h > work.h)
        return 0;
    rect = rect.translate(work.pos()).intersection(work);
    const auto app = lua_type(lua, 6) == LUA_TSTRING ? lua_tostring(lua, 6) : "";
    animations.remember(monitor, rect.translate(-monitor->m_position), app);
    return 0;
}

static int taskbar(lua_State* lua) {
    if (lua_type(lua, 1) != LUA_TSTRING || !lua_isinteger(lua, 2) || !lua_istable(lua, 3))
        return 0;
    const auto monitor = State::monitorState()->query().name(lua_tostring(lua, 1)).run();
    if (!monitor)
        return 0;
    const auto height = lua_tointeger(lua, 2);
    if (height <= 0 || height > monitor->m_size.y)
        return 0;
    // Older shells only report the bar height. Newer ones send the exact
    // button bounds after style scaling, including asymmetric padding.
    const double top = lua_tonumber(lua, 10);
    const double span = lua_tonumber(lua, 11);
    const bool measured = top >= 0 && span > 0 && top + span <= height;
    const double buttonHeight = measured ? span : height;
    double barY = monitor->m_position.y + monitor->m_size.y - height;
    for (const auto& layer : Desktop::viewState()->layers()) {
        if (validMapped(layer) && layer->m_namespace == "omarchy-bar" && layer->m_monitor == monitor) {
            if (const auto box = layer->surfaceLogicalBox())
                barY = box->y;
            break;
        }
    }
    const auto leftEdge = lua_tonumber(lua, 4);
    const auto width = lua_tonumber(lua, 5);
    if (leftEdge >= 0 && width > 0 && leftEdge + width <= monitor->m_size.x + 1) {
        const auto x = monitor->m_position.x + leftEdge;
        const auto y = barY;
        auto& bar = Snap::taskAreas[monitor->m_name];
        bar.area = {x, y, width, double(height)};
        bar.controls = {monitor->m_position.x + lua_tonumber(lua, 7), y, lua_tonumber(lua, 8), double(height)};
        bar.groups.clear();
        // Gaps and clipped buttons are desktop space. Earlier versions of
        // the shell reported a single extent instead of visible groups.
        if (lua_istable(lua, 9)) {
            const auto count = lua_rawlen(lua, 9);
            for (size_t i = 1; i < count; i += 2) {
                lua_rawgeti(lua, 9, i);
                lua_rawgeti(lua, 9, i + 1);
                const auto begin = lua_tonumber(lua, -2);
                const auto end = lua_tonumber(lua, -1);
                lua_pop(lua, 2);
                if (begin >= 0 && end > begin && end <= width)
                    bar.groups.emplace_back(x + begin, x + end);
            }
        } else {
            bar.groups.emplace_back(x, x + std::clamp(lua_tonumber(lua, 6), 0., width));
        }
    }
    for (const auto& window : Desktop::windowState()->windows()) {
        const auto frame = frameOf(window);
        if (!frame)
            continue;
        frame->taskButtons.erase(monitor->m_name);
        lua_pushstring(lua, std::format("{:x}", window).c_str());
        if (lua_rawget(lua, 3) == LUA_TTABLE) {
            lua_rawgeti(lua, -1, 1);
            lua_rawgeti(lua, -2, 2);
            const double left = lua_tonumber(lua, -2);
            const double width = lua_tonumber(lua, -1);
            lua_pop(lua, 2);
            if (left >= 0 && width > 0 && left + width <= monitor->m_size.x + 1)
                frame->taskButtons[monitor->m_name] = CBox{monitor->m_position.x + left,
                    barY + (measured ? top : 0), width, buttonHeight};
        }
        lua_pop(lua, 1);
    }
    return 0;
}

static void fitIncoming(const SP<Frame>& frame);

// Hyprland drops a workspace's maximized state when another *tiled*
// window takes focus. Admit arriving windows to the floating stack before
// the new space lays them out. Exclusive fullscreen keeps its own policy.
static bool stackArrival(PHLWINDOW window, PHLWORKSPACE workspace) {
    if (!workspace || workspace->type() == Workspace::eWorkspaceType::SPECIAL || !window->layoutTarget() ||
        window->backend().traits().overrideRedirect || (window->m_state & Desktop::View::WINDOW_STATE_PINNED))
        return false;
    const auto covered = Fullscreen::controller()->getFullscreenWindow(workspace);
    if (!covered || covered == window || !Fullscreen::controller()->isFullscreen(covered, Fullscreen::FSMODE_MAXIMIZED))
        return false;
    if (!window->isFloating()) {
        const auto& controller = Fullscreen::controller();
        const auto target = window->layoutTarget();
        if (!target->space()) {
            target->setFloating(true);
            return true;
        }
        if (controller->layoutManagedFS(covered) && controller->layoutManagedFS(window))
            return false;
        if (controller->isFullscreen(window, Fullscreen::FSMODE_FULLSCREEN))
            return false;
        const auto frame = frameOf(window);
        const bool maximized = controller->isFullscreen(window, Fullscreen::FSMODE_MAXIMIZED);
        if (maximized)
            controller->setFullscreenMode(window, Fullscreen::FSMODE_NONE);
        g_layoutManager->changeFloatingMode(target);
        if (frame && window->isFloating()) {
            fitIncoming(frame);
            if (maximized)
                setMaximized(frame, true);
        }
    }
    return true;
}

static void aboveMaximized(PHLWINDOW window, bool above) {
    window->fullscreenPolicy().setAllowedOverFullscreen(above);
    window->updateFullscreenInputState();
    Animation::Workspace::setFullscreenFloatingFade(window, above ? 1.F : 0.F);
    g_pHyprRenderer->damageWindow(window);
}

// A newly floated tile can inherit its old allocation plus the frame
// extents. Fit it after Hyprland has finished placing it on the new output.
static void fitIncoming(const SP<Frame>& frame) {
    const auto window = frame->window();
    const auto monitor = window->m_monitor.lock();
    const auto target = window->layoutTarget();
    if (!monitor || !target || !target->space())
        return;
    const auto margins = Snap::margins(frame);
    const auto bounds = Snap::outerBox(target->position(), margins);
    const auto fitted = Snap::fitToWorkArea(bounds, monitor->logicalBoxMinusReserved(), false);
    if (fitted.empty() || fitted == bounds)
        return;
    const auto client = Snap::clientBox(fitted, margins);
    const auto size = Snap::constrain(window, client.size());
    g_layoutManager->setTargetGeom(CBox{client.pos(), size}, target);
}

// Recalculating a layout with several maximized windows can block the
// focused float. Only reclaim an empty seat on the same visible output.
static void resumeFocus(PHLWINDOW window) {
    const auto focus = Desktop::focusState();
    if (!validMapped(window) || !window->m_workspace || !window->m_workspace->visible() ||
        window->onSpecialWorkspace() || window->m_monitor != focus->monitor() || focus->window() || focus->surface() ||
        g_pSessionLockManager->isSessionLocked())
        return;
    const auto covering = Fullscreen::controller()->getFullscreenWindow(window->m_workspace);
    if (!Fullscreen::controller()->isFullscreen(covering, Fullscreen::FSMODE_MAXIMIZED) || (!window->isFloating() && window != covering))
        return;
    Desktop::windowState()->raise(window);
    focus->fullWindowFocus(window, Desktop::FOCUS_REASON_SWITCH_TO_WINDOW_SOFT);
}

static void resumeAfterBlock(PHLWINDOW previous, PHLWORKSPACE workspace) {
    if (!validMapped(previous) || !workspace)
        return;
    if (previous->m_workspace == workspace) {
        resumeFocus(previous);
        return;
    }
    // A silent minimize can clear focus before Hyprland picks a successor.
    // Use the uppermost maximized window left on the original workspace.
    if (!previous->onSpecialWorkspace())
        return;
    const auto& windows = Desktop::windowState()->windows();
    for (auto it = windows.rbegin(); it != windows.rend(); ++it) {
        const auto candidate = *it;
        if (validMapped(candidate) && candidate->m_workspace == workspace &&
            Fullscreen::controller()->isFullscreen(candidate, Fullscreen::FSMODE_MAXIMIZED)) {
            resumeFocus(candidate);
            return;
        }
    }
}

// Omarchy can unset existing maximizations on window.open. A workspace
// move can also clear either the resident or the incoming window. Let each
// frame own its recovery so a later explicit action or move cancels it.
static void preserveMaximized(const SP<Frame>& frame, bool incoming) {
    frame->pendingArrival = g_pEventLoopManager->doLaterLock([weak = frame->window()->m_self, incoming] {
        const auto window = weak.lock();
        const auto current = frameOf(window);
        if (!current || !window->m_workspace || Fullscreen::controller()->isFullscreen(window))
            return;
        if (incoming && window->isFloating())
            fitIncoming(current);
        setMaximized(current, true);
    });
}

static void prepareArrival(PHLWINDOW window, PHLWORKSPACE workspace, bool transfer = false) {
    if (!stackArrival(window, workspace))
        return;
    for (const auto& target : workspace->space()->targets()) {
        const auto other = target->window();
        if (validMapped(other) && other != window && other->m_workspace == workspace &&
            Fullscreen::controller()->isFullscreen(other, Fullscreen::FSMODE_MAXIMIZED)) {
            if (const auto resident = frameOf(other))
                preserveMaximized(resident, false);
        }
    }
    if (const auto frame = transfer ? frameOf(window) : nullptr)
        preserveMaximized(frame, true);
}

static void finishArrival(const SP<Frame>& frame) {
    const auto window = frame->window();
    if (!window->isFloating() || !window->m_workspace || window->onSpecialWorkspace())
        return;
    const auto covering = Fullscreen::controller()->getFullscreenWindow(window->m_workspace);
    if (!Fullscreen::controller()->isFullscreen(covering, Fullscreen::FSMODE_MAXIMIZED))
        return;
    frame->pendingPlacement = g_pEventLoopManager->doLaterLock([weak = window->m_self] {
        const auto next = weak.lock();
        const auto current = frameOf(next);
        if (!current || !next->isFloating() || !next->m_workspace || next->onSpecialWorkspace())
            return;
        if (!Fullscreen::controller()->isFullscreen(next))
            fitIncoming(current);
        if (Desktop::focusState()->window() == next) {
            Desktop::windowState()->raise(next);
            aboveMaximized(next, true);
        } else
            resumeFocus(next);
    });
}

// Keep focus, input and visibility together when alternating between a
// maximized window and the floating windows on its workspace.
static void stackFocus(PHLWINDOW window) {
    if (!validMapped(window) || !window->m_workspace)
        return;
    const auto& controller = Fullscreen::controller();
    const auto maximized = controller->getFullscreenWindow(window->m_workspace);
    if (!maximized || !controller->isFullscreen(maximized, Fullscreen::FSMODE_MAXIMIZED))
        return;
    if (!controller->isFullscreen(window, Fullscreen::FSMODE_MAXIMIZED)) {
        if (window->isFloating() && !window->fullscreenPolicy().allowedOverFullscreen())
            aboveMaximized(window, true);
        return;
    }
    if (window->isFloating())
        Desktop::windowState()->raise(window);
    for (const auto& other : Desktop::windowState()->windows()) {
        if (!validMapped(other) || other == window || other->m_workspace != window->m_workspace || !other->isFloating()
            || other->backend().parent() || other->backend().traits().overrideRedirect
            || (other->m_state & Desktop::View::WINDOW_STATE_PINNED))
            continue;
        if (!other->fullscreenPolicy().allowedOverFullscreen() && other->presentation().alphaGoal(Desktop::View::WINDOW_ALPHA_FULLSCREEN) == 0.F)
            continue;
        aboveMaximized(other, false);
    }
}

static void sound(std::string_view event) {
    (void)Config::Actions::event(std::format("luna-sound,{}", event));
}

static void windowTransition(PHLWINDOW window, Zoom::Kind kind) {
    const auto frame = frameOf(window);
    const auto monitor = window->m_monitor.lock();
    if (!frame || !monitor || !window->m_workspace || window->onSpecialWorkspace() || !window->m_workspace->visible() ||
        window->backend().traits().overrideRedirect || !animations.enabled()) {
        animations.cancel(window);
        return;
    }
    if (kind == Zoom::Kind::Open)
        frame->launch = animations.takeLaunch(window);
    auto origin = frame->launch.on(monitor);
    if (origin.empty() && frame->taskButtons.contains(monitor->m_name))
        origin = frame->taskButtons.at(monitor->m_name);
    if (origin.empty()) {
        const auto center = window->geometricBox(Desktop::View::IGeometric::GEOMETRIC_GOAL).middle();
        origin = {center - Vector2D{16, 16}, {32, 32}};
    }
    animations.start(window, monitor, kind, origin);
}

static void workspaceChanged(PHLWINDOW window, PHLWORKSPACE workspace) {
    const auto frame = frameOf(window);
    if (!frame || !workspace)
        return;
    const bool transfer = std::exchange(frame->displaced, false);
    frame->pendingModeChange.reset();
    frame->pendingArrival.reset();
    frame->pendingPlacement.reset();
    prepareArrival(window, workspace, transfer);
    finishArrival(frame);
    const bool hidden = workspace->addressableName() == "special:minimized";
    if (std::exchange(frame->minimized, hidden) == hidden) {
        if (!hidden)
            animations.cancel(window);
        return;
    }
    sound(hidden ? "minimize" : "restore");
    const auto monitor = hidden ? window->m_monitor.lock() : workspace->m_monitor.lock();
    if (!monitor || !frame->taskButtons.contains(monitor->m_name)) {
        animations.cancel(window);
        return;
    }
    const auto button = frame->taskButtons.at(monitor->m_name);
    animations.start(window, monitor, hidden ? Zoom::Kind::Minimize : Zoom::Kind::Restore, button);
}

static void finishModeChange(PHLWINDOW window, bool wasMaximized) {
    const auto frame = frameOf(window);
    if (!frame)
        return;
    frame->pendingModeChange.reset();
    frame->displaced = false;
    if (wasMaximized == frame->maximized || frame->minimized ||
        frame->mode == Frame::Mode::Hidden ||
        Fullscreen::controller()->isFullscreen(window, Fullscreen::FSMODE_FULLSCREEN))
        return;
    sound("restore");
}

static void maximizeChanged(PHLWINDOW window) {
    const auto& controller = Fullscreen::controller();
    const auto frame = frameOf(window);
    if (!frame)
        return;
    const bool wasMaximized = std::exchange(frame->maximized, controller->isFullscreen(window, Fullscreen::FSMODE_MAXIMIZED));
    frame->displaced = wasMaximized && !controller->isFullscreen(window);
    if (frame->maximized && window->m_workspace && !window->onSpecialWorkspace()) {
        // Native shortcuts can clear the old covering window immediately
        // before announcing the new one, within the same dispatch.
        const bool active = window == Desktop::focusState()->window();
        for (const auto& target : window->m_workspace->space()->targets()) {
            const auto other = target->window();
            if (other == window || !validMapped(other) || other->m_workspace != window->m_workspace)
                continue;
            if (const auto old = frameOf(other); old && old->displaced)
                setMaximized(old, true);
        }
        if (active && !g_pSessionLockManager->isSessionLocked()) {
            Desktop::windowState()->raise(window);
            if (window->isFloating() && !Desktop::focusState()->window())
                Desktop::focusState()->fullWindowFocus(window, Desktop::FOCUS_REASON_CLICK);
            stackFocus(window);
        }
    }
    // Coalesce transient unmaximize events during workspace transfers.
    if (!frame->pendingModeChange) {
        frame->pendingModeChange = g_pEventLoopManager->doLaterLock([weak = window->m_self, wasMaximized] {
            finishModeChange(weak.lock(), wasMaximized);
        });
    }
}

static PHLWINDOW taskWindow(lua_State* lua) {
    if (lua_type(lua, 1) != LUA_TSTRING || g_pSessionLockManager->isSessionLocked())
        return nullptr;
    const std::string_view address = lua_tostring(lua, 1);
    for (const auto& window : Desktop::windowState()->windows()) {
        if (std::format("{:x}", window) == address && validMapped(window))
            return window;
    }
    return nullptr;
}

static int prepareTaskFocus(lua_State* lua) {
    // Hyprland can transfer maximization to a covered tile before window.active.
    if (const auto window = taskWindow(lua); window && !window->isFloating())
        stackArrival(window, window->m_workspace);
    return 0;
}

static int taskMenu(lua_State* lua) {
    if (const auto frame = frameOf(taskWindow(lua)))
        showPopup(frame, "task", g_pInputManager->getMouseCoordsInternal());
    return 0;
}

static int applyFrameAction(const SP<Frame>& frame, std::string_view command, bool interactive, Snap::Grid grid = {}) {
    const auto window = frame->window();
    if (command == "close")
        activate(frame, Part::Close);
    else if (command == "minimize")
        activate(frame, Part::Minimize);
    else if (command == "restore" || command == "maximize") {
        const bool hidden = frame->minimized;
        const auto& fullscreen = Fullscreen::controller();
        if (command == "maximize" && (!frame->enabled(Part::Maximize) || fullscreen->isFullscreen(window, Fullscreen::FSMODE_FULLSCREEN)))
            return 0;
        if (command == "restore" && !hidden && !fullscreen->isFullscreen(window) && !Snap::isSnapped(frame)) {
            Snap::activateTask(window);
            return 0;
        }
        if (hidden)
            Snap::restoreTask(window, true);
        if (frame->minimized)
            return 0;
        Snap::activateTask(window);
        if (command == "restore" && !hidden && fullscreen->isFullscreen(window, Fullscreen::FSMODE_MAXIMIZED))
            setMaximized(frame, false);
        else if (command == "restore" && !hidden && fullscreen->isFullscreen(window))
            fullscreen->setFullscreenMode(window, Fullscreen::FSMODE_NONE);
        else if (command == "restore" && !hidden && Snap::isSnapped(frame))
            Snap::Destination{Snap::Action::Restore, {}, window->m_monitor}.apply(frame);
        if (command == "maximize")
            setMaximized(frame, true);
    } else if (const auto found = std::ranges::find(Snap::actionNames, command);
               (found != Snap::actionNames.end() || (command == "middle" && grid.columns == 3)) &&
               (frame->minimized || Snap::eligible(window))) {
        const auto action = command == "middle" ? Snap::Action::Middle : static_cast<Snap::Action>(found - Snap::actionNames.begin());
        if (Snap::isCell(action) || action == Snap::Action::Center) {
            if (frame->minimized)
                Snap::restoreTask(window, true);
            if (!Snap::eligible(window))
                return 0;
            (void)Config::Actions::focus(window);
            Snap::Destination{action, grid, window->m_monitor}.apply(frame);
        }
    } else if (interactive && Snap::eligible(window) && !Fullscreen::controller()->isFullscreen(window) && !pointer.grab.active() &&
               (command == "move" || (command == "size" && frame->enabled(Part::Maximize)))) {
        pointer.grab.beginMenuDrag(frame, command == "size");
    }
    return 0;
}

static int menuAction(lua_State* lua) {
    auto frame = menuFrame.lock();
    if (!frame || !validMapped(frame->window()) || g_pSessionLockManager->isSessionLocked())
        return 0;
    const auto window = frame->window();
    if (lua_type(lua, 1) != LUA_TSTRING || lua_type(lua, 2) != LUA_TSTRING ||
        std::format("{:x}", window) != lua_tostring(lua, 1))
        return 0;
    menuFrame.reset();
    const std::string_view command = lua_tostring(lua, 2);
    return applyFrameAction(frame, command, true);
}

// Unlike a menu selection, a headless command always names its own target.
// Leave any open menu and pointer grab alone.
static int controlAction(lua_State* lua) {
    if (g_pSessionLockManager->isSessionLocked() || pointer.grab.active() ||
        lua_type(lua, 1) != LUA_TSTRING || lua_type(lua, 2) != LUA_TSTRING)
        return 0;
    const std::string_view address = lua_tostring(lua, 1);
    const std::string_view command = lua_tostring(lua, 2);
    if (address.empty()) {
        const auto monitor = Desktop::focusState()->monitor();
        if (!monitor) return 0;
        if (command == "switchPrev" || command == "switchNext") {
            (void)Config::Actions::changeWorkspace(command == "switchPrev" ? "r-1" : "r+1");
            return 0;
        }
        using Snap::Action;
        Action action = Action::None;
        if (command == "showDesktop" || command == "minimize") action = Action::Minimize;
        else if (command == "restoreDesktop" || command == "restore") action = Action::Restore;
        else if (command == "cycleBack") action = Action::CycleBack;
        else if (command == "cycleForward") action = Action::CycleForward;
        else if (command == "centerWindow") action = Action::Center;
        else if (command == "expose") action = Action::Expose;
        Snap::taskGesture(nullptr, monitor, action);
        return 0;
    }
    const std::string_view shape = lua_type(lua, 3) == LUA_TSTRING ? lua_tostring(lua, 3) : "2x2";
    const Snap::Grid grid{shape == "2x2" ? 2 : 3, shape == "3x3" ? 3 : 2};
    if (shape != "2x2" && shape != "3x2" && shape != "3x3") return 0;
    for (const auto& window : Desktop::windowState()->windows()) {
        if (!validMapped(window) || std::format("{:x}", window) != address)
            continue;
        if (command == "toggleFloat") {
            (void)Config::Actions::floatWindow(Config::Actions::TOGGLE_ACTION_TOGGLE, window);
            return 0;
        }
        if (command == "togglePin") {
            (void)Config::Actions::pinWindow(Config::Actions::TOGGLE_ACTION_TOGGLE, window);
            return 0;
        }
        if (const auto frame = frameOf(window)) {
            if (command == "focus") {
                Snap::activateTask(window);
                return 0;
            }
            const auto found = std::ranges::find(Snap::actionNames, command);
            if (found != Snap::actionNames.end()) {
                const auto action = static_cast<Snap::Action>(found - Snap::actionNames.begin());
                if (action == Snap::Action::Fullscreen || action >= Snap::Action::Previous) {
                    if (const auto monitor = window->m_monitor.lock())
                        Snap::taskGesture(frame, monitor, action);
                    return 0;
                }
            }
            return applyFrameAction(frame, command, false, grid);
        }
        break;
    }
    return 0;
}

} // namespace Luna

APICALL EXPORT std::string PLUGIN_API_VERSION() { return HYPRLAND_API_VERSION; }

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE plugin) {
    using namespace Luna;
    if (std::string_view(__hyprland_api_get_hash()) != __hyprland_api_get_client_hash())
        throw std::runtime_error("Rebuild the Luna frame for this Hyprland version");
    handle = plugin;
    skin = makeUnique<Skin>(std::string(std::getenv("HOME")) + "/.config/omarchy/plugins/alextjy.luna");
    if (!HyprlandAPI::addLuaFunction(handle, "luna", "configure", Snap::configure) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "touch", Touch::configure) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "input", Sources::configure) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "inputPosition", Sources::position) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "selection", Selection::command) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "dismissMenu", dismissMenu) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "prepareTaskFocus", prepareTaskFocus) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "taskMenu", taskMenu) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "control", controlAction) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "action", menuAction))
        throw std::runtime_error("Failed to register the Luna window menu");
    if (!HyprlandAPI::addLuaFunction(handle, "luna", "taskbar", taskbar) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "anchor", anchor) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "previews", previews) ||
        !HyprlandAPI::addLuaFunction(handle, "luna", "minimize", [](lua_State*) {
            minimize(Desktop::focusState()->window());
            return 0;
        }))
        throw std::runtime_error("Failed to register the Luna taskbar");
    animations.init();
    Snap::start();
    Touch::start();
    Sources::start();
    Selection::start();
    auto& events = Event::bus()->m_events;
    layerClosed = events.layer.closed.listen([](PHLLS layer) {
        if (menuPress && menuPress->owner == layer) {
            menuPress->owner.reset();
            finishMenuPress();
        }
        if (menuLayer(layer) || layer->m_namespace == "luna-expose")
            restoreDesktopFocus(layer);
        // Also restore suspension if the shell disconnects without a final update.
        if (previewLayer(layer) && std::ranges::none_of(Desktop::viewState()->layers(), [&](const auto& other) {
                return other != layer && validMapped(other) && previewLayer(other);
            }))
            previews(nullptr);
    });
    opening = events.window.openEarly.listen([](PHLWINDOW window) { prepareArrival(window, window->m_workspace); });
    PHLWINDOWREF previous = Desktop::focusState()->window();
    focused = events.window.active.listen([previous](PHLWINDOW window, Desktop::eFocusReason reason) mutable {
        pendingStackFocus.reset();
        if (const auto old = frameOf(previous.lock())) {
            old->damageEntire();
            if (!window && reason == Desktop::FOCUS_REASON_SWITCH_TO_WINDOW_SOFT && old->window()->isBlockedByFullscreen()) {
                const PHLWORKSPACEREF workspace = old->window()->m_workspace;
                pendingStackFocus = g_pEventLoopManager->doLaterLock([previous, workspace] {
                    resumeAfterBlock(previous.lock(), workspace.lock());
                });
            }
        }
        previous = window;
        if (const auto current = frameOf(window))
            current->damageEntire();
        stackFocus(window);
    });
    // Exclusive shell surfaces can receive keyboard focus without changing
    // the compositor's remembered window.
    keyboardFocus = events.input.keyboard.focus.listen([](const auto&) {
        if (const auto frame = frameOf(Desktop::focusState()->window()))
            frame->damageEntire();
    });
    bell = events.window.bell.listen([](PHLWINDOW, Event::SCallbackInfo&) { sound("bell"); });
    moved = events.window.moveToWorkspace.listen(workspaceChanged);
    resized = events.window.fullscreen.listen(maximizeChanged);
    closed = events.window.close.listen([](PHLWINDOW window) {
        if (const auto frame = frameOf(window)) {
            frame->pendingArrival.reset();
            frame->pendingPlacement.reset();
        }
        windowTransition(window, Zoom::Kind::Close);
        pointer.grab.windowClosed(window);
        if (const auto frame = Snap::gesture.owner.lock(); frame && frame->window() == window)
            Snap::gesture.cancel();
        if (const auto frame = Snap::drag.frame.lock(); frame && frame->window() == window)
            Snap::drag.cancel();
    });
    opened = events.window.open.listen([](PHLWINDOW window) {
        attach(window);
        if (const auto frame = frameOf(window))
            finishArrival(frame);
    });
    mapped = events.window.openLate.listen([](PHLWINDOW window) { windowTransition(window, Zoom::Kind::Open); });
    rules = events.window.updateRules.listen([](PHLWINDOW window) {
        if (const auto frame = frameOf(window))
            frame->updateWindow(window);
    });
    auto refreshCaption = [](PHLWINDOW window) {
        if (const auto frame = frameOf(window))
            frame->damageEntire();
    };
    title = events.window.title.listen(refreshCaption);
    appClass = events.window.class_.listen(refreshCaption);
    motion = events.input.mouse.move.listen([](Vector2D point, Event::SCallbackInfo&) {
        if (!pointer.touch) {
            leavePanel(point);
            const bool dragging = pointer.grab.dragging();
            pointer.move(point);
            if (!dragging && pointer.grab.dragging())
                Snap::drag.update();
        }
    });
    button = events.input.mouse.button.listen([](IPointer::SButtonEvent event, Event::SCallbackInfo& info) {
        const bool press = event.state == WL_POINTER_BUTTON_STATE_PRESSED &&
            (event.button == BTN_LEFT || event.button == BTN_RIGHT || event.button == BTN_MIDDLE);
        if (press)
            beginPress(event.button, info);
        if (event.state == WL_POINTER_BUTTON_STATE_PRESSED && Snap::gesture.source != Snap::Gesture::Source::Idle)
            Snap::gesture.cancel();
        if (!info.cancelled && event.button == BTN_LEFT && event.state == WL_POINTER_BUTTON_STATE_PRESSED)
            Snap::drag.press();
        if (!info.cancelled && event.button == BTN_LEFT && event.state == WL_POINTER_BUTTON_STATE_RELEASED
            && g_layoutManager->dragController()->mode() == MBIND_MOVE)
            Snap::drag.release();
        pointer.button(event, info);
        if (press && !info.cancelled && event.button == BTN_LEFT)
            animations.press(g_pInputManager->getMouseCoordsInternal());
        if (!info.cancelled && press && !g_pInputManager->hasHeldButtons())
            focusAtPress(g_pInputManager->getMouseCoordsInternal(), false);
    });
    key = events.input.keyboard.key.listen([](IKeyboard::SKeyEvent event, Event::SCallbackInfo& info) {
        Snap::keyEvent(event, info);
        pointer.key(event, info);
    });
    touchDown = events.input.touch.down.listen([](ITouch::SDownEvent event, Event::SCallbackInfo& info) {
        pointer.touchDown(event, info);
        if (!info.cancelled && pointer.contacts.size() == 1 && pointer.contacts.contains(event.touchID))
            animations.press(pointer.touchPoint);
        Selection::touchDown(event, info);
    });
    touchMove = events.input.touch.motion.listen([](ITouch::SMotionEvent event, Event::SCallbackInfo& info) {
        pointer.touchMove(event, info);
        Selection::touchMove(event, info);
    });
    touchUp = events.input.touch.up.listen([](ITouch::SUpEvent event, Event::SCallbackInfo& info) {
        Selection::touchUp(event, info);
        if (pointer.touch == event.touchID && pointer.grab.dragging() && !info.cancelled)
            Snap::drag.release();
        if (pointer.endContact(event.touchID, event.timeMs, info.cancelled))
            info.cancelled = true;
    });
    const auto windows = Desktop::windowState()->windows();
    for (const auto& window : windows)
        attach(window);
    return {"luna-frame", "Windows XP Luna window frames, gestures and snapping", "alextjy", "1.7"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    using namespace Luna;
    layerClosed.reset();
    pendingFocus.reset();
    menuPress.reset();
    previews(nullptr);
    opening.reset();
    focused.reset();
    pendingStackFocus.reset();
    keyboardFocus.reset();
    bell.reset();
    moved.reset();
    resized.reset();
    closed.reset();
    Selection::stop();
    Sources::stop();
    Touch::stop();
    Snap::stop();
    animations.clear();
    mapped.reset();
    opened.reset();
    rules.reset();
    title.reset();
    appClass.reset();
    motion.reset();
    button.reset();
    key.reset();
    touchDown.reset();
    touchMove.reset();
    touchUp.reset();
    if (pointer.grab.dragging())
        g_layoutManager->endDragTarget();
    pointer.setHover({});
    pointer = {};
    menuFrame.reset();
    for (const auto& window : Desktop::windowState()->windows())
        if (auto frame = frameOf(window))
            HyprlandAPI::removeWindowDecoration(handle, frame.get());
    for (const auto& monitor : State::monitorState()->monitors())
        monitor->m_scheduledRecalc = true;
    skin.reset();
}
