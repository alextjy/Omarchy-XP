// Build with g++ -std=c++23 tests/snap.cpp -lhyprutils from the frame directory.
#include "../snap.hpp"
#include "../recognition.hpp"
#include <cassert>
#include <linux/input-event-codes.h>

using namespace Luna::Snap;

static void interruptedGestures() {
    using Source = GestureInput::Source;
    using Target = GestureInput::Target;
    for (const auto source : {Source::Fingers, Source::Pinch, Source::Wheel, Source::Keyboard}) {
        for (const auto target : {Target::Window, Target::TaskButton, Target::EmptyBar}) {
            GestureInput input{source, target};
            assert(input.onBar() == (target != Target::Window));
            input.interrupt();
            input.interrupt();
            assert(input.target == Target::None && !input.onBar());
            const bool waitForLift = source == Source::Fingers || source == Source::Pinch;
            assert(input.source == (waitForLift ? source : Source::Idle));
        }
    }
}

static void modifierTaps() {
    using namespace Luna::Sources;
    const std::array bindings{Binding{0, 1, 128, false}, Binding{0, 4, 129, true}};
    Taps taps;
    auto key = [&](uint32_t code, bool pressed, uint32_t time) {
        return taps.update(bindings, code, code == KEY_LEFTCTRL ? 4 : 1, pressed, time);
    };
    assert(!key(KEY_LEFTSHIFT, true, 0));
    assert(!key(KEY_LEFTSHIFT, true, 1));
    assert(!key(KEY_RIGHTSHIFT, true, 2));
    assert(!key(KEY_LEFTSHIFT, false, 10));
    assert(!key(KEY_LEFTSHIFT, false, 11));
    const auto shift = key(KEY_RIGHTSHIFT, false, 300);
    assert(shift && shift->binding.index == 128 && !shift->waiting);
    assert(!key(KEY_RIGHTSHIFT, false, 310));
    assert(!key(KEY_RIGHTSHIFT, true, 400));
    assert(!key(KEY_RIGHTSHIFT, false, 701));

    auto tap = [&](uint32_t time) {
        assert(!key(KEY_LEFTCTRL, true, time));
        return key(KEY_LEFTCTRL, false, time + 20);
    };
    assert(tap(800).value().waiting);
    assert(tap(1201).value().waiting);
    const auto pair = tap(1601);
    assert(pair && pair->binding.index == 129 && !pair->waiting);
    assert(tap(1700).value().waiting);
    taps = {};
    assert(tap(1800).value().waiting);
}

static void touchStreams() {
    using namespace Luna::Touch;
    using namespace std::chrono_literals;
    GestureStream stream;
    const auto start = GestureStream::Clock::now();
    auto commit = [&](int elapsed) { return stream.canCommit(100 + elapsed, start + std::chrono::milliseconds(elapsed), 800, 350); };
    assert(!stream.active() && !stream.is(Source::Swipe));
    stream.begin(Source::Swipe, 100, start);
    assert(!commit(20));
    stream.decide(true);
    assert(commit(800) && !commit(801));
    stream.cancel();
    stream.decide(true);
    assert(stream.is(Source::Swipe) && !stream.active() && !commit(30));

    // A forwarded scroll remains the client's, even across a focus change.
    stream.begin(Source::Scroll, 100, start);
    stream.axis(0, 1);
    stream.axis(1, 10);
    stream.decide(false);
    stream.cancel();
    stream.decide(true);
    stream.axis(1, 0);
    assert(stream.phase == Phase::Forwarding && stream.axes && !commit(40));
    stream.axis(0, 0);
    assert(!stream.axes && !commit(50));

    stream.begin(Source::Scroll, 100, start);
    stream.axis(0, 12);
    stream.axis(1, 4);
    stream.decide(true);
    stream.axis(0, 0);
    assert(!commit(20));
    stream.axis(1, 0);
    assert(commit(30));
    stream.begin(Source::Hold, 100, start);
    assert(!commit(349) && commit(350) && commit(1200));
    stream.cancel();
    assert(!commit(1200));
    stream.begin(Source::Pinch, 100, start);
    stream.cancel();
    stream.decide(true);
    assert(!commit(40) && !stream.is(Source::Hold));
}

static void dividers() {
    const auto pane = [](CBox box) { return Pane{box, {80, 60}, {1000, 1000}}; };
    // Three panes share a vertical divider. Start from the shorter side.
    std::array panes{pane({-200, 0, 200, 100}), pane({-200, 106, 200, 100}), pane({-406, 0, 200, 206})};
    panes[1].minimum.x = 150;
    panes[2].maximum.x = 225;
    resizeDivider(panes, {-70, 0, 70, 100}, 6);
    assert(panes[0].box == CBox(-175, 0, 175, 100));
    assert(panes[1].box == CBox(-175, 106, 175, 100));
    assert(panes[2].box == CBox(-406, 0, 225, 206));
    resizeDivider(panes, {-200, 0, 200, 100}, 6);
    assert(panes[2].box.w == 200 && panes[1].box.x == -200);

    const std::array grid{pane({0, 0, 200, 120}), pane({205, 0, 200, 120}),
                          pane({0, 125, 200, 120}), pane({205, 125, 200, 120})};
    auto pair = grid;
    resizeDivider(pair, {0, 0, 180, 120}, 5);
    assert(pair[1].box == CBox(185, 0, 220, 120));
    assert(pair[2].box == grid[2].box && pair[3].box == grid[3].box);

    auto corner = grid;
    corner[3].minimum = {185, 110};
    resizeDivider(corner, {0, 0, 250, 155}, 5);
    assert(corner[0].box == CBox(0, 0, 215, 130));
    assert(corner[1].box == CBox(220, 0, 185, 130));
    assert(corner[2].box == CBox(0, 135, 215, 110));
    assert(corner[3].box == CBox(220, 135, 185, 110));
    resizeDivider(corner, grid[0].box, 5);
    for (size_t i = 0; i < grid.size(); ++i)
        assert(corner[i].box == grid[i].box);

    // Resize from the lower-right window, first horizontally, then vertically.
    auto steps = grid;
    std::swap(steps.front(), steps.back());
    resizeDivider(steps, {190, 125, 215, 120}, 5, TopLeft);
    assert(steps[1].box.x == steps[0].box.x && steps[2].box.w == steps[3].box.w);
    resizeDivider(steps, {190, 134, 215, 111}, 5, TopLeft);
    assert(steps[2].box.y == steps[0].box.y && steps[1].box.h == steps[3].box.h);
    resizeDivider(steps, grid.back().box, 5, TopLeft);
    std::swap(steps.front(), steps.back());
    for (size_t i = 0; i < grid.size(); ++i)
        assert(steps[i].box == grid[i].box);
}

int main() {
    interruptedGestures();
    modifierTaps();
    touchStreams();
    dividers();
    // Fractional pointer positions on a display to the left of the primary.
    const CBox output{-1440, -90, 1440, 900};
    auto edge = [&](double x, double y) { return edgeAt(output, {x, y}, 8, 48); };
    assert(edge(-1440, -90) == TopLeft);
    assert(edge(-1, -90) == TopRight);
    assert(edge(-1440, 809) == BottomLeft);
    assert(edge(-1, 809) == BottomRight);
    assert(edge(-1392, -90) == Up);
    assert(edge(-1432, -82) == Neutral);
    assert(edge(-1432.1, 500) == Left);
    assert(edge(-8.1, 500) == Neutral);
    assert(edge(-8, 500) == Right);
    assert(edge(0, 500) == Neutral);
    assert(defaultEdges[edge(-980, 809)] == Action::None);
    assert(hotCornerAt(output, {-1438.1, -88.1}) == TopLeft);
    assert(hotCornerAt(output, {-1438, -90}) == Neutral);
    assert(hotCornerAt(output, {0, -90}) == TopRight);
    assert(hotCornerAt(output, {-1439.5, 810.0}) == BottomLeft);
    assert(hotCornerAt(output, {0, 810}) == BottomRight);
    assert(hotCornerAt(output, {1, 810}) == Neutral);
    assert(hotCornerAt(output, {-2, 500}) == Neutral);

    for (const double x : {-1439.75, -720., -0.5}) {
        for (const double y : {-90., -68., 209.5, 809.75}) {
            const Vector2D pointer{x, y};
            const auto icon = gestureButton(pointer, output, 21);
            assert(icon.w == 21 && icon.h == 21);
            assert(icon.x >= -1440 && icon.x + icon.w <= 0);
            assert(icon.y >= -90 && icon.y + icon.h <= 810);
            assert(!icon.containsPoint(pointer));
        }
    }

    // The bar is excluded. Even on an odd-sized output each pixel belongs
    // to one cell or to a single gap between two neighbors.
    const CBox work{-1365, -760, 1365, 725};
    for (const int gap : {0, 5, 12}) {
        const auto left = cell(work, Action::LeftHalf, {}, gap);
        const auto right = cell(work, Action::RightHalf, {}, gap);
        const auto top = cell(work, Action::TopRight, {}, gap);
        const auto bottom = cell(work, Action::BottomRight, {}, gap);
        assert(left.x == work.x + gap && right.x + right.w == -gap);
        assert(left.x + left.w + gap == right.x);
        assert(top.x == right.x && top.w == right.w);
        assert(top.y + top.h + gap == bottom.y);
        assert(bottom.y + bottom.h == work.y + work.h - gap);
        const auto column = cell(work, Action::Middle, {3, 2}, gap);
        const auto center = cell(work, Action::Middle, {3, 3}, gap);
        assert(column.h == left.h && column.x == center.x && column.w == center.w);
        assert(center.x + center.w + gap == cell(work, Action::RightHalf, {3, 3}, gap).x);
        assert(center.y + center.h + gap == cell(work, Action::BottomHalf, {3, 3}, gap).y);
    }
    const auto restored = fitToWorkArea({-160, -80, 500, 300}, work, false);
    assert(restored == CBox(-500, -335, 500, 300));
    assert(keepCaptionAccessible({900, 0, 500, 300}, work, 29) == CBox(-144, -64, 500, 300));
    assert(keepCaptionAccessible({-2000, -900, 500, 300}, work, 29) == CBox(-1721, -760, 500, 300));
    assert(keepCaptionAccessible({-160, -80, 500, 300}, work, 29) == CBox(-160, -80, 500, 300));
    assert(swipe({10, -5}, 36) == Neutral);
    assert(swipe({36, -3}, 36) == Right);
    assert(swipe({-32, 28}, 36) == BottomLeft);
    assert(swipe({32, -28}, 36) == TopRight);
    assert(swipe({40, 23}, 36, true) == Right);
    assert(swipe({40, 41}, 36, true, Right) == Right);
    assert(swipe({40, 55}, 36, true, Right) == Down);
    assert(swipe({40, 19}, 36, false, Right) == Right);
    assert(swipe({40, 19}, 36, false, BottomRight) == BottomRight);
    assert(swipe({20, 10}, 36, false, BottomRight) == Neutral);
    assert(swipe({std::nan(""), 0.}, 36) == Neutral);
    assert(pinch(.9, 0, 10, 25) == "contract");
    assert(pinch(1.3, 0, 30, 25) == "expand");
    assert(pinch(.68, -40, 30, 25) == "rotateLeft");
    assert(pinch(1.1, 25, 30, 25) == "rotateRight");
    assert(pinch(1.1, 4, 30, 25).empty());
    assert(pinch(NAN, 30, 30, 25).empty());
}
