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
    struct Stage {
        Ticket token = 0;
        Awake due = 0;
    };
    Stage point_, ready_;

    // Only a newly accepted sample or menu choice owns a new deadline.
    // Regular support checks cannot move either of the two launch gates.
    void observe(const PvLedgeState& s, unsigned op, Awake completed) {
        if (s.token != point_.token) point_ = {};
        if (s.token != ready_.token) ready_ = {};
        if (op == PV_LEDGE_SAMPLE && s.phase == PV_LEDGE_PHASE_POINT && !point_.token)
            point_ = {s.token, completed + s.contact_ms};
        if ((op == PV_LEDGE_LEFT || op == PV_LEDGE_RIGHT || op == PV_LEDGE_VERIFY) &&
            s.phase == PV_LEDGE_PHASE_READY && !ready_.token)
            ready_ = {s.token, completed + 420};
    }

    static void validate(const PvLedgeState& s) {
        const bool one = s.directions == PV_LEDGE_DIR_LEFT || s.directions == PV_LEDGE_DIR_RIGHT;
        const bool none = s.phase == PV_LEDGE_PHASE_IDLE || s.phase == PV_LEDGE_PHASE_CORNER;
        if (s.reserved || s.phase > PV_LEDGE_PHASE_POINT_DUE ||
            (!s.token != (s.phase == PV_LEDGE_PHASE_IDLE)) ||
            (none ? s.directions != 0 : s.phase == PV_LEDGE_PHASE_MENU ?
                !s.directions || s.directions > (PV_LEDGE_DIR_LEFT | PV_LEDGE_DIR_RIGHT) : !one) ||
            (s.phase == PV_LEDGE_PHASE_POINT ? !s.contact_ms || s.contact_ms > 600 :
                s.phase != PV_LEDGE_PHASE_AIR && s.contact_ms))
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
    bool send(Session& core, unsigned op, Ticket token = 0, const WindowSnapshot* list = nullptr,
              Awake completed = 0) {
        if (!enabled()) return false;
        PvLedgeState result{};
        const int status = core.ledge(epoch_, token, op, list, result);
        if (status == PV_PACK_OK) {
            validate(result);
            observe(result, op, completed);
            return true;
        }
        if (result.token || result.phase || result.directions || result.contact_ms || result.reserved ||
            (status != PV_PACK_REJECTED && status != PV_PACK_INVALID_ARG && status != PV_STALE_EPOCH))
            throw std::runtime_error("ledge command");
        if (status != PV_STALE_EPOCH) observe(state(core), PV_LEDGE_STATE, 0);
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
        if (!send(core, op, s.token, &list, now)) return false;
        const auto ready = state(core);
        if (ready.phase != PV_LEDGE_PHASE_READY || ready.token == s.token ||
            ready.directions != jumpDirection(choice)) throw std::runtime_error("ledge pick");
        return true;
    }

    template<class Session>
    bool verify(Session& core, PvLedgeState request, const WindowSnapshot& list, Awake now, Awake deadline) {
        const bool corner = request.phase == PV_LEDGE_PHASE_CORNER;
        const auto live = state(core);
        const bool point = request.phase == PV_LEDGE_PHASE_POINT_DUE;
        if ((!corner && !point && request.phase != PV_LEDGE_PHASE_DUE) ||
            request.token != live.token || request.phase != live.phase ||
            request.directions != live.directions) return false;
        const auto stage = point ? point_ : ready_;
        if (!corner) deadline = stage.due;
        if (!list.reliable() || (!corner && stage.token != request.token) ||
            (now > deadline && now - deadline > 150)) {
            send(core, PV_LEDGE_MISS, request.token);
            return false;
        }
        if (!send(core, PV_LEDGE_VERIFY, request.token, corner ? nullptr : &list, now)) return false;
        if (!corner) {
            const auto result = state(core);
            if (result.phase != (point ? PV_LEDGE_PHASE_READY : PV_LEDGE_PHASE_AIR) ||
                result.token == request.token || result.directions != request.directions)
                throw std::runtime_error("ledge verification");
        }
        return true;
    }
};

} // namespace pv
