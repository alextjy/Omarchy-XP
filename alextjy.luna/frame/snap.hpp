#pragma once

#include <hyprutils/math/Box.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace Luna::Snap {

using Hyprutils::Math::CBox;
using Hyprutils::Math::Vector2D;

enum Direction { Left, Right, Up, Down, TopLeft, TopRight, BottomLeft, BottomRight, Neutral };
enum class Action {
    None, LeftHalf, RightHalf, TopHalf, BottomHalf, TopLeft, TopRight, BottomLeft, BottomRight,
    Maximize, Center, Restore, Minimize, Fullscreen, Close, Previous, Next, HideApp, CloseApp,
    CycleBack, CycleForward, Activate, Launch, Expose, Middle
};
constexpr std::array actionNames{
    "disabled", "leftHalf", "rightHalf", "topHalf", "bottomHalf", "topLeft", "topRight", "bottomLeft", "bottomRight",
    "maximize", "centerWindow", "restore", "minimize", "fullscreen", "close", "previousWorkspace", "nextWorkspace",
    "hideApp", "closeApp", "cycleBack", "cycleForward", "activateWindow", "newWindow", "expose"
};
static_assert(actionNames.size() == static_cast<size_t>(Action::Middle));
constexpr std::array directions{"Left", "Right", "Up", "Down", "TopLeft", "TopRight", "BottomLeft", "BottomRight"};
constexpr std::array defaultEdges{
    Action::LeftHalf, Action::RightHalf, Action::Maximize, Action::None,
    Action::TopLeft, Action::TopRight, Action::BottomLeft, Action::BottomRight
};
constexpr std::array gridCells{
    Action::LeftHalf, Action::RightHalf, Action::TopHalf, Action::BottomHalf,
    Action::TopLeft, Action::TopRight, Action::BottomLeft, Action::BottomRight
};

inline Direction direction(bool left, bool right, bool up, bool down) {
    if (left)
        return up ? TopLeft : down ? BottomLeft : Left;
    if (right)
        return up ? TopRight : down ? BottomRight : Right;
    return up ? Up : down ? Down : Neutral;
}

// Hit the physical monitor edges, including the strip occupied by the bar.
// A corner extends along each edge, never into the interior of the screen.
inline Direction edgeAt(const CBox& screen, Vector2D point, int distance, int corner) {
    const auto local = (point - screen.pos()).floor();
    if (local.x < 0 || local.y < 0 || local.x >= screen.w || local.y >= screen.h)
        return Neutral;
    const auto dx = std::min(local.x, screen.w - local.x - 1);
    const auto dy = std::min(local.y, screen.h - local.y - 1);
    if (std::min(dx, dy) >= distance)
        return Neutral;
    const int reach = std::max(distance, corner);
    return direction(dx < reach && local.x < screen.w / 2, dx < reach && local.x >= screen.w / 2,
                     dy < reach && local.y < screen.h / 2, dy < reach && local.y >= screen.h / 2);
}

inline Direction hotCornerAt(const CBox& screen, Vector2D point) {
    // Absolute devices can reach the exact far extent. Resolve the output
    // first so a shared edge still belongs to just one monitor.
    if (point.x == screen.x + screen.w)
        --point.x;
    if (point.y == screen.y + screen.h)
        --point.y;
    const auto edge = edgeAt(screen, point, 2, 2);
    return edge >= TopLeft ? edge : Neutral;
}

inline Direction swipe(Vector2D delta, double threshold, bool cardinal = false, Direction previous = Neutral) {
    const double x = std::abs(delta.x), y = std::abs(delta.y);
    if (!std::isfinite(x) || !std::isfinite(y) || std::hypot(x, y) < threshold)
        return Neutral;
    // Keep a small angular dead band around the last selected sector.
    // The distance threshold stays absolute, including on reversal.
    if (cardinal) {
        const double ratio = previous == Left || previous == Right ? .85 : previous == Up || previous == Down ? 1.15 : 1.;
        return x >= y * ratio ? (delta.x < 0 ? Left : Right) : (delta.y < 0 ? Up : Down);
    }
    const double ratio = previous == Neutral ? .45 : previous < TopLeft ? .53 : .37;
    return direction(delta.x < -y * ratio, delta.x > y * ratio, delta.y < -x * ratio, delta.y > x * ratio);
}

inline std::string_view pinch(double scale, double rotation, int percent, int angle, double threshold = 1) {
    if (!std::isfinite(scale) || scale <= 0 || !std::isfinite(rotation))
        return {};
    const double zoom = (scale - 1) * 100 / percent;
    const double turn = rotation / angle;
    // The scale is absolute. Include the exact threshold even when the
    // subtraction above rounds 0.9 - 1 toward zero.
    if (std::max(std::abs(turn), std::abs(zoom)) + 1e-9 < threshold)
        return {};
    if (std::abs(turn) > std::abs(zoom) + 1e-9)
        return turn > 0 ? "rotateRight" : "rotateLeft";
    return zoom > 0 ? "expand" : "contract";
}

struct Grid {
    int columns = 2, rows = 2;
};

inline bool isCell(Action action) {
    return (action >= Action::LeftHalf && action <= Action::BottomRight) || action == Action::Middle;
}

// Round the shared boundaries once. An odd pixel belongs to exactly one
// window, even on a scaled output with a negative desktop origin.
inline CBox cell(CBox work, Action action, Grid grid, int gap) {
    const bool left = action == Action::LeftHalf || action == Action::TopLeft || action == Action::BottomLeft;
    const bool right = action == Action::RightHalf || action == Action::TopRight || action == Action::BottomRight;
    const bool top = action == Action::TopHalf || action == Action::TopLeft || action == Action::TopRight;
    const bool bottom = action == Action::BottomHalf || action == Action::BottomLeft || action == Action::BottomRight;
    const auto span = [gap](double start, double size, int count, bool first, bool last) {
        if (!first && !last && count == 2)
            return std::pair{start + gap, size - 2 * gap};
        const int index = first ? 0 : last ? count - 1 : 1;
        auto boundary = [&](int n) { return std::round((size - gap) * n / count); };
        return std::pair{start + gap + boundary(index), boundary(index + 1) - boundary(index) - gap};
    };
    const auto [x, width] = span(work.x, work.w, grid.columns, left, right);
    const auto [y, height] = span(work.y, work.h, grid.rows, top, bottom);
    return {x, y, width, height};
}

inline CBox fitToWorkArea(CBox box, const CBox& work, bool center) {
    if (box.empty() || work.empty())
        return {};
    const auto size = box.size().clamp({}, work.size());
    if (center || !box.overlaps(work))
        return CBox{work.middle() - size / 2, size}.round();
    const double x = std::clamp(box.x, work.x, work.x + (work.w - size.x));
    const double y = std::clamp(box.y, work.y, work.y + (work.h - size.y));
    return CBox{x, y, size.x, size.y}.round();
}

// Leave enough of the title bar to grab the window again, even when the
// Move command is driven past the last monitor with the keyboard.
inline CBox keepCaptionAccessible(CBox box, CBox work, double caption) {
    if (box.empty() || work.empty())
        return box;
    const double handle = std::min({144., box.w, work.w});
    box.x = std::clamp(box.x, work.x - (box.w - handle), work.x + (work.w - handle));
    box.y = std::clamp(box.y, work.y, work.y + std::max(0., work.h - caption));
    return box;
}

struct Pane {
    CBox box;
    Vector2D minimum, maximum;
};

// Both halves of a T junction share a divider. Pulling the intersection
// of four panes moves both dividers. Pulling just one edge moves its pair.
inline void resizeDivider(std::span<Pane> panes, CBox requested, int gap, Direction grip = Neutral) {
    if (panes.empty())
        return;
    const auto before = panes.front().box;
    // Successive pointer samples (and arrow keys) often move just one
    // axis of a corner. Keep the original grip for the whole drag.
    const bool corner = (grip >= TopLeft && grip <= BottomRight) || (before.w != requested.w && before.h != requested.h);
    const bool left = grip == TopLeft || grip == BottomLeft || requested.x != before.x;
    const bool top = grip == TopLeft || grip == TopRight || requested.y != before.y;
    const double crossX = left ? before.x - gap : before.x + before.w;
    const double crossY = top ? before.y - gap : before.y + before.h;
    // Compute both axes from the original adjacency, even when the first
    // change will move a pane past a former corner.
    std::vector<CBox> result;
    result.reserve(panes.size());
    for (const auto& pane : panes)
        result.push_back(pane.box);
    result.front() = requested;
    const auto adjust = [&](bool vertical) {
        const auto start = [vertical](CBox box) { return vertical ? box.x : box.y; };
        const auto end = [vertical](CBox box) { return vertical ? box.x + box.w : box.y + box.h; };
        const auto length = [vertical](Vector2D size) { return vertical ? size.x : size.y; };
        const auto joined = [&](CBox a, CBox b) {
            const double from = vertical ? std::max(a.y, b.y) : std::max(a.x, b.x);
            const double to = vertical ? std::min(a.y + a.h, b.y + b.h) : std::min(a.x + a.w, b.x + b.w);
            return from < to || (corner && to == (vertical ? crossY : crossX) && from == to + gap);
        };
        const double nearDelta = start(requested) - start(before);
        const double farDelta = end(requested) - end(before);
        if ((nearDelta == 0) == (farDelta == 0))
            return;
        const double split = nearDelta ? start(before) - gap : end(before);
        std::vector<size_t> linked{0};
        std::vector<bool> visited(panes.size());
        for (size_t at = 0; at < linked.size(); ++at) {
            const auto box = panes[linked[at]].box;
            const bool leading = end(box) == split;
            for (size_t i = 1; i < panes.size(); ++i) {
                if (visited[i])
                    continue;
                const auto other = panes[i].box;
                const bool across = leading ? start(other) == split + gap : end(other) == split;
                if (across && joined(box, other)) {
                    visited[i] = true;
                    linked.push_back(i);
                }
            }
        }
        if (linked.size() == 1)
            return;
        double delta = nearDelta + farDelta;
        for (const auto i : linked) {
            const auto& pane = panes[i];
            const double size = length(pane.box.size());
            const double shrink = std::max(0., size - length(pane.minimum));
            const double grow = std::max(0., length(pane.maximum) - size);
            delta = end(pane.box) == split ? std::clamp(delta, -shrink, grow) : std::clamp(delta, -grow, shrink);
        }
        for (const auto i : linked) {
            auto& box = result[i];
            const bool leading = end(panes[i].box) == split;
            auto& origin = vertical ? box.x : box.y;
            auto& size = vertical ? box.w : box.h;
            if (leading)
                size = split + delta - origin;
            else {
                const double far = origin + size;
                origin = split + gap + delta;
                size = far - origin;
            }
        }
    };
    adjust(true);
    adjust(false);
    for (size_t i = 0; i < panes.size(); ++i)
        panes[i].box = result[i];
}

inline CBox gestureButton(Vector2D point, CBox screen, double size) {
    // Keep the pointer tip clear, including gestures on a top-edge caption.
    const double x = point.x + size + 10 <= screen.x + screen.w ? point.x + 10 : point.x - size - 10;
    const double y = point.y >= screen.y + size + 8 ? point.y - size - 8 : point.y + 18;
    return fitToWorkArea({std::round(x), std::round(y), size, size}, screen, false);
}

struct Placement {
    CBox original;
    CBox snapped;
    bool tiled = false;
};

} // namespace Luna::Snap
