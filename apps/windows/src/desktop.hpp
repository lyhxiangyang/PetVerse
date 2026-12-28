#pragma once

#include "interaction.hpp"
#include "pet_core.h"
#include <array>

namespace pv {

// A snapshot lives only until pv_windows has copied it. The monitor's work
// area selects candidates, but clipping would change the window's anchor.
class WindowSnapshot {
    std::array<PvWindow, 256> entries_{};
    std::uint32_t count_ = 0;

public:
    bool full() const { return count_ == entries_.size(); }
    std::uint32_t count() const { return count_; }
    const PvWindow* data() const { return count_ ? entries_.data() : nullptr; }

    void add(std::uint64_t windowId, Area rect, Area work, Scale scale) {
        if (full() || !windowId || rect.left >= rect.right || rect.top >= rect.bottom ||
            rect.right <= work.left || rect.bottom <= work.top ||
            rect.left >= work.right || rect.top >= work.bottom) return;
        entries_[count_++] = {windowId, scale.points(rect.left), scale.points(rect.top),
                              scale.points(rect.right), scale.points(rect.bottom)};
    }
};

inline bool flying(unsigned action) { return action == 6 || action == 7; }

// Use the frame timer for both deadlines. A sleeping pet on a window still
// needs geometry updates. A sleeping pet on the floor needs no timer at all.
class WindowWatch {
    static constexpr Time airMs = 96;
    static constexpr Time supportedMs = 200;
    Time sampled_ = 0;
    bool fresh_ = false;

public:
    void invalidate() { fresh_ = false; }
    void sampled(Time now) { sampled_ = now; fresh_ = true; }
    bool due(Time now, unsigned action, bool supported) const {
        if (!supported && !flying(action)) return false;
        return !fresh_ || now - sampled_ >= (supported ? supportedMs : airMs);
    }
    Time delay(Time now, Time next, bool supported) const {
        if (!supported) return next;
        const Time elapsed = now - sampled_;
        const Time poll = !fresh_ || elapsed >= supportedMs ? 1 : supportedMs - elapsed;
        return next ? std::min(next, poll) : poll;
    }

    // In flight, refresh before crossing a ledge. On a ledge, advance the
    // existing pose first. Time asleep must not become time spent falling
    // when the window vanishes. Always read a fresh frame after a snapshot.
    template<class Session, class Refresh>
    PvFrame advance(Session& core, unsigned action, Time now, Time delta, Refresh refresh) {
        if (delta && due(now, action, false)) {
            refresh();
            sampled(now);
        }
        auto frame = core.step(delta);
        if (frame.adopted && due(now, frame.action, core.support() != 0)) {
            refresh();
            sampled(now);
            frame = core.step(0);
        }
        if (!flying(frame.action) && !core.support()) invalidate();
        return frame;
    }
};

} // namespace pv
