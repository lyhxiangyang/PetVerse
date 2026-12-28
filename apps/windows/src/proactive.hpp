#pragma once

#include "desktop.hpp"

namespace pv {

// Only the difference between two 32-bit ticks exists for this call. A
// reversed/future observation is invalid, including near a clock rollover.
inline unsigned idleBand(Time current, Time last) {
    const Time age = current - last;
    if (age > 0x7fffffffu) return PV_PRO_BAD_SAMPLE;
    return age < 20000 ? PV_PRO_ACTIVE : age <= 90000 ? PV_PRO_PAUSE : PV_PRO_AWAY;
}

inline bool canSpeak(const PvProactiveState& state) {
    return (state.flags & PV_PRO_AVAILABLE) &&
           (state.options & (PV_PRO_ON | PV_PRO_MUTED)) == PV_PRO_ON;
}

// Choose before syncing the clock. A successful retry can clear DIRTY
// during sync, but this wake must never start an idle observation.
inline unsigned speechWake(const PvProactiveState& state, bool blocked) {
    return blocked || (state.flags & PV_PRO_DIRTY) ? PV_PRO_ENV : PV_PRO_POLL;
}

inline bool needsIdle(const PvProactiveState& state, unsigned op, unsigned gate) {
    return canSpeak(state) && !(state.flags & PV_PRO_DIRTY) &&
           (state.options & PV_PRO_IDLE) && (state.flags & PV_PRO_SAMPLE) &&
           (op == PV_PRO_POLL || op == PV_PRO_VERIFY) &&
           (gate == PV_PRO_CLEAR || gate == PV_PRO_UNAVAILABLE);
}

constexpr unsigned exampleOrder[]{
    PV_BUBBLE_NOTE, PV_BUBBLE_EARS, PV_BUBBLE_CLOUD,
    PV_BUBBLE_BURST, PV_BUBBLE_NIGHT, PV_BUBBLE_MIST
};

// A different permission can also fail while muted. Only an attempted
// unmute should describe silence as the result of the failed save.
inline const wchar_t* speechSaveFailure(Command command, bool saved, unsigned requested, unsigned applied) {
    if (saved || requested == applied) return nullptr;
    return command == Command::Mute && (applied & PV_PRO_MUTED)
        ? L"未保存，仍保持静音" : L"未保存，未开启";
}

inline const wchar_t* speechPending(const PvProactiveState& state) {
    if (!(state.flags & PV_PRO_DIRTY)) return nullptr;
    return state.options != state.saved_options ? L"本次已停，设置待保存" : L"记录待保存，暂不主动说话";
}

// All coordinates are logical, relative to the top-left of the popup. The
// native children use the same geometry for hit tests, painting and reading.
struct PromptLayout {
    static constexpr int width = 320;
    static constexpr int tail = 14;
    static constexpr Area close{257, 23, 285, 51};
    static constexpr Area accept{40, 110, 156, 152};
    static constexpr Area later{164, 110, 280, 152};
    static constexpr Area another{103, 32, 217, 62};
    static constexpr Area body{38, 52, 282, 108};
    Scale scale;
    BubblePosition place;
    bool preview;
    bool asking;
    int height() const { return preview ? 206 : asking ? 180 : 136; }
    int top() const { return place.below ? tail : 0; }
    Area physical(Area rect, int shift = 0) const {
        const int y = top() + shift;
        return {scale.pixels(rect.left), scale.pixels(rect.top + y),
                scale.pixels(rect.right), scale.pixels(rect.bottom + y)};
    }
};

inline std::optional<PromptLayout> promptLayout(Area work, Scale scale, Point pet, int size,
                                               bool preview, bool asking) {
    if (!scale.dpi || size <= 0 || work.width() <= 0 || work.height() <= 0) return {};
    PromptLayout layout{scale, {}, preview, asking};
    const int w = scale.pixels(layout.width), h = scale.pixels(layout.height());
    const int center = pet.x + size / 2;
    // Do not resize the text to fit a sliver of work area, cover the pet
    // or spill onto a neighbouring monitor. The sprite has transparent feet.
    if (work.width() < w || center < work.left || center >= work.right ||
        pet.y + size / 2 < work.top || pet.y + size / 2 >= work.bottom ||
        (pet.y - work.top < h && work.bottom - pet.y - size < h)) return {};
    layout.place = placeBubble(work, pet, size, w, h, scale.pixels(42));
    return layout;
}

} // namespace pv
