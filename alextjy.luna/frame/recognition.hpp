#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <utility>

namespace Luna::Snap {

// Cancellation retires the destination immediately. Only finger streams
// still own incoming events while waiting for the final lift.
struct GestureInput {
    enum class Source { Idle, Fingers, Wheel, Pinch, Keyboard };
    enum class Target { None, Window, TaskButton, EmptyBar };
    Source source = Source::Idle;
    Target target = Target::None;

    bool onBar() const {
        return target == Target::TaskButton || target == Target::EmptyBar;
    }

    void interrupt() {
        target = Target::None;
        if (source == Source::Wheel || source == Source::Keyboard)
            source = Source::Idle;
    }
};

} // namespace Luna::Snap

namespace Luna::Touch {

enum class Source { Swipe, Pinch, Scroll, Hold };
enum class Phase { Idle, Deciding, Captured, Forwarding, Cancelled };

// A scroll has a stop for each axis. Even after giving it to the client
// or cancelling it locally, keep its owner until the last stop.
struct GestureStream {
    using Clock = std::chrono::steady_clock;
    Phase phase = Phase::Idle;
    Source source = Source::Swipe;
    int axes = 0;
    uint32_t startTime = 0;
    Clock::time_point last;

    bool is(Source kind) const {
        return phase != Phase::Idle && source == kind;
    }

    bool active() const {
        return phase == Phase::Deciding || phase == Phase::Captured;
    }

    void begin(Source kind, uint32_t time, Clock::time_point now) {
        source = kind;
        phase = kind == Source::Hold ? Phase::Captured : Phase::Deciding;
        axes = 0;
        startTime = time;
        last = now;
    }

    void axis(unsigned index, double value) {
        if (value == 0)
            axes &= ~(1 << index);
        else
            axes |= 1 << index;
    }

    void decide(bool matched) {
        if (phase == Phase::Deciding)
            phase = matched ? Phase::Captured : Phase::Forwarding;
    }

    void cancel() {
        if (active())
            phase = Phase::Cancelled;
    }

    bool expired(Clock::time_point now, int timeout) const {
        return source != Source::Hold && now - last > std::chrono::milliseconds(timeout);
    }

    bool canCommit(uint32_t time, Clock::time_point now, int timeout, int holdTime) const {
        return phase == Phase::Captured && !axes && !expired(now, timeout)
            && (source != Source::Hold || time - startTime >= static_cast<uint32_t>(holdTime));
    }
};

} // namespace Luna::Touch

namespace Luna::Sources {

struct Binding {
    uint32_t key, mods, index;
    bool twice;
};

// Left and right modifiers can share one logical bit. Track physical
// releases separately and resolve the chord only after the last one.
struct Taps {
    struct Tap {
        uint32_t mask, time;
    };
    struct Match {
        Binding binding;
        bool waiting;
    };

    std::set<uint32_t> down;
    uint32_t chord = 0, start = 0;
    std::optional<Tap> first;

    std::optional<Match> update(std::span<const Binding> bindings, uint32_t code, uint32_t mod, bool press, uint32_t time) {
        if (press) {
            if (down.empty())
                start = time;
            down.insert(code);
            chord |= mod;
            return {};
        }
        if (!down.erase(code) || !down.empty())
            return {};
        const auto mask = std::exchange(chord, 0u);
        const auto previous = std::exchange(first, std::nullopt);
        if (time - start > 300)
            return {};
        for (const auto& binding : bindings) {
            if (binding.key || binding.mods != mask)
                continue;
            if (binding.twice && (!previous || previous->mask != mask || time - previous->time > 400))
                first = Tap{mask, time};
            return Match{binding, first.has_value()};
        }
        return {};
    }
};

} // namespace Luna::Sources
