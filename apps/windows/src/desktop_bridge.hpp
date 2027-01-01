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
    struct PrivacyWrite {
        Ticket revision = 0;
        unsigned revoked = 0;
        bool cleared = false;
    } privacy_;

    void pendingPrivacy(unsigned revoked, bool erased) {
        if (!revoked && !erased) return;
        ++privacy_.revision;
        privacy_.revoked |= revoked;
        if (erased || (revoked & PV_DESK_MEMORY)) privacy_.cleared = true;
    }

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
    bool privacyPending() const { return privacy_.cleared || privacy_.revoked; }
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
        // FORGET also clears an anniversary, which is not part of the
        // three visible counters. An empty no-op returns OK even if an
        // unrelated gift is dirty. Only a storage failure needs protection.
        const bool forget = op == PV_DESK_FORGET && !input && !windows &&
            (state_.flags & PV_DESK_ENABLED) && (state_.options & PV_DESK_MEMORY);
        PvDesktopState next{};
        const int result = core.desktop(epoch_, op, input, windows, next);
        if (result != PV_PACK_OK) {
            // Output is cleared on error. Never retry a choice or a write.
            if (op == PV_DESK_STATE || core.desktop(epoch_, PV_DESK_STATE, nullptr, nullptr, next)) {
                // The ABI applies restrictive edits locally even on -9.
                // If the very first readback fails, keep only a known
                // reduction of this binding's last displayed permissions
                // or an explicit failed memory deletion.
                if (result == PV_LIFE_STORAGE && (state_.flags & PV_DESK_ENABLED)) {
                    const auto before = state_.options;
                    const auto after = op == PV_DESK_SET && input ? input->arg : before;
                    const bool revocationOnly = !(after & ~before) && !((after ^ before) & PV_DESK_DEFAULT) &&
                        (!(after & PV_DESK_SHARE) || (after & PV_DESK_MEMORY));
                    pendingPrivacy(revocationOnly ? before & ~after : 0u, forget);
                }
                const auto pending = privacy_;
                *this = {};
                privacy_ = pending; // a failed read is not a successful save
                return result;
            }
        }
        // DIRTY can also belong to other desktop work. Only remember a
        // locally applied privacy change, never a refused grant or edit.
        const auto revoked = op == PV_DESK_SET ?
            (state_.options & ~next.options) & (PV_DESK_MEMORY | PV_DESK_SHARE) : 0u;
        record(next, tick);
        if (result == PV_LIFE_STORAGE && (next.flags & PV_DESK_DIRTY)) pendingPrivacy(revoked, forget);
        if (op == PV_DESK_RESET) acquired_.reset();
        return result;
    }

    // An overdue gift can keep PENDING | DIRTY set even after life_sync
    // committed the privacy transaction. Do not attribute that debt to
    // the user. A failed read cannot establish successful recovery.
    template<class Session>
    bool syncAndRead(Session& core, Calendar clock, unsigned mask, Awake tick) {
        const auto binding = epoch_, change = privacy_.revision;
        const bool saved = core.sync(clock, mask);
        if (!binding || binding != epoch_ || issue(core, tick, PV_DESK_STATE)) return false;
        if (saved && binding == epoch_ && privacy_.revision == change && (state_.flags & PV_DESK_ENABLED) &&
            !(state_.options & privacy_.revoked) &&
            (!privacy_.cleared || !(state_.calm || state_.play || state_.correction))) {
            privacy_.cleared = false;
            privacy_.revoked = 0;
        }
        return saved;
    }

    template<class Session>
    void bind(Session& core, Epoch epoch, Awake tick) {
        if (!epoch || epoch_) throw std::runtime_error("desktop binding");
        privacy_ = {};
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
