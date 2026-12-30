#pragma once

#include "frame.hpp"
#include "interaction.hpp"

namespace pv {

// An explicit keyboard session freezes the displayed offer. Management
// never constructs one and never probes a touch.
constexpr Awake keyboardLifetime = 12000;
inline bool keyboardCurrent(Awake start, Awake current) {
    return current >= start && current - start < keyboardLifetime;
}

inline bool managementCommand(unsigned code, bool legacy) {
    if (code >= companionBase) return legacy;
    if (code >= performanceBase) return false;
    switch (static_cast<Command>(code)) {
    case Command::Identity: case Command::Rename: case Command::Help:
    case Command::Small: case Command::Large: case Command::Reduce: case Command::Normal:
    case Command::Speak: case Command::IdleTime: case Command::Goodnight:
    case Command::Mute: case Command::Examples: case Command::Pause: case Command::Resume:
    case Command::Find: case Command::Exit: return true;
    case Command::Another: return legacy;
    default: return false;
    }
}

struct MenuTouch {
    Frame shown;
    std::uint64_t support = 0;
    unsigned intent = 0;

    static unsigned intentFor(const Frame& frame) {
        if (!frame.adopted || !frame.stamp || !frame.has(PV_FLAG_TAPPABLE)) return 0;
        if (frame.has(PV_FLAG_CAN_ACCEPT)) return PV_INTENT_ACCEPT;
        return frame.has(PV_FLAG_CAN_PAT) ? PV_INTENT_PAT : 0;
    }
    MenuTouch() = default;
    MenuTouch(const Frame& frame, std::uint64_t ledge, bool visible)
        : shown(frame), support(ledge), intent(visible ? intentFor(frame) : 0) {}

    Command command() const { return intent == PV_INTENT_ACCEPT ? Command::Accept : Command::Pat; }
    bool matches(unsigned choice, const Frame& live, std::uint64_t ledge) const {
        return intent && choice == static_cast<unsigned>(id(command())) && support == ledge &&
               shown.stamp == live.stamp && intent == intentFor(live);
    }
};

inline bool showSit(const Frame& frame) {
    return frame.has(PV_FLAG_CAN_SIT) &&
           (frame.has(PV_FLAG_CAN_STAND | PV_FLAG_STANDING | PV_FLAG_TRANSITION) ||
            !frame.has(PV_FLAG_IDLE) || frame.event != PV_EVT_POSE_BASE);
}

// Retrying one preference must not clear an unrelated failed write.
struct PreferenceNotices {
    int pause = PV_PACK_OK, size = PV_PACK_OK, motion = PV_PACK_OK;

    void record(Command code, int status) {
        switch (code) {
        case Command::Pause: case Command::Resume: pause = status; break;
        case Command::Small: case Command::Large: size = status; break;
        case Command::Reduce: case Command::Normal: motion = status; break;
        default: break;
        }
    }
    const wchar_t* message() const {
        if (pause == PV_STALE_EPOCH || size == PV_STALE_EPOCH || motion == PV_STALE_EPOCH)
            return L"档案已更改，偏好未保存，请重启应用";
        if (pause == PV_STORE_BUSY || size == PV_STORE_BUSY || motion == PV_STORE_BUSY)
            return L"档案正忙，偏好未保存，请稍后重试";
        return pause || size || motion ? L"偏好未保存，请稍后重试" : nullptr;
    }
};

} // namespace pv
