#pragma once

#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <chrono>

namespace Luna {

// DrawAnimatedRects(IDANI_CAPTION) moves a single caption. Use the Win32
// AnimateWindow typical duration, measured against a monotonic clock.
constexpr auto captionDuration = std::chrono::milliseconds(200);
constexpr int animatedHeight = 25;

struct CaptionMotion {
    enum class Kind { Minimize, Restore, Resize };

    PHLWINDOWREF window;
    // The minimized workspace can have no output or belong to another
    // monitor. Keep rendering on the output that owned the task button.
    PHLMONITORREF output;
    Kind kind;
    CBox from, to, current;
    Time::steady_tp started;
    bool masked = false;
    Texture text, icon;

    void finish() {
        g_pHyprRenderer->damageBox(current);
        if (auto target = window.lock(); masked && validMapped(target)) {
            auto& alpha = target->presentation().alpha(Desktop::View::WINDOW_ALPHA_MOVE_FROM_WORKSPACE);
            if (alpha->goal() == 0.F)
                alpha->setValueAndWarp(1.F);
            g_pHyprRenderer->damageWindow(target);
        }
        masked = false;
    }

    void step(double progress) {
        g_pHyprRenderer->damageBox(current);
        current = CBox{from.pos() + (to.pos() - from.pos()) * progress,
                       from.size() + (to.size() - from.size()) * progress}.round();
        g_pHyprRenderer->damageBox(current);
    }

    void paint(Render::CRenderContext& context, PHLMONITOR monitor, const Skin& skin) {
        const auto target = window.lock();
        if (!validMapped(target) || output != monitor || current.empty())
            return;
        const auto scale = monitor->m_scale;
        Painter painter{context, current.pos() - monitor->m_position, scale, 1};
        painter.image(skin.animatedCaption, {0, 0, current.w, current.h});
        if (current.w < 24)
            return;
        painter.image(icon ? icon : skin.fallback, {4, 4, 16, 16});
        // One raster per transition. Clip it as the caption changes width.
        if (!text) {
            const auto& info = target->metadata();
            auto label = singleLine(info.title().empty() ? info.appID() : info.title());
            if (!label.empty())
                text = g_pHyprRenderer->renderText(label, CHyprColor{0xffffffff}, std::round(13 * scale), false,
                    "Trebuchet MS, Tahoma, Liberation Sans", std::max(from.w, to.w) * scale, 700);
        }
        if (text && current.w > 26) {
            CTexPassElement::SRenderData data;
            data.tex = text;
            data.box = CBox{painter.origin * scale + Vector2D{23 * scale, (current.h * scale - text->m_size.y) / 2}, text->m_size}.round();
            data.clipBox = CBox{painter.origin, current.size()}.scale(scale).round();
            g_pHyprRenderer->addPassElement(context, makeUnique<CTexPassElement>(std::move(data)));
        }
    }
};

// The taskbar sends one table per output whenever its slots change. Keep
// the rectangles on the owning frame, so closing an app retires its slot.
struct Captions {
    std::vector<CaptionMotion> motions;
    SP<CEventLoopTimer> timer;
    CHyprSignalListener render;

    void cancel(PHLWINDOW window) {
        std::erase_if(motions, [&](auto& motion) {
            if (motion.window != window)
                return false;
            motion.finish();
            return true;
        });
    }

    void tick() {
        const auto now = Time::steadyNow();
        double hz = 60;
        std::erase_if(motions, [&](auto& motion) {
            auto window = motion.window.lock();
            auto elapsed = now - motion.started;
            if (!validMapped(window) || !motion.output || elapsed >= captionDuration || g_pSessionLockManager->isSessionLocked()) {
                motion.finish();
                return true;
            }
            hz = std::max(hz, double(motion.output->m_refreshRate));
            motion.step(std::chrono::duration<double>(elapsed).count() / std::chrono::duration<double>(captionDuration).count());
            return false;
        });
        if (!motions.empty())
            timer->updateTimeout(std::chrono::microseconds(int(1000000 / hz)));
    }

    void start(PHLWINDOW window, PHLMONITOR output, CaptionMotion::Kind kind, CBox from, CBox to, const Texture& icon) {
        static auto animations = CConfigValue<Config::INTEGER>("animations:enabled");
        cancel(window);
        if (!*animations || !output || from.empty() || to.empty() || g_pSessionLockManager->isSessionLocked())
            return;
        if (!timer) {
            timer = makeShared<CEventLoopTimer>(std::nullopt, [this](auto, void*) { tick(); }, nullptr);
            g_pEventLoopManager->addTimer(timer);
            render = Event::bus()->m_events.render.stage.listen([this](Event::SRenderStageEvent event) {
                if (motions.empty() || g_pSessionLockManager->isSessionLocked())
                    return;
                for (auto& motion : motions) {
                    const auto target = motion.window.lock();
                    if (!validMapped(target) || motion.output != event.monitor)
                        continue;
                    if (event.stage == RENDER_PRE && motion.kind != CaptionMotion::Kind::Minimize && !motion.masked) {
                        // Tiling and output selection finish after the workspace event.
                        // Re-measure once the compositor knows the final destination.
                        const auto destination = destinationCaption(target);
                        if (!destination.empty())
                            motion.to = destination;
                        // Hold only the arrival alpha, never the user's active opacity.
                        auto& alpha = target->presentation().alpha(Desktop::View::WINDOW_ALPHA_MOVE_FROM_WORKSPACE);
                        if (alpha->goal() == 1.F) {
                            alpha->setValueAndWarp(0.F);
                            motion.masked = true;
                        }
                    } else if (event.stage == RENDER_LAST_MOMENT && event.context) {
                        motion.paint(event.context->get(), event.monitor, *skin);
                    }
                }
            });
        }
        motions.push_back({window, output, kind, from, to, from, Time::steadyNow(), false, nullptr, icon});
        tick();
    }

    void clear() {
        render.reset();
        if (timer) {
            g_pEventLoopManager->removeTimer(timer);
            timer.reset();
        }
        for (auto& motion : motions)
            motion.finish();
        motions.clear();
    }
};

static Captions captions;

} // namespace Luna
