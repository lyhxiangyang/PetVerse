#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <optional>

namespace pv {

enum class Command : int {
    Pat = 1, Walk, Sit, Stand, Pause, Resume, Small, Large, Reduce, Normal, Open, Close, Find,
    Hover = 14, Leave, Run,
    HighFive = 21, Wash, Yawn, Roll, Flutter, Sneeze,
    Face = 28, Belly, Wings, Paws,
    // Native panel and tray commands must never overlap public core events.
    Rename = 40, Help, Exit, Adopt, Save, Dismiss, Greet, Affection, Joke
};

constexpr int id(Command command) { return static_cast<int>(command); }
constexpr bool performance(Command code) { return code >= Command::HighFive && code <= Command::Sneeze; }

// Only a single monitor's work area is sent to the core at a time. Both the
// absolute origin (which may be negative) and the pointer use this same scale.
struct Scale {
    unsigned dpi = 96;
    int pixels(double points) const { return static_cast<int>(std::lround(points * dpi / 96.0)); }
    double points(int pixels) const { return pixels * 96.0 / dpi; }
};

struct Point {
    int x;
    int y;
};

struct Area {
    int left;
    int top;
    int right;
    int bottom;

    int width() const { return right - left; }
    int height() const { return bottom - top; }
    Point fit(int x, int y, int w, int h) const {
        return {std::clamp(x, left, std::max(left, right - w)),
                std::clamp(y, top, std::max(top, bottom - h))};
    }
};

struct BubblePosition {
    Point origin;
    int tailX;
    bool below;
};

inline BubblePosition placeBubble(Area work, Point pet, int size, int width, int height,
                                  int margin) {
    const int center = pet.x + size / 2;
    const bool below = pet.y - work.top < height &&
                       work.bottom - pet.y - size > pet.y - work.top;
    const auto origin = work.fit(center - width / 2, below ? pet.y + size : pet.y - height,
                                 width, height);
    return {origin, std::clamp(center - origin.x, margin, width - margin), below};
}

// Millisecond deltas deliberately use unsigned subtraction, like GetMessageTime.
using Time = std::uint32_t;

struct Vector {
    double x, y;
};

class Velocity {
    struct Sample {
        Time time;
        Vector point;
    };
    std::deque<Sample> samples_;
    Time lastMotion_ = 0;

public:
    void reset(Time time, Vector point) {
        samples_ = {{time, point}};
        lastMotion_ = time;
    }
    void add(Time time, Vector point) {
        // Unsigned deltas accept GetMessageTime wraparound. A reversed clock
        // or a long gap invalidates the history on both axes.
        if (samples_.empty() || time - samples_.back().time > 100) {
            reset(time, point);
            return;
        }
        const auto last = samples_.back().point;
        if (point.x != last.x || point.y != last.y) lastMotion_ = time;
        if (time == samples_.back().time) samples_.back().point = point;
        else samples_.push_back({time, point});
        while (time - samples_.front().time > 100) samples_.pop_front();
    }
    Vector release() const {
        if (samples_.size() < 2) return {};
        const auto& first = samples_.front();
        const auto& last = samples_.back();
        const Time dt = last.time - first.time;
        // A fast drag ending in a stationary hold must fall straight down.
        if (dt < 8 || last.time - lastMotion_ >= 50) return {};
        const Vector v{(last.point.x - first.point.x) * 1000.0 / dt,
                       (last.point.y - first.point.y) * 1000.0 / dt};
        return std::isfinite(v.x) && std::isfinite(v.y) ? v : Vector{};
    }
};

struct Limits {
    Time doubleMs;
    int doubleX;
    int doubleY;
    int dragX;
    int dragY;
};

enum class Release { None, Pending, Chat, Drop };

// Windows can generate WM_MOUSEMOVE for a stationary pointer after the
// layered window moves or changes shape. Only a new pointer position can
// turn that into an entry. Repeated moves on the same pet are one visit.
class Hover {
    Point ignored_{};
    bool blocked_ = false;
    bool inside_ = false;

public:
    void ignore(Point point) {
        ignored_ = point;
        blocked_ = true;
    }
    bool enter(Point point) {
        if (inside_ || (blocked_ && ignored_.x == point.x && ignored_.y == point.y)) return false;
        blocked_ = false;
        inside_ = true;
        return true;
    }
    bool leave() {
        const bool notify = inside_;
        if (notify) blocked_ = false;
        inside_ = false;
        return notify;
    }
    bool inside() const { return inside_; }
};

class Gesture {
    bool held_ = false;
    bool dragging_ = false;
    bool waiting_ = false;
    bool second_ = false;
    Point origin_{};
    Time began_ = 0;
    Limits limits_{};
    std::optional<Command> touch_;

public:
    bool held() const { return held_; }
    bool dragging() const { return dragging_; }
    bool waiting() const { return waiting_; }
    void cancel() { *this = {}; }

    // There is no CS_DBLCLKS dependency. The second press reserves the first
    // click, but only its release opens chat. Dragging cancels the whole pair.
    std::optional<Command> down(Point p, Time now, Limits limits,
                                std::optional<Command> touch = Command::Pat) {
        second_ = waiting_ && now - began_ <= limits_.doubleMs &&
                  std::abs(p.x - origin_.x) <= limits_.doubleX &&
                  std::abs(p.y - origin_.y) <= limits_.doubleY;
        // 先取出上次独立单击的分区。下一次按下可能发生在计时器消息之前。
        const auto previous = waiting_ && !second_ ? touch_ : std::nullopt;
        touch_ = touch;
        waiting_ = false;
        held_ = true;
        dragging_ = false;
        origin_ = p;
        began_ = now;
        limits_ = limits;
        return previous;
    }
    bool move(Point p) {
        if (held_ && (std::abs(p.x - origin_.x) >= limits_.dragX ||
                      std::abs(p.y - origin_.y) >= limits_.dragY)) {
            dragging_ = true;
        }
        return dragging_;
    }
    Release up() {
        if (!held_) return Release::None;
        held_ = false;
        if (dragging_) {
            dragging_ = false;
            return Release::Drop;
        }
        if (second_) return Release::Chat;
        waiting_ = true;
        return Release::Pending;
    }
    Time delay(Time now) const {
        const auto age = now - began_;
        return age <= limits_.doubleMs ? limits_.doubleMs - age + 1 : 0;
    }
    std::optional<Command> flush(Time now) {
        if (!waiting_ || delay(now)) return std::nullopt;
        waiting_ = false;
        return touch_;
    }
};

} // namespace pv
