#pragma once

#include "companion_art.hpp"

namespace pv {

constexpr unsigned bodyGames = PV_COMPANION_BUBBLE | PV_COMPANION_RHYTHM;

inline bool offering(unsigned phase) {
    return phase == PV_COMPANION_PHASE_BUBBLE_OFFER || phase == PV_COMPANION_PHASE_RHYTHM_OFFER;
}
inline bool listening(unsigned phase) { return phase == PV_COMPANION_PHASE_RHYTHM_LISTEN; }
inline bool holdingOffer(unsigned phase) {
    return phase == PV_COMPANION_PHASE_BUBBLE_HELD || phase == PV_COMPANION_PHASE_RHYTHM_HELD;
}
inline bool showsCue(unsigned phase) { return offering(phase) || holdingOffer(phase) || listening(phase); }

// Return an upper bound only. The core independently checks direct bindings
// and prior Ledge opt-in. Neither ground game requires travel or part zones.
template<class Session>
unsigned companionOptions(const Session& core, bool ledge, bool supported, Time doubleMs) {
    const auto direct = [&](unsigned event) { return core.capability(event) == PV_CAP_DIRECT; };
    unsigned options = 0;
    if (ledge && direct(PV_EVT_CROSS_POINT) && direct(PV_EVT_CROSS_READY) &&
        direct(PV_EVT_CROSS_AIR) && direct(PV_EVT_CROSS_LAND) &&
        (direct(PV_EVT_ROAM_FLY_READY) || direct(PV_EVT_ROAM_HOP_READY)))
        options |= PV_COMPANION_CROSS;
    if (!supported || !doubleMs || doubleMs > 2000 || !core.supports(PV_EVT_TOUCH_PAT)) return options;
    if (direct(PV_EVT_BUBBLE_LIFT) && direct(PV_EVT_BUBBLE_POP)) options |= PV_COMPANION_BUBBLE;
    if (direct(PV_EVT_ECHO_FIRST) && direct(PV_EVT_ECHO_SECOND) && direct(PV_EVT_ECHO_THIRD))
        options |= PV_COMPANION_RHYTHM;
    return options;
}

// The displayed token belongs to one successfully painted layer. A repaint
// may shorten its lifetime but cannot grant a fresh deadline or accept an
// input already queued during DEMO or the preceding beat.
struct PlayCue {
    Ticket token = 0;
    unsigned phase = 0;
    Awake until = 0;
    Time presented = 0;

    void show(const PvCompanionState& s, Awake sampled, Time messageClock) {
        const auto end = sampled + s.left_ms;
        if (token == s.token && phase == s.phase) until = std::min(until, end);
        else *this = {s.token, s.phase, end, messageClock};
    }
    bool accepts(const PvCompanionState& s, Awake last, Awake now, Time sent, Time clock) const {
        return token && token == s.token && phase == s.phase && now < until && now >= last &&
               now - last <= 100 && clock - presented <= UINT32_MAX / 2 && localTime(sent, presented, clock);
    }
};

struct PlayPress {
    Epoch epoch = 0;
    Ticket token = 0, ticket = 0;
    unsigned phase = 0;
    Awake began = 0, confirm = 0;
    Time message = 0, doubleMs = 0;
    bool leftCircle = false;
    bool beat() const { return listening(phase); }
    bool matches(Epoch binding, const PvCompanionState& s, Ticket current) const {
        return ticket && ticket == current && epoch == binding && token == s.token && phase == s.phase;
    }
    bool expired(Awake now) const { return !beat() && !confirm && now - began > 600; }
    Time delay(Awake now) const {
        if (!ticket || beat()) return 0;
        const auto wake = confirm ? confirm : began + 601;
        return now < wake ? static_cast<Time>(wake - now) : 1;
    }
};

class GroundPlay {
    Epoch epoch_ = 0;
    unsigned enabled_ = 0;

    static void validate(const PvCompanionState& s, bool pressed = false) {
        if ((s.enabled & ~(bodyGames | PV_COMPANION_CROSS)) ||
            s.phase > PV_COMPANION_PHASE_RHYTHM_REPLY || s.count > 3 ||
            ((s.ticket != 0) != pressed) || (!s.phase != !s.token) ||
            (!s.phase && (s.left_ms || s.count)) ||
            (s.phase && !(s.enabled & (s.phase < PV_COMPANION_PHASE_RHYTHM_DEMO ?
                                       PV_COMPANION_BUBBLE : PV_COMPANION_RHYTHM))) ||
            (listening(s.phase) && (s.count >= 3 || !s.left_ms || s.left_ms > 3000)) ||
            (offering(s.phase) && (!s.left_ms || s.left_ms >
                (s.phase == PV_COMPANION_PHASE_BUBBLE_OFFER ? 4000u : 4500u))))
            throw std::runtime_error("invalid companion state");
    }

public:
    PlayCue cue;
    PlayPress press;
    unsigned phase = 0;
    unsigned enabled() const { return enabled_; }
    bool active() const { return phase != 0; }

    template<class Session>
    void enable(Session& core, Epoch epoch, unsigned options) {
        PvCompanionState result{};
        if (!epoch || epoch_ || core.companion(epoch, 0, PV_COMPANION_ENABLE, options,
                                                nullptr, 0, 0, result) != PV_PACK_OK ||
            (result.enabled & ~options) || result.phase) throw std::runtime_error("companion enable");
        validate(result);
        epoch_ = epoch;
        enabled_ = result.enabled;
    }
    template<class Session>
    PvCompanionState state(Session& core) const {
        PvCompanionState s{};
        if (epoch_ && (core.companion(epoch_, 0, PV_COMPANION_STATE, 0, nullptr, 0, 0, s) ||
                       s.enabled != enabled_)) throw std::runtime_error("companion state");
        validate(s);
        return s;
    }
    template<class Session>
    void cancel(Session& core, Ticket original) {
        if (original) {
            PvCompanionState out{};
            const auto status = core.companion(epoch_, original, PV_COMPANION_CANCEL, 0, nullptr, 0, 0, out);
            if (status != PV_PACK_OK && status != PV_PACK_REJECTED && status != PV_STALE_EPOCH)
                throw std::runtime_error("companion cancel");
            validate(out);
        }
        cue = {};
        press = {};
        phase = 0;
    }
    template<class Session>
    Ticket begin(Session& core, const PvCompanionState& shown, const Frame& frame,
                 Point local, int side, Awake last, Awake now, Time sent, Time clock, Time doubleMs) {
        if (press.ticket || !cue.accepts(shown, last, now, sent, clock) ||
            !doubleMs || doubleMs > 2000 || frame.event != PV_EVT_POSE_BASE ||
            !frame.has(PV_FLAG_TAPPABLE) || frame.has(PV_FLAG_TRANSITION) ||
            side <= 0 || local.x < 0 || local.y < 0 || local.x >= side || local.y >= side) return 0;
        const bool beat = listening(shown.phase);
        const companion_art::Body body{side, frame.size, frame.facing_left != 0};
        if (beat ? !body.inside(local) : !offering(shown.phase)) return 0;
        const auto displayed = frame.displayed();
        PvCompanionState out{};
        const auto status = core.companion(epoch_, shown.token, PV_COMPANION_PRESS, beat ? 0 : doubleMs,
                                           &displayed, (local.x + .5) / side, (local.y + .5) / side, out);
        if (status != PV_PACK_OK) {
            if (status != PV_PACK_REJECTED && status != PV_STALE_EPOCH && status != PV_PACK_INVALID_ARG)
                throw std::runtime_error("companion press");
            return 0;
        }
        validate(out, true);
        if (out.enabled != enabled_ || out.phase != (beat ? shown.phase : shown.phase + 1) ||
            (beat && out.token != shown.token)) throw std::runtime_error("companion receipt");
        phase = out.phase;
        press = {epoch_, out.token, out.ticket, out.phase, now, 0, sent, doubleMs};
        return out.ticket;
    }
};

} // namespace pv
