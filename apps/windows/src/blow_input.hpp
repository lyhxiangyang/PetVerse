#pragma once

#include "desktop.hpp"

namespace pv {

struct BlowLayout {
    Point origin;
    int width;
    static constexpr int height = 204;
    static std::optional<BlowLayout> place(Area work, Scale scale, Point pet, int side) {
        const int h = scale.pixels(height), gap = scale.pixels(8);
        if (h > work.height()) return {};
        for (const int width : {304, 248}) {
            const int w = scale.pixels(width);
            if (w > work.width()) continue;
            auto p = work.fit(pet.x + (side - w) / 2, pet.y + (side - h) / 2, w, h);
            if (pet.y - gap - h >= work.top) p.y = std::min(pet.y - gap - h, work.bottom - h);
            else if (pet.y + side + gap + h <= work.bottom) p.y = std::max(work.top, pet.y + side + gap);
            else if (pet.x + side + gap + w <= work.right) p.x = std::max(work.left, pet.x + side + gap);
            else if (pet.x - gap - w >= work.left) p.x = std::min(pet.x - gap - w, work.right - w);
            else continue;
            return BlowLayout{p, width};
        }
        return {};
    }
};

// A round operation owns the phase and the sequence it was taken from.
// Panel dismissal is the sole exception. It carries no round authority.
struct BlowStamp {
    Epoch epoch = 0;
    Ticket token = 0;
    unsigned round = 0, phase = 0;
    Ticket sequence = 0;

    bool owns(const BlowStamp& live) const {
        return epoch && token && epoch == live.epoch && token == live.token;
    }
    bool matches(const BlowStamp& live) const {
        return owns(live) && round == live.round && phase == live.phase && sequence == live.sequence;
    }
    bool accepts(unsigned op, const PvBubbleState& s) const {
        if (token != s.token || round != s.round || phase != s.phase) return false;
        switch (op) {
        case PV_BUBBLE_FIXED: case PV_BUBBLE_BEGIN: return (s.flags & PV_BUBBLE_CAN_BLOW) != 0;
        case PV_BUBBLE_RELEASE: return phase == PV_BUBBLE_BLOWING;
        case PV_BUBBLE_WIND: return (s.flags & PV_BUBBLE_CAN_WIND) != 0;
        case PV_BUBBLE_RESET: return phase == PV_BUBBLE_BLOWING || phase == PV_BUBBLE_WAIT_WIND;
        default: return false;
        }
    }
};

inline bool localTime(Time sent, Time first, Time now) {
    return sent - first <= UINT32_MAX / 2 && now - sent <= UINT32_MAX / 2;
}

// Use only the queue's DWORD input clock for provenance. No scroll history,
// no driver heuristics and no translation into simulation time.
class WindFilter {
    Time since_ = 0;
    std::optional<Time> quiet_;
public:
    void begin(Time now) { since_ = now; }
    bool allow(bool waiting, int delta, std::optional<Time> sent, Time now) {
        if (!waiting || !delta || delta % 120 || !sent || *sent == since_ ||
            !localTime(*sent, since_, now) ||
            (quiet_ && (!localTime(*sent, *quiet_, now) || *sent - *quiet_ < 350))) {
            quiet_ = now;
            return false;
        }
        return true;
    }
};

enum class BlowSource { None, Pointer, Space, Enter };
enum class BlowKey { Blow, Wind, Close };
struct BlowPress {
    BlowSource source = BlowSource::None;
    BlowKey key = BlowKey::Blow;
    BlowStamp stamp;
    Time sent = 0;

    bool active() const { return source != BlowSource::None; }
    bool pointer() const { return source == BlowSource::Pointer; }
    bool holding() const { return active() && key == BlowKey::Blow && source != BlowSource::Enter; }
    bool mayStart(BlowSource next, BlowKey target, const PvBubbleState& s) const {
        // A genuinely fresh down is release evidence only on the same
        // focused key after the prior blow expired. Repeats are filtered
        // before this check. A pointer keeps capture until up or cancel.
        return !active() || (source == next && !pointer() && key == target &&
               target == BlowKey::Blow && stamp.token == s.token &&
               s.phase != PV_BUBBLE_BLOWING && (s.flags & PV_BUBBLE_CAN_BLOW));
    }
};

} // namespace pv
