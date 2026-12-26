#include "../qt/zoom.hpp"
#include <cassert>
#include <cmath>

int main() {
    using namespace K1::Zoom;
    const CBox window{-1624, 364, 560, 360};
    const CBox task{-1712, 892, 125, 32};
    const CBox padded{window.x - 4, window.y - 29, 568, 393};
    for (auto kind : {Kind::Open, Kind::Close, Kind::Minimize, Kind::Restore}) {
        const Path path(kind, window, task);
        const auto small = arriving(kind) ? path.from : path.to;
        assert(small.middle() == task.middle());
        assert(small.h == task.h && small.w <= task.w);
        assert(path.sample(0) == path.from);
        assert(path.sample(path.durationMs) == path.to);
        assert((arriving(kind) ? path.to : path.from) == window);
        auto previous = path.from;
        for (int tick = 1; tick <= path.durationMs; ++tick) {
            const auto frame = path.sample(tick);
            const double scale = frame.w / window.w;
            assert(scale <= 1.000001 && scale > 0);
            assert(std::abs(frame.h - window.h * scale) < 0.000001);
            assert(arriving(kind) ? frame.w >= previous.w : frame.w <= previous.w);
            const auto outer = project(window, frame, padded);
            assert(std::abs(outer.y - frame.y + 29 * scale) < 0.000001);
            assert(std::abs(outer.w - frame.w - 8 * scale) < 0.000001);
            previous = frame;
        }
    }
    const auto midpoint = Path(Kind::Minimize, window, task).sample(87);
    const Path reversed(Kind::Restore, window, task, midpoint);
    assert(std::abs(reversed.from.h - midpoint.h) < .000001);
    assert(reversed.from.pos() == midpoint.pos());
    assert(reversed.durationMs > 0 && reversed.durationMs <= K1::restoreMs);
    assert(reversed.sample(reversed.durationMs) == window);
}
