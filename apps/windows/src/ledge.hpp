#pragma once

#include "desktop.hpp"
#include <stdexcept>

namespace pv {

// Only TrackPopupMenuEx can return one of these choices. There is no
// pv_command equivalent and no fallback to a different direction.
inline unsigned jumpDirection(unsigned choice) {
    return choice == static_cast<unsigned>(id(Command::JumpLeft)) ? PV_LEDGE_DIR_LEFT :
           choice == static_cast<unsigned>(id(Command::JumpRight)) ? PV_LEDGE_DIR_RIGHT : 0u;
}

struct JumpOffer {
    Epoch epoch = 0;
    Ticket token = 0;
    Awake opened = 0;
    unsigned directions = 0;

    bool accepts(Epoch binding, Ticket original, unsigned choice, Awake now) const {
        return binding == epoch && token && original == token && now >= opened &&
               now - opened < 12000 && (directions & jumpDirection(choice));
    }
};

// All samples are synchronous. A callback retains the *original* ticket,
// including zero for an idle MISS. A rejected call never donates the
// replacement token to a retry.
class LedgeBridge {
    Epoch epoch_ = 0;
    Ticket preparing_ = 0;
    Awake due_ = 0;

    static void validate(const PvLedgeState& s) {
        if (s.reserved || s.phase > PV_LEDGE_PHASE_CORNER ||
            (!s.token != (s.phase == PV_LEDGE_PHASE_IDLE)) ||
            (s.directions & ~(PV_LEDGE_DIR_LEFT | PV_LEDGE_DIR_RIGHT)) ||
            (s.phase != PV_LEDGE_PHASE_AIR && s.contact_ms))
            throw std::runtime_error("invalid ledge state");
    }

public:
    bool enabled() const { return epoch_ != 0; }

    template<class Session>
    PvLedgeState state(Session& core) const {
        PvLedgeState result{};
        if (enabled() && core.ledge(epoch_, 0, PV_LEDGE_STATE, nullptr, result) != PV_PACK_OK)
            throw std::runtime_error("ledge state");
        validate(result);
        return result;
    }

    template<class Session>
    void enable(Session& core, Epoch epoch) {
        PvLedgeState result{};
        if (!epoch || core.ledge(epoch, 0, PV_LEDGE_ENABLE, nullptr, result) != PV_PACK_OK)
            throw std::runtime_error("ledge enable");
        validate(result);
        epoch_ = epoch;
    }

    template<class Session>
    bool send(Session& core, unsigned op, Ticket token = 0, const WindowSnapshot* list = nullptr) {
        if (!enabled()) return false;
        PvLedgeState result{};
        const int status = core.ledge(epoch_, token, op, list, result);
        if (status == PV_PACK_OK) {
            validate(result);
            if (result.token != preparing_) preparing_ = due_ = 0;
            return true;
        }
        if (result.token || result.phase || result.directions || result.contact_ms || result.reserved ||
            (status != PV_PACK_REJECTED && status != PV_PACK_INVALID_ARG && status != PV_STALE_EPOCH))
            throw std::runtime_error("ledge command");
        if (status != PV_STALE_EPOCH) (void)state(core);
        return false;
    }

    template<class Session>
    bool cancel(Session& core) {
        const auto s = state(core);
        return s.token && s.phase != PV_LEDGE_PHASE_AIR && send(core, PV_LEDGE_CANCEL, s.token);
    }

    template<class Session>
    JumpOffer open(Session& core, const WindowSnapshot& list, Awake start) {
        // OPEN is issued from idle. A reentrant callback during capture
        // must not apply this sample (or its failure) to a newer request.
        if (state(core).phase != PV_LEDGE_PHASE_IDLE) return {};
        if (!list.reliable()) {
            send(core, PV_LEDGE_MISS);
            return {};
        }
        if (!send(core, PV_LEDGE_OPEN, 0, &list)) return {};
        const auto s = state(core);
        if (s.phase != PV_LEDGE_PHASE_MENU || !s.directions) throw std::runtime_error("ledge offer");
        return {epoch_, s.token, start, s.directions};
    }

    template<class Session>
    bool pick(Session& core, const JumpOffer& offer, unsigned choice, const WindowSnapshot& list, Awake now) {
        const auto s = state(core);
        if (offer.epoch != epoch_ || s.phase != PV_LEDGE_PHASE_MENU || s.token != offer.token) return false;
        if (!list.reliable()) {
            send(core, PV_LEDGE_MISS, offer.token);
            return false;
        }
        if (!offer.accepts(epoch_, s.token, choice, now)) {
            send(core, PV_LEDGE_CANCEL, offer.token);
            return false;
        }
        const auto op = choice == static_cast<unsigned>(id(Command::JumpLeft)) ? PV_LEDGE_LEFT : PV_LEDGE_RIGHT;
        if (!send(core, op, s.token, &list)) return false;
        const auto ready = state(core);
        if (ready.phase != PV_LEDGE_PHASE_READY || ready.token == s.token ||
            ready.directions != jumpDirection(choice)) throw std::runtime_error("ledge pick");
        preparing_ = ready.token;
        due_ = now + 420;
        return true;
    }

    template<class Session>
    bool verify(Session& core, PvLedgeState request, const WindowSnapshot& list, Awake now, Awake deadline) {
        const bool corner = request.phase == PV_LEDGE_PHASE_CORNER;
        const auto live = state(core);
        if ((!corner && request.phase != PV_LEDGE_PHASE_DUE) ||
            request.token != live.token || request.phase != live.phase) return false;
        if (!corner) deadline = std::min(deadline, due_);
        if (!list.reliable() || (!corner && preparing_ != request.token) ||
            (now > deadline && now - deadline > 150)) {
            send(core, PV_LEDGE_MISS, request.token);
            return false;
        }
        return send(core, PV_LEDGE_VERIFY, request.token, corner ? nullptr : &list);
    }
};

} // namespace pv
