#include "app.hpp"

namespace pv {
namespace {
std::optional<Point> position(const Frame& frame, const Monitor& screen) {
    const auto scale = screen.scale;
    return drumPosition(screen.work, scale, {scale.pixels(frame.x), scale.pixels(frame.y)},
                        scale.pixels(frame.size));
}
}

void App::resetPlay() {
    // Only synchronous changes of the current host context come here. Old
    // panel callbacks always use the token-checked CLOSE path below.
    blow_.close();
    if (epoch_ && !changing_ && !exitStarted_) core_.resetPlay(epoch_);
    drum_.close();
    echoClosing_ = false;
}

void App::closeEcho() {
    if (drum_.window()) echoInput(drum_.epoch_, drum_.state_.token, PV_ECHO_CLOSE);
}

bool App::canOpenEcho() const {
    if (!frame_.adopted || frame_.paused || visibility_.hidden() || quitting_ || syncing_ ||
        changing_ || exitStarted_ || speechBusy_ || gesture_.held() || gesture_.waiting() ||
        blowing() || drum_.window() || panel_.view() != View::Hidden || !position(frame_, screen_)) return false;
    PvEchoState state{};
    return core_.echo(epoch_, 0, PV_ECHO_STATE, state) == PV_PACK_OK &&
           (state.flags & PV_ECHO_AVAILABLE) && (state.flags & PV_ECHO_CAN_OPEN);
}

bool App::echoInput(Epoch epoch, Ticket token, unsigned op) {
    if (!current(epoch) || !epoch || inMenu_ || syncing_ || quitting_ || exitStarted_ ||
        visibility_.hidden() || speechBusy_) return false;
    const bool opening = op == PV_ECHO_OPEN;
    if (opening) {
        if (!keys_.finishing || !keyboardLive() || token || blowing() || drum_.window() || panel_.view() != View::Hidden || gesture_.held() ||
            gesture_.waiting() || !frame_.adopted || frame_.paused) return false;
    } else if (!token || !drum_.window() || drum_.epoch_ != epoch || drum_.state_.token != token ||
               (op != PV_ECHO_CLOSE && op != PV_ECHO_TAP)) return false;
    if (echoBusy_) {
        if (op == PV_ECHO_CLOSE) echoClosing_ = true;
        return false;
    }

    echoBusy_ = true;
    if (opening) {
        cancelGroundPlay();
        resetChain();
        withdrawSpeech();
        stopFeedback();
        leaveHover();
    }
    const auto sample = awake();
    if (core_.support()) windows_.invalidate();
    advanceFrame(sample, true);
    bool accepted = false;
    if (current(epoch) && !visibility_.hidden() && !syncing_ &&
        (opening ? canOpenEcho() && !prompt_.window() && keysFocused() && keyboardCurrent(menuStarted_, awake()) : drum_.window() && drum_.state_.token == token)) {
        PvEchoState result{};
        if (testing_ && opening) ++testPlaySamples_;
        accepted = core_.echo(epoch, token, op, result) == PV_PACK_OK;
        if (opening && accepted) {
            require(result.token && result.phase == PV_ECHO_LISTENING, "invalid echo session");
            drum_.open(*this, result, *position(frame_, screen_));
        }
        // A failed TAP (e.g. locked replay) clears its out parameter. Never
        // use that as CLOSED. stepAt -> syncEcho reads the live state even
        // if both the clip and physical tile stayed the same.
    }
    if (current(epoch) && !quitting_) {
        animation_ = {};
        stepAt(sample);
    }
    echoBusy_ = false;
    if (current(epoch) && !quitting_ && canRoam() && !roamReady_) step();
    if (std::exchange(echoClosing_, false) && drum_.window() &&
        drum_.epoch_ == epoch && (opening || drum_.state_.token == token)) closeEcho();
    if (!drum_.window() && !quitting_ && current(epoch) && speechEnabled_) {
        updateSpeech();
        schedule();
    }
    return accepted;
}

void App::syncEcho() {
    if (!drum_.window()) return;
    PvEchoState state{};
    if (!current(drum_.epoch_)) {
        drum_.close();
        return;
    }
    if (core_.echo(epoch_, 0, PV_ECHO_STATE, state) != PV_PACK_OK) return;
    if (!state.token || state.token != drum_.state_.token) {
        drum_.close();
    } else if (const auto point = position(frame_, screen_)) {
        drum_.update(state, *point);
    } else {
        // The support moved and left no safe placement. This is already
        // inside the step for that geometry sample, so only read step(0).
        PvEchoState ignored{};
        if (core_.echo(epoch_, state.token, PV_ECHO_CLOSE, ignored) == PV_PACK_OK ||
            (core_.echo(epoch_, 0, PV_ECHO_STATE, state) == PV_PACK_OK && !state.token))
            drum_.close();
        frame_ = core_.step();
    }
}

} // namespace pv
