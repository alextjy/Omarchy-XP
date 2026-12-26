#pragma once

#include "k1.h"
#include <hyprutils/animation/BezierCurve.hpp>
#include <hyprutils/math/Box.hpp>
#include <algorithm>
#include <cmath>

namespace K1::Zoom {

using Hyprutils::Math::CBox;
using Hyprutils::Math::Vector2D;

enum class Kind { Open, Close, Minimize, Restore };

inline bool arriving(Kind kind) {
    return kind == Kind::Open || kind == Kind::Restore;
}

inline auto curve(const std::array<double, 4>& points) {
    Hyprutils::Animation::CBezierCurve bezier;
    bezier.setup({Vector2D{points[0], points[1]}, Vector2D{points[2], points[3]}});
    return bezier;
}

// Project a source rectangle (including any framebuffer padding) using
// the same scale about the window's top left as the visible content.
inline CBox project(const CBox& full, const CBox& pose, const CBox& source) {
    const double scale = pose.w / full.w;
    return {pose.pos() + (source.pos() - full.pos()) * scale, source.size() * scale};
}

struct Path {
    CBox full, from, to;
    double durationMs = 0;

    Path(Kind kind, CBox window, CBox anchor, CBox previous = {}) : full(window) {
        const double scale = std::min({1., anchor.w / full.w, anchor.h / full.h});
        const auto size = full.size() * scale;
        const CBox small{anchor.middle() - size / 2, size};
        from = arriving(kind) ? small : full;
        to = arriving(kind) ? full : small;
        switch (kind) {
            case Kind::Open: durationMs = K1::openMs; break;
            case Kind::Close: durationMs = K1::closeMs; break;
            case Kind::Minimize: durationMs = K1::minimizeMs; break;
            case Kind::Restore: durationMs = K1::restoreMs; break;
        }
        if (!previous.empty()) {
            // Keep the current width and adapt to the new aspect ratio on a layout change.
            from = {previous.pos(), full.size() * (previous.w / full.w)};
            const double distance = std::max({std::abs(to.x - from.x), std::abs(to.y - from.y),
                std::abs(to.y + to.h - from.y - from.h), std::abs(to.w - from.w)});
            durationMs *= std::clamp(std::sqrt(distance / std::max(full.w, full.h)), .24, 1.);
        }
    }

    CBox sample(double elapsedMs) const {
        if (elapsedMs <= 0)
            return from;
        if (elapsedMs >= durationMs)
            return to;
        static const auto in = curve(K1::openCurve);
        static const auto out = curve(K1::closeCurve);
        const double t = (to == full ? in : out).getYForPoint(elapsedMs / durationMs);
        return {from.pos() + (to.pos() - from.pos()) * t, from.size() + (to.size() - from.size()) * t};
    }
};

} // namespace K1::Zoom
