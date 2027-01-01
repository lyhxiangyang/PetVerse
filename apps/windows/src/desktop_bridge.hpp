#pragma once

#include "surroundings.hpp"
#include <stdexcept>

namespace pv {

static_assert(PV_DESKTOP_API_VERSION == 1 && sizeof(PvDesktopRect) == 32);
static_assert(sizeof(PvDesktopInput) == 128 && offsetof(PvDesktopInput, front) == 8 &&
              offsetof(PvDesktopInput, flags) == 16 && offsetof(PvDesktopInput, gate) == 24 &&
              offsetof(PvDesktopInput, editor) == 32 && offsetof(PvDesktopInput, caret) == 64 &&
              offsetof(PvDesktopInput, candidate) == 96);
static_assert(sizeof(PvDesktopState) == 88 && offsetof(PvDesktopState, options) == 8 &&
              offsetof(PvDesktopState, scene) == 20 && offsetof(PvDesktopState, next_ms) == 28 &&
              offsetof(PvDesktopState, gift) == 40 && offsetof(PvDesktopState, calm) == 56 &&
              offsetof(PvDesktopState, stage) == 72 && offsetof(PvDesktopState, reserved1) == 84);

struct DeskBatch {
    WindowSnapshot windows;
    DeskSurvey survey;

    // Production deliberately has no way to supply a caret or an input
    // state. The shell permits ordinary activity but cannot certify Focus.
    std::optional<PvDesktopInput> observation(const DeskSpace& live, Awake now) const {
        if (!windows.reliable() || !survey.fresh(live, now)) return {};
        PvDesktopInput input{};
        input.flags = PV_DESK_FRESH | PV_DESK_READY;
        input.gate = PV_PRO_UNAVAILABLE;
        input.front = windows.count() ? windows.data()->id : 0;
        input.age_ms = static_cast<Time>(now - survey.began);
        return input;
    }
};

// The Rust session owns movement, mode arbitration, expiration and all
// rewards. The bridge couples each native presentation to its originating
// epoch, and schedules one wake on the existing frame clock.
class DesktopBridge {
    Epoch epoch_ = 0;
    PvDesktopState state_{};
    Awake deadline_ = 0;
    std::optional<Awake> acquired_;
    bool privacyPending_ = false;

    void record(const PvDesktopState& s, Awake tick) {
        if (s.phase > PV_DESK_ANNIVERSARY || s.scene > PV_DESK_CLOSE ||
            s.reserved0 || s.reserved1 || s.preference > PV_DESK_PLAY ||
            s.correction > PV_DESK_PLAY || s.gift > PV_DESK_LETTER ||
            (s.options & ~(PV_DESK_DEFAULT | PV_DESK_MEMORY | PV_DESK_SHARE)) ||
            ((s.options & PV_DESK_SHARE) && !(s.options & PV_DESK_MEMORY)) ||
            ((s.flags & PV_DESK_CHOICES) && !s.token) ||
            (s.token && (!s.bubble || s.bubble > 6)))
            throw std::runtime_error("desktop state");
        state_ = s;
        deadline_ = s.next_ms ? tick + s.next_ms : 0;
    }

public:
    const PvDesktopState& state() const { return state_; }
    bool enabled() const { return epoch_ != 0; }
    bool privacyPending() const { return privacyPending_; }
    bool hidden() const { return (state_.flags & PV_DESK_HIDE) != 0; }
    bool sampled() const { return acquired_.has_value(); }
    bool expired(Awake now) const {
        return acquired_ && (now < *acquired_ || now - *acquired_ >= 500);
    }
    Time remaining(Awake now) const {
        return !deadline_ ? 0 : deadline_ <= now ? 1 :
            static_cast<Time>(std::min<Awake>(deadline_ - now, UINT32_MAX));
    }
    bool due(Awake now) const { return deadline_ && now >= deadline_; }

    template<class Session>
    int issue(Session& core, Awake tick, unsigned op, const PvDesktopInput* input = nullptr,
              const WindowSnapshot* windows = nullptr) {
        if (!epoch_) return PV_PACK_REJECTED;
        PvDesktopState next{};
        const int result = core.desktop(epoch_, op, input, windows, next);
        if (result != PV_PACK_OK) {
            // Output is cleared on error. Never retry a choice or a write.
            if (op == PV_DESK_STATE || core.desktop(epoch_, PV_DESK_STATE, nullptr, nullptr, next)) {
                const bool pending = privacyPending_;
                *this = {};
                privacyPending_ = pending; // a failed read is not a successful save
                return result;
            }
        }
        // DIRTY can also belong to other desktop work. Only remember a
        // locally applied privacy change, never a refused grant or edit.
        const bool revoked = op == PV_DESK_SET &&
            ((state_.options & ~next.options) & (PV_DESK_MEMORY | PV_DESK_SHARE));
        const bool erased = op == PV_DESK_FORGET && result == PV_LIFE_STORAGE;
        record(next, tick);
        privacyPending_ = (next.flags & PV_DESK_DIRTY) && (privacyPending_ || revoked || erased);
        if (op == PV_DESK_RESET) acquired_.reset();
        return result;
    }

    template<class Session>
    void bind(Session& core, Epoch epoch, Awake tick) {
        if (!epoch || epoch_) throw std::runtime_error("desktop binding");
        epoch_ = epoch;
        if (issue(core, tick, PV_DESK_ENABLE) || !(state_.flags & PV_DESK_ENABLED))
            throw std::runtime_error("desktop enable");
    }

    template<class Session>
    bool submit(Session& core, Awake tick, const DeskBatch& batch, const DeskSpace& live, Awake now) {
        const auto input = batch.observation(live, now);
        if (live.epoch != epoch_ || !input || issue(core, tick, PV_DESK_SAMPLE, &*input, &batch.windows)) {
            issue(core, tick, PV_DESK_RESET);
            return false;
        }
        acquired_ = batch.survey.began;
        return true;
    }
};

} // namespace pv
