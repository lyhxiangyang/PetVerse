#pragma once

#include "interaction.hpp"
#include "pet_core.h"
#include <array>
#include <optional>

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

// 用按下帧和物理像素中心分区。传入屏幕上的朝向，共享头文件负责镜像。
// 飞行和贴边姿势仍可拖动，在这些姿势按下的单击不能延迟到落稳后才生效。
inline std::optional<Command> touchAt(const PvFrame& f, Point local, int side) {
    if (!f.adopted || f.action == 5 || flying(f.action) || (f.action >= 12 && f.action <= 14) ||
        local.x < 0 || local.y < 0 || local.x >= side || local.y >= side) return std::nullopt;
    return static_cast<Command>(pv_touch_event(f.tile, f.facing_left,
        (local.x + .5) / side, (local.y + .5) / side));
}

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
    void shorten(Time delay) { delay_ = std::min(delay_, delay); }
    void frame(Time now, const PvFrame& before, const PvFrame& after) {
        const bool pending = before.action == after.action && before.tile == after.tile &&
                             before.facing_left == after.facing_left && after.next_ms && !due(now);
        set(now, pending ? earlier(remaining(now), after.next_ms) : after.next_ms);
    }
};

enum class PointerKind : std::uint32_t { Unavailable = 0, Nearby = 1, Far = 2 };

struct PointerSample {
    PointerKind kind = PointerKind::Unavailable;
    Vector point{};
};

inline PointerSample nearby(Point p, Area work, Scale scale, const PvFrame& f) {
    if (p.x < work.left || p.y < work.top || p.x >= work.right || p.y >= work.bottom)
        return {};
    // 先推进物理再观察。排除即将呈现的整块矩形（包括透明角），不能用
    // 上一次绘制的原点或轮廓判断，也不能把宠物自己的移动算进指针位移。
    const int left = scale.pixels(f.x), top = scale.pixels(f.y), side = scale.pixels(f.size);
    if (p.x >= left && p.x < left + side && p.y >= top && p.y < top + side) return {};
    const Vector v{scale.points(p.x), scale.points(p.y)};
    const double dx = v.x - (f.x + f.size / 2), dy = v.y - (f.y + f.size / 2);
    // 远处只报告已离开，不传递坐标。近处再次挥动无需先离开。
    if (std::hypot(dx, dy) > 4 * f.size * 5 / 6) return {PointerKind::Far, {}};
    return {PointerKind::Nearby, v};
}

// No pointer positions are kept here. The core's interval is measured from
// the last sample. A late timer takes exactly one current sample, never a replay.
class PointerWatch {
    Deadline next_;
    bool candidate_ = false;

public:
    Time remaining(Time now) const { return next_.remaining(now); }
    template<class Session>
    void clear(Session& core, PvFrame& frame) {
        next_ = {};
        if (!candidate_) return;
        candidate_ = false;
        core.pointer({});
        frame = core.step(0);
    }
    template<class Session, class Read>
    void update(Session& core, PvFrame& frame, Time now, bool allowed, Read read) {
        const Time period = allowed ? core.pointerDelay() : 0;
        if (!period) {
            clear(core, frame);
        } else if (!next_.active()) {
            next_.set(now, period);
        } else {
            next_.shorten(period); // Landing can restore fast sampling between two observations.
            if (!next_.due(now)) return;
            const auto point = read();
            core.pointer(point);
            frame = core.step(0);
            next_.set(now, core.pointerDelay());
            candidate_ = point.kind == PointerKind::Nearby && next_.active();
        }
    }
};

// Use the frame timer for all deadlines. A sleeping pet on a window still
// needs geometry updates. A sleeping pet on the floor needs no timer at all.
class WindowWatch {
    static constexpr Time airMs = 96;
    static constexpr Time supportedMs = 200;
    Time sampled_ = 0;
    bool fresh_ = false;
    bool fromWindow_ = false;

    // 跳出窗沿时，核心可先解除支撑，仍用 20 播完空中段。保留起跳前
    // 窗沿的采样时钟，直到交给 6/7 或落稳。地面起扑没有这个时钟。
    Time interval(unsigned action, bool supported) const {
        if (flying(action) || (action == 20 && (supported || fromWindow_))) return airMs;
        return supported ? supportedMs : 0;
    }

public:
    void invalidate() { fresh_ = false; }
    void sampled(Time now) { sampled_ = now; fresh_ = true; }
    bool due(Time now, unsigned action, bool supported) const {
        const auto period = interval(action, supported);
        return period && (!fresh_ || now - sampled_ >= period);
    }
    Time delay(Time now, Time next, bool supported, unsigned action) const {
        const auto period = interval(action, supported);
        if (!period) return next;
        const Time elapsed = now - sampled_;
        const Time poll = !fresh_ || elapsed >= period ? 1 : period - elapsed;
        return earlier(next, poll);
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
        // 菜单、缩放或休眠可以使快照过期，不能抹掉已离窗的起跳来源。
        fromWindow_ = core.support() || (fromWindow_ && frame.action == 20);
        if (!fromWindow_ && !flying(frame.action)) invalidate();
        return frame;
    }
};

} // namespace pv
