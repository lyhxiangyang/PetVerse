#include "app.hpp"

namespace pv {
namespace {
std::optional<BlowLayout> placement(const Frame& frame, const Monitor& screen) {
    const auto scale = screen.scale;
    return BlowLayout::place(screen.work, scale, {scale.pixels(frame.x), scale.pixels(frame.y)},
                             scale.pixels(frame.size));
}

PvBubbleState readState(const Core& core, Epoch epoch) {
    PvBubbleState state{};
    require(core.bubble(epoch, 0, 0, PV_BUBBLE_STATE, state) == PV_PACK_OK &&
            (!state.token == (state.phase == PV_BUBBLE_CLOSED)) && state.phase <= PV_BUBBLE_READY &&
            state.size_permille <= 1000 && !(state.flags & ~63u), "invalid bubble state");
    return state;
}

void retire(const Core& core, BlowStamp session) {
    PvBubbleState result{};
    if (core.bubble(session.epoch, session.token, 0, PV_BUBBLE_CLOSE, result) != PV_PACK_OK) {
        // Stale dismissal is never retried against the replacement.
        require(readState(core, session.epoch).token != session.token, "bubble close failed");
    }
}
} // namespace

bool App::canOpenBlow() const {
    if (!epoch_ || !assets_.blowsBubbles || !frame_.adopted || frame_.paused ||
        visibility_.hidden() || quitting_ || syncing_ || changing_ || exitStarted_ ||
        gesture_.held() || gesture_.waiting() || speechBusy_ || echoBusy_ ||
        drum_.window() || blow_.window() || prompt_.window() ||
        panel_.view() != View::Hidden || !placement(frame_, screen_)) return false;
    const auto state = readState(core_, epoch_);
    return (state.flags & PV_BUBBLE_AVAILABLE) && (state.flags & PV_BUBBLE_CAN_OPEN);
}

// Called only by endKeyboard after retiring the jump ticket and tracking loop.
// No generic WM_COMMAND can open a new session, even on the same epoch.
bool App::openBlow(Epoch epoch, Ticket serial) {
    const auto offered = [&] {
        return current(epoch) && epoch == menuEpoch_ && serial == menuSerial_ &&
               !menuHandoff_ && !contextPress_ && !trackingPopup_ && !inMenu_ &&
               !jumpOffer_.token && keys_.finishing && keys_.serial == serial &&
               !keys_.cancelled && keysFocused() && keyboardCurrent(menuStarted_, awake()) && canOpenBlow();
    };
    if (blowBusy_ || !offered()) return false;
    blowBusy_ = true;
    const auto sample = awake();
    advanceFrame(sample, true);
    if (offered()) {
        PvBubbleState state{};
        if (testing_) ++testPlaySamples_;
        if (core_.bubble(epoch, 0, 0, PV_BUBBLE_OPEN, state) == PV_PACK_OK) {
            require(state.token && !state.round && state.phase == PV_BUBBLE_IDLE, "invalid bubble opening");
            if (!blow_.open(*this, state, *placement(frame_, screen_)) && blow_.window())
                closeBlow();
        } else (void)readState(core_, epoch);
    }
    blowBusy_ = false;
    if (current(epoch) && !quitting_) {
        animation_ = {};
        stepAt(sample);
    }
    return blow_.window() && blow_.epoch_ == epoch;
}

bool App::blowInput(BlowStamp stamp, unsigned op) {
    if (!current(stamp.epoch) || blowBusy_ || inMenu_ || syncing_ || quitting_ || exitStarted_ ||
        visibility_.hidden() || !stamp.matches(blow_.stamp()) || !stamp.accepts(op, blow_.state_) ||
        (op != PV_BUBBLE_RESET && !blow_.focused())) return false;
    blowBusy_ = true;
    const auto sample = awake();
    if (core_.support()) windows_.invalidate();
    advanceFrame(sample, true);
    bool accepted = false;
    if (current(stamp.epoch) && !quitting_ && !visibility_.hidden() && stamp.matches(blow_.stamp())) {
        ++blow_.sequence_; // spend even a refused delivery
        const auto live = readState(core_, epoch_);
        if (stamp.accepts(op, live) && placement(frame_, screen_) &&
            (op == PV_BUBBLE_RESET || blow_.focused())) {
            PvBubbleState result{};
            accepted = core_.bubble(epoch_, stamp.token, stamp.round, op, result) == PV_PACK_OK;
            if (accepted && result.phase == PV_BUBBLE_WAIT_WIND) blow_.filter_.begin(clickTime());
            // syncBlow always re-reads STATE. Never interpret cleared error
            // output as a CLOSE and never resubmit after crossing a boundary.
        }
    }
    blowBusy_ = false;
    if (current(stamp.epoch) && !quitting_) {
        animation_ = {};
        stepAt(sample);
    }
    return accepted;
}

void App::closeBlow(bool lostFocus) {
    if (!blow_.window()) return;
    const auto source = blow_.stamp();
    blow_.close(); // release local capture and disarm the HWND before any core callback
    if (!current(source.epoch) || !source.token || exitStarted_) return;
    const auto sample = awake();
    // A focus change can run synchronously *before* the pet button-down.
    // CLOSE preserves the last displayed pose for that one probe. A positive
    // step or replacing the sprite here would change the hit under the press.
    if (lostFocus && !blowBusy_) {
        retire(core_, source);
        (void)core_.step();
        dismissedBlow_ = true;
        animation_.set(static_cast<Time>(sample), 1);
        schedule();
        return;
    }
    if (!blowBusy_) {
        blowBusy_ = true;
        advanceFrame(sample, true);
        blowBusy_ = false;
    }
    if (!current(source.epoch) || exitStarted_) return;
    retire(core_, source);
    if (!blowBusy_ && !quitting_ && !syncing_) {
        animation_ = {};
        stepAt(sample);
    }
}

void App::syncBlow() {
    if (!blow_.window()) return;
    const auto session = blow_.stamp();
    if (!current(session.epoch)) {
        blow_.close();
        return;
    }
    const auto state = readState(core_, epoch_);
    const auto layout = placement(frame_, screen_);
    if (!state.token || state.token != session.token) {
        blow_.close();
    } else if (!layout || layout->width != blow_.layout_.width ||
               screen_.scale.dpi != blow_.scale_.dpi || frame_.paused) {
        blow_.close();
        retire(core_, session);
        frame_ = core_.step();
    } else {
        blow_.update(state, layout->origin);
        return;
    }
    if (setRoam(canRoam())) frame_ = core_.step();
    animation_ = {};
}
} // namespace pv
