#pragma once

#include "interaction.hpp"
#include "frame.hpp"
#include <array>
#include <optional>

namespace pv {

// Only the current foreground window can hide the pet. Compare the visible
// frame against the whole monitor in physical pixels, including the taskbar.
struct Foreground {
    Area frame{};
    bool onMonitor = false;
    bool caption = false;
    bool maximized = false;
    bool reliable = false;

    bool fullscreen(Area monitor) const {
        return onMonitor && !caption && !maximized &&
               monitor.left < monitor.right && monitor.top < monitor.bottom &&
               frame.left <= monitor.left && frame.top <= monitor.top &&
               frame.right >= monitor.right && frame.bottom >= monitor.bottom;
    }
};

// Power and session notifications may be repeated or arrive in either order.
// A resume clears only its own reason. User pause is a separate preference.
struct Visibility {
    bool asleep = false;
    bool locked = false;
    bool displayOff = false;
    bool fullscreen = false;
    bool noScreen = false;
    bool sleeping() const { return asleep || locked || displayOff; }
    unsigned mask() const {
        // Display power often returns after the lock screen. Only the WTS
        // lock may keep a short wake-to-unlock opportunity. A missing
        // monitor remains a separate reason to suppress it.
        return (asleep ? PV_HOST_ASLEEP : 0u) | (fullscreen ? PV_HOST_FULLSCREEN : 0u) |
               (locked ? PV_HOST_LOCKED : 0u) |
               (noScreen || (displayOff && !locked) ? PV_HOST_HIDDEN : 0u);
    }
    bool hidden() const { return mask() != 0; }
};

struct Calendar {
    std::int64_t unixMs;
    std::int32_t offsetMin;
    bool reliable = true;
    bool inRange() const {
        return unixMs >= 1000 && unixMs <= 253402300799999LL && offsetMin >= -720 && offsetMin <= 840;
    }
};

// A snapshot lives only until pv_windows has copied it. The monitor's work
// area selects candidates, but clipping would change the window's anchor.
class WindowSnapshot {
    std::array<PvWindow, 256> entries_{};
    std::uint32_t count_ = 0;
    bool complete_ = true;

public:
    void fail() { complete_ = false; }
    bool reliable() const { return complete_ && !full(); }
    bool full() const { return count_ == entries_.size(); }
    std::uint32_t count() const { return count_; }
    const PvWindow* data() const { return count_ ? entries_.data() : nullptr; }

    void add(std::uint64_t windowId, Area rect, Area work, Scale scale) {
        if (!windowId || rect.left >= rect.right || rect.top >= rect.bottom) {
            fail();
            return;
        }
        if (full() || rect.right <= work.left || rect.bottom <= work.top ||
            rect.left >= work.right || rect.top >= work.bottom) return;
        for (std::uint32_t i = 0; i < count_; ++i) {
            if (entries_[i].id == windowId) {
                fail();
                return;
            }
        }
        entries_[count_++] = {windowId, scale.points(rect.left), scale.points(rect.top),
                              scale.points(rect.right), scale.points(rect.bottom)};
    }
};

inline Time earlier(Time a, Time b) { return a && b ? std::min(a, b) : a ? a : b; }

// All sources use the same wrap-safe tick clock. An intervening wake for
// another source must not restart an existing wait for the next tile.
class Deadline {
    Time start_ = 0;
    Time delay_ = 0;

public:
    bool active() const { return delay_ != 0; }
    bool due(Time now) const { return active() && now - start_ >= delay_; }
    Time remaining(Time now) const {
        if (!active()) return 0;
        return due(now) ? 1 : delay_ - (now - start_);
    }
    void set(Time now, Time delay) { start_ = now; delay_ = delay; }
    void frame(Time now, const Frame& before, const Frame& after) {
        const bool pending = before.clip == after.clip && before.physical == after.physical &&
                             before.facing_left == after.facing_left && after.next_ms && !due(now);
        set(now, pending ? earlier(remaining(now), after.next_ms) : after.next_ms);
    }
};

enum class Sample { Passive, Ground, Air, Late, Verify, Cross, CrossLate };

// Use the frame timer for all deadlines. A sleeping pet on a window still
// needs geometry updates. A sleeping pet on the floor needs no timer at all.
class WindowWatch {
    static constexpr Time airMs = 96;
    static constexpr Time supportedMs = 200;
    Time sampled_ = 0;
    Time airAge_ = 0; // core elapsed since the last *pre-step* autonomous sample
    bool fresh_ = false;
    static Time interval(bool airborne, bool supported) {
        return airborne ? airMs : supported ? supportedMs : 0;
    }

public:
    void invalidate() { fresh_ = false; airAge_ = 0; }
    void sampled(Time now) { sampled_ = now; fresh_ = true; }
    bool due(Time now, bool airborne, bool supported) const {
        const auto period = interval(airborne, supported);
        return period && (!fresh_ || now - sampled_ >= period);
    }
    Time delay(Time now, Time next, bool supported, bool airborne) const {
        const auto period = interval(airborne, supported);
        if (!period) return next;
        const Time elapsed = now - sampled_;
        const Time poll = !fresh_ || elapsed >= period ? 1 : period - elapsed;
        return earlier(next, poll);
    }

    // Autonomous flight and passive support share one timer. No polling
    // while grounded. A reply is consumed once, before the next render.
    template<class Session, class Refresh>
    Frame advance(Session& core, const Frame& before, Time now, Time delta, Refresh refresh,
                  Time contact = 0) {
        Frame frame;
        if (before.has(PV_FLAG_CROSS_AIR)) {
            // contact == 0 means no window is predicted. The lease starts
            // *before* this step, including when it crosses the contact.
            if (delta && (delta > 150 || !fresh_ || airAge_ + delta >= 80 ||
                          (contact && delta >= contact))) {
                refresh(delta > 150 ? Sample::CrossLate : Sample::Cross);
                sampled(now);
                airAge_ = 0;
            }
            frame = core.step(delta);
            if (frame.has(PV_FLAG_CROSS_AIR)) airAge_ += delta;
            else if (!core.support()) invalidate();
        } else if (before.has(PV_FLAG_ROAM_AIR)) {
            // Never backdate a new capture over a stalled step. Failed
            // replies retire the old collision target in the core too.
            if (delta && (delta > 150 || !fresh_ || airAge_ + delta >= 80)) {
                refresh(delta > 150 ? Sample::Late : Sample::Air);
                sampled(now);
                airAge_ = 0;
            }
            frame = core.step(delta);
            if (frame.has(PV_FLAG_ROAM_AIR)) airAge_ += delta;
            else if (!core.support() && !frame.has(PV_FLAG_AIRBORNE)) invalidate();
        } else {
            frame = advance(core, before.has(PV_FLAG_AIRBORNE), now, delta,
                            [&] { refresh(Sample::Passive); });
        }
        if (frame.has(PV_FLAG_LEDGE_DUE)) {
            refresh(Sample::Verify);
            frame = core.step(0);
            // The synchronous VERIFY callback records the completion
            // timestamp. Never replace it with this tick's earlier start.
            if (frame.has(PV_FLAG_CROSS_AIR)) airAge_ = 0;
        }
        if (frame.has(PV_FLAG_SCENE_DUE)) {
            refresh(Sample::Ground);
            frame = core.step(0);
            if (frame.has(PV_FLAG_ROAM_AIR)) {
                // The third ground reply doubles as the launch sample.
                sampled(now);
                airAge_ = 0;
            }
        }
        return frame;
    }

    // In flight, refresh before crossing a ledge. On a ledge, advance the
    // existing pose first. Time asleep must not become time spent falling
    // when the window vanishes. Always read a fresh frame after a snapshot.
    template<class Session, class Refresh>
    Frame advance(Session& core, bool airborne, Time now, Time delta, Refresh refresh) {
        if (delta && due(now, airborne, false)) {
            refresh();
            sampled(now);
        }
        auto frame = core.step(delta);
        // VERIFY owns the fresh support observation on a preparation
        // deadline. Never take a second ordinary snapshot on that turn.
        if (frame.adopted && !frame.has(PV_FLAG_LEDGE_DUE) && due(now, frame.has(PV_FLAG_AIRBORNE), core.support() != 0)) {
            refresh();
            sampled(now);
            frame = core.step(0);
        }
        if (!core.support() && !frame.has(PV_FLAG_AIRBORNE)) invalidate();
        return frame;
    }
};

} // namespace pv
