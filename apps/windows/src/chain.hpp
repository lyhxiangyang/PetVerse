#pragma once

#include "chain_geometry.hpp"

namespace pv {

// No timer, window, or touch ticket ownership here. Watch only after a
// successful commit. The core alone determines whether it was a source,
// which part was pressed, and whether a pending press can finish the chain.
class ChainBridge {
    Epoch epoch_ = 0;
    bool watching_ = false;
    Ticket visible_ = 0;
    Awake until_ = 0;
    Time presented_ = 0;

    static bool valid(const PvChainState& s) {
        if (!s.phase) return !s.token && !s.u && !s.v && !s.mark && !s.event && !s.left_ms;
        return s.token && s.u > 0 && s.u < 1 && s.v > 0 && s.v < 1 &&
               s.mark >= PV_CHAIN_MARK_FEATHER && s.mark <= PV_CHAIN_MARK_RING &&
               (s.event == PV_EVT_CHAIN_PAIR || s.event == PV_EVT_CHAIN_REPEAT) &&
               s.left_ms && ((s.phase == PV_CHAIN_PHASE_READY && s.left_ms <= 250) ||
                             (s.phase == PV_CHAIN_PHASE_SHOWN && s.left_ms <= 6000));
    }
    template<class Session>
    bool change(Session& core, unsigned op, Ticket token, const PvFrameEx* frame, PvChainState& out) {
        if (core.chain(epoch_, token, op, frame, out) == PV_PACK_OK && valid(out)) return true;
        out = state(core); // Observe an error, never retry with a replacement token.
        return false;
    }

public:
    bool enabled() const { return epoch_ != 0; }
    bool watching() const { return watching_; }
    Ticket visible() const { return visible_; }
    void committed() { watching_ = enabled(); }
    void clear() { watching_ = false; visible_ = until_ = 0; presented_ = 0; }

    template<class Session>
    PvChainState state(Session& core) const {
        PvChainState s{};
        if (epoch_ && (core.chain(epoch_, 0, PV_CHAIN_STATE, nullptr, s) || !valid(s)))
            throw std::runtime_error("invalid chain state");
        return s;
    }
    template<class Session>
    void enable(Session& core, Epoch epoch) {
        epoch_ = epoch;
        PvChainState s{};
        if (!epoch_ || !change(core, PV_CHAIN_ENABLE, 0, nullptr, s))
            throw std::runtime_error("cannot enable chain");
    }
    template<class Session>
    void reset(Session& core) {
        clear();
        PvChainState s{};
        if (epoch_) change(core, PV_CHAIN_RESET, 0, nullptr, s);
    }
    template<class Session>
    void dismiss(Session& core, Ticket token) {
        PvChainState ignored{};
        if (token && epoch_) change(core, PV_CHAIN_DISMISS, token, nullptr, ignored);
        if (visible_ == token) clear();
    }

    Time delay(Awake now) const {
        if (!visible_) return 0;
        return now >= until_ ? 1 : static_cast<Time>(until_ - now);
    }

    // The message clock is only for rejecting input queued BEFORE display.
    // The deadline uses awake time and can only get earlier, never later.
    template<class Session>
    void beforeProbe(Session& core, Awake now, Time messageTime) {
        if (visible_ && (now >= until_ || messageTime - presented_ > UINT32_MAX / 2))
            dismiss(core, visible_);
    }

    // Called only after the body has been presented. paint() submits the
    // actual click-through layer, or draws the same DIB in a hidden test.
    // A change requires step(0) to replace the candidate's short deadline.
    template<class Session, class Paint, class Clock, class MessageClock>
    bool sync(Session& core, const Frame& frame, Awake sampled, bool allowed, Paint paint,
              Clock awake, MessageClock messageClock) {
        if (!watching_) return false;
        auto hint = state(core);
        if (!hint.token) {
            const bool removed = visible_ != 0;
            if (removed || (frame.event != PV_EVT_TOUCH_PART && !frame.has(PV_FLAG_TRANSITION))) clear();
            return removed;
        }
        const auto token = hint.token;
        const auto expires = sampled + hint.left_ms;
        if (hint.phase == PV_CHAIN_PHASE_SHOWN && visible_ == token) {
            until_ = std::min(until_, expires);
            if (allowed && awake() < until_ && paint(hint, false)) return false;
        } else if (hint.phase == PV_CHAIN_PHASE_READY && !visible_ && allowed && awake() < expires &&
                   paint(hint, true) && awake() < expires) {
            const auto displayed = frame.displayed();
            PvChainState shown{};
            if (change(core, PV_CHAIN_PRESENT, token, &displayed, shown) &&
                shown.phase == PV_CHAIN_PHASE_SHOWN && shown.token == token &&
                shown.mark == hint.mark && shown.u == hint.u && shown.v == hint.v &&
                shown.event == hint.event && shown.left_ms == 6000) {
                visible_ = token;
                until_ = std::min(awake() + 6000, sampled + shown.left_ms);
                presented_ = messageClock();
                return true;
            }
            if (shown.token != token) { clear(); return true; }
        }
        dismiss(core, token);
        clear();
        return true;
    }
};

} // namespace pv
