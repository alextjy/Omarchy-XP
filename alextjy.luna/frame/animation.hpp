#pragma once

#include "zoom.hpp"
#include <hyprland/src/desktop/view/window/WindowEffectsController.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <hyprland/src/render/transformer/TransformerList.hpp>
#include <hyprutils/utils/ScopeGuard.hpp>
#include <chrono>

namespace Luna {

namespace Zoom = K1::Zoom;

struct WindowAnchor {
    PHLMONITORREF output;
    CBox local;

    CBox on(PHLMONITOR monitor) const {
        if (!monitor || output != monitor || local.empty())
            return {};
        return local.copy().translate(monitor->m_position).intersection(monitor->logicalBox());
    }
};

// Hyprland composes the live surfaces and decorations into one padded
// buffer. Reuse those pixels, changing only where the pass presents them.
struct WindowScale final : Render::IWindowTransformer {
    bool enabled = true;
    Vector2D delta;
    double factor = 1;

    bool active() const override { return enabled; }
    bool allocatesOutputBuffer() const override { return false; }

    CBox transformedExtents(const CBox& box) const override {
        return {box.pos() + delta, box.size() * factor};
    }

    Render::SWindowTransformBuffer transform(Render::CRenderContext&, const Render::SWindowTransformBuffer& input,
                                             const Render::SWindowTransformContext& context) override {
        const auto monitor = context.monitor.lock();
        if (!monitor || context.currentBox.empty())
            return input;
        const auto source = context.currentBox.copy().scale(monitor->m_scale);
        const auto pose = transformedExtents(context.currentBox).scale(monitor->m_scale);
        return {input.framebuffer, Zoom::project(source, pose, input.box), input.success};
    }
};

// The bar is a top layer. While a restored window crosses it, replay
// the live window pass above the bar, including at the very first frame.
struct OverBarPass final : IPassElement {
    Render::CRenderPass pass;
    CBox bounds;

    std::vector<UP<IPassElement>> draw(Render::CRenderContext& context) override {
        const auto state = context.saveDrawState();
        pass.render(context, context.m_data.damage);
        return {};
    }

    bool needsLiveBlur(Render::CRenderContext& context) override { return pass.needsLiveBlur(context); }
    bool needsPrecomputeBlur(Render::CRenderContext& context) override { return pass.needsPrecomputeBlur(context); }
    std::optional<CBox> boundingBox(Render::CRenderContext&) override { return bounds; }
    const char* passName() override { return "LunaOverBar"; }
    ePassElementType type() override { return EK_CUSTOM; }
};

struct WindowMotion {
    PHLWINDOWREF window;
    PHLMONITORREF output;
    PHLWORKSPACEREF workspace;
    Zoom::Kind kind;
    CBox anchor, current;
    Time::steady_tp started;
    std::optional<Zoom::Path> path;
    SP<Render::IFramebuffer> snapshot;
    UP<OverBarPass> overBar;
    UP<Hyprutils::Utils::CScopeGuard> redirect;

    void damage() const {
        if (!current.empty())
            g_pHyprRenderer->damageBox(current.copy().expand(2));
    }

    void finish() {
        damage();
        const auto target = window.lock();
        if (!target || !Zoom::arriving(kind))
            return;
        const auto& effects = target->effects().transformers();
        if (auto scale = effects->get<WindowScale>()) {
            scale->enabled = false;
            effects->removeInactive();
        }
        if (validMapped(target))
            g_pHyprRenderer->damageWindow(target);
    }

    bool visible() const {
        const auto monitor = output.lock();
        if (!monitor || !monitor->enabled() || !monitor->m_dpmsStatus || !workspace ||
            monitor->m_activeWorkspace != workspace || monitor->m_activeSpecialWorkspace)
            return false;
        if (kind == Zoom::Kind::Close)
            return true;
        const auto target = window.lock();
        if (!validMapped(target) || target->m_ruleApplicator->noAnim().valueOrDefault())
            return false;
        if (kind == Zoom::Kind::Minimize)
            return target->onSpecialWorkspace() && !target->m_ruleApplicator->noScreenShare().valueOrDefault();
        return target->m_monitor == monitor && target->m_workspace == workspace && !target->isHidden()
            && !target->isBlockedByFullscreen();
    }

    // Initialize arrivals after workspace moves and tiling have settled.
    // All coordinates stay logical until the transformer or texture pass.
    bool advance(Time::steady_tp now) {
        const auto target = window.lock();
        if (!path) {
            const auto full = target->getFullWindowBoundingBox();
            if (full.empty() || !full.overlaps(output->logicalBox()))
                return false;
            path.emplace(kind, full, anchor, current);
            started = now;
        }
        const double elapsed = std::chrono::duration<double, std::milli>(now - started).count();
        if (elapsed >= path->durationMs)
            return false;
        damage();
        current = path->sample(elapsed);
        damage();
        if (Zoom::arriving(kind)) {
            // A new drag, snap or maximize owns the actual layout immediately.
            if (target->getFullWindowBoundingBox() != path->full)
                return false;
            const auto& effects = target->effects().transformers();
            auto scale = effects->get<WindowScale>();
            if (!scale)
                scale = effects->emplace<WindowScale>();
            scale->delta = current.pos() - path->full.pos();
            scale->factor = current.w / path->full.w;
        }
        return true;
    }

    void render(Render::CRenderContext& context, PHLMONITOR monitor, eRenderStage stage) {
        if (!path || current.empty() || context.m_mode != Render::RENDER_MODE_NORMAL || context.m_renderingCapture)
            return;
        if (stage == RENDER_POST_WINDOW) {
            redirect.reset();
            return;
        }
        if (stage == RENDER_PRE_WINDOW) {
            if (kind != Zoom::Kind::Restore || context.m_data.currentWindow != window || current.inside(monitor->logicalBoxMinusReserved()))
                return;
            if (!overBar) {
                overBar = makeUnique<OverBarPass>();
                overBar->bounds = current.copy().translate(-monitor->m_position);
            }
            redirect = g_pHyprRenderer->redirectPass(context, &overBar->pass);
            return;
        }
        if (stage == RENDER_LAST_MOMENT && overBar)
            g_pHyprRenderer->addPassElement(context, std::move(overBar));
        if (!snapshot || stage != (kind == Zoom::Kind::Minimize ? RENDER_LAST_MOMENT : RENDER_POST_WINDOWS))
            return;
        // makeSnapshotFB contains only this window on a transparent canvas
        // the size of its output. Move the original canvas along with it.
        CTexPassElement::SRenderData data;
        data.tex = snapshot->getTexture();
        data.box = Zoom::project(path->full, current, monitor->logicalBox()).translate(-monitor->m_position).scale(monitor->m_scale);
        g_pHyprRenderer->addPassElement(context, makeUnique<CTexPassElement>(std::move(data)));
    }
};

struct WindowAnimations {
    struct Launch {
        WindowAnchor anchor;
        PHLWORKSPACEREF workspace;
        std::string app;
        Time::steady_tp expires;
    };

    std::vector<WindowMotion> motions;
    std::vector<Launch> launches;
    SP<CEventLoopTimer> timer;
    CHyprSignalListener render, lock, layout;

    static bool enabled() {
        static auto animations = CConfigValue<Config::INTEGER>("animations:enabled");
        return *animations && !g_pSessionLockManager->isSessionLocked();
    }

    void remember(PHLMONITOR monitor, CBox local, std::string app) {
        if (!enabled() || !monitor || !monitor->m_activeWorkspace || monitor->m_activeSpecialWorkspace || local.empty())
            return;
        const auto now = Time::steadyNow();
        std::erase_if(launches, [&](const auto& launch) {
            return launch.expires <= now || (launch.anchor.output == monitor && (launch.app.empty() || launch.app == app));
        });
        const auto lifetime = app.empty() ? std::chrono::milliseconds(900) : std::chrono::milliseconds(4000);
        launches.push_back({{monitor, local}, monitor->m_activeWorkspace, std::move(app), now + lifetime});
    }

    void press(Vector2D point) {
        const auto monitor = State::monitorState()->query().vec(point).run();
        if (monitor)
            remember(monitor, {point - monitor->m_position - Vector2D{16, 16}, {32, 32}}, {});
    }

    WindowAnchor takeLaunch(PHLWINDOW window) {
        const auto now = Time::steadyNow();
        std::erase_if(launches, [&](const auto& launch) { return launch.expires <= now; });
        auto match = launches.end();
        for (auto it = launches.begin(); it != launches.end(); ++it) {
            if (it->anchor.output != window->m_monitor || it->workspace != window->m_workspace)
                continue;
            const auto& metadata = window->metadata();
            if (!it->app.empty() && (g_ascii_strcasecmp(it->app.c_str(), metadata.appID().c_str()) == 0 ||
                g_ascii_strcasecmp(it->app.c_str(), metadata.initialAppID().c_str()) == 0)) {
                match = it;
                break;
            }
            if (it->app.empty())
                match = it;
        }
        if (match == launches.end())
            return {};
        auto result = match->anchor;
        launches.erase(match);
        return result;
    }

    CBox cancel(PHLWINDOW window) {
        CBox last;
        std::erase_if(motions, [&](auto& motion) {
            if (motion.window != window)
                return false;
            last = motion.current;
            motion.finish();
            return true;
        });
        return last;
    }

    void reset() {
        launches.clear();
        for (auto& motion : motions)
            motion.finish();
        motions.clear();
        if (timer)
            timer->updateTimeout(std::nullopt);
    }

    void onRender(const Event::SRenderStageEvent& event) {
        if (motions.empty())
            return;
        if (event.stage == RENDER_PRE) {
            if (!enabled())
                return reset();
            const auto now = Time::steadyNow();
            std::erase_if(motions, [&](auto& motion) {
                if (motion.output != event.monitor || (motion.visible() && motion.advance(now)))
                    return false;
                motion.finish();
                return true;
            });
        } else if (event.context && enabled()) {
            for (auto& motion : motions)
                if (motion.output == event.monitor)
                    motion.render(event.context->get(), event.monitor, event.stage);
        }
    }

    // Wake only outputs with an in-flight transition. The actual movement
    // is sampled at render time, so reversals start on the last drawn pose.
    void tick() {
        const auto now = Time::steadyNow();
        double hz = 60;
        std::erase_if(motions, [&](auto& motion) {
            if (!enabled() || !motion.visible() || now - motion.started > std::chrono::milliseconds(K1::restoreMs + 100)) {
                motion.finish();
                return true;
            }
            hz = std::max(hz, double(motion.output->m_refreshRate));
            motion.damage();
            return false;
        });
        if (!motions.empty())
            timer->updateTimeout(std::chrono::microseconds(int(1000000 / hz)));
    }

    void start(PHLWINDOW window, PHLMONITOR output, Zoom::Kind kind, CBox anchor) {
        const auto last = cancel(window);
        if (!enabled() || !output || !output->m_dpmsStatus || !window->m_workspace || anchor.empty() ||
            window->isHidden() || window->backend().traits().overrideRedirect || window->m_ruleApplicator->noAnim().valueOrDefault())
            return;
        const auto workspace = kind == Zoom::Kind::Minimize ? output->m_activeWorkspace : window->m_workspace;
        WindowMotion motion{window, output, workspace, kind, anchor, last, Time::steadyNow()};
        if (!Zoom::arriving(kind)) {
            if (!motion.visible() || window->m_ruleApplicator->noScreenShare().valueOrDefault() ||
                (kind == Zoom::Kind::Minimize && !window->presentation().movingFromMonitor()))
                return;
            const auto full = window->getFullWindowBoundingBox();
            if (full.empty() || !full.overlaps(output->logicalBox()))
                return;
            // moveToWorkspace has assigned the hidden workspace, but the
            // window still owns its original monitor, geometry and buffers.
            // Allow just this synchronous window-only snapshot to render.
            const auto destination = window->m_workspace;
            const bool forced = std::exchange(destination->m_forceRendering, true);
            const Hyprutils::Utils::CScopeGuard restore{[destination, forced] { destination->m_forceRendering = forced; }};
            motion.snapshot = g_pHyprRenderer->makeSnapshotFB(window);
            if (!motion.snapshot || !motion.snapshot->getTexture())
                return;
            motion.path.emplace(kind, full, anchor, last);
            motion.current = motion.path->from;
            motion.started = Time::steadyNow();
        }
        motions.push_back(std::move(motion));
        g_pHyprRenderer->damageWindow(window, true);
        timer->updateTimeout(std::chrono::milliseconds(16));
    }

    void init() {
        timer = makeShared<CEventLoopTimer>(std::nullopt, [this](auto, void*) { tick(); }, nullptr);
        g_pEventLoopManager->addTimer(timer);
        render = Event::bus()->m_events.render.stage.listen([this](const auto& event) { onRender(event); });
        lock = g_pSessionLockManager->m_events.lock.listen([this] { reset(); });
        layout = Event::bus()->m_events.monitor.layoutChanged.listen([this] { reset(); });
    }

    void clear() {
        reset();
        render.reset();
        lock.reset();
        layout.reset();
        if (timer)
            g_pEventLoopManager->removeTimer(timer);
        timer.reset();
    }
};

static WindowAnimations animations;

} // namespace Luna
