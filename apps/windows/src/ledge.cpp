#include "app.hpp"

namespace pv {

bool App::formal() const {
    return !preview_ && core_.mode() == PV_OPEN_SINGLE && !core_.transient();
}

void App::bindLedge() {
    if (epoch_ && formal() && std::any_of(std::begin(ledgeEvents), std::end(ledgeEvents),
                                         [this](unsigned event) { return core_.supports(event); }))
        ledge_.enable(core_, epoch_);
}

bool App::jumpBusy() const {
    return !ledge_.enabled() || !assets_.crossesWindows || !core_.support() ||
           !frame_.adopted || frame_.paused || frame_.reduced || visibility_.hidden() ||
           changing_ || syncing_ || quitting_ || exitStarted_ || gesture_.held() || gesture_.waiting() ||
           blowing() || drum_.window() || echoBusy_ || speechBusy_ || prompt_.window() || feedback_ ||
           panel_.view() != View::Hidden || (!testing_ && GetCapture());
}

bool App::cancelJump() {
    jumpOffer_ = {};
    if (ledge_.cancel(core_)) {
        frame_ = core_.step();
        animation_ = {};
        return true;
    }
    return false;
}

void App::offerJump() {
    if (!keyboardLive() || jumpBusy() || !inMenu_ || roamReady_ || ledge_.state(core_).token) return;
    const auto binding = epoch_;
    const auto serial = menuSerial_;
    const auto start = awake();
    if (testing_) ++testPlaySamples_;
    const auto list = sampleWindows();
    if (!current(binding) || serial != menuSerial_ || !inMenu_ || !keyboardLive() || jumpBusy()) return;
    if (testing_) ++testOpens_;
    jumpOffer_ = ledge_.open(core_, list, start);
    windows_.sampled(now());
}

bool App::chooseJump(unsigned choice) {
    const auto offer = jumpOffer_;
    const auto serial = menuSerial_;
    if (!offer.accepts(epoch_, ledge_.state(core_).token, choice, awake()) ||
        !keyboardLive() || jumpBusy() || roamReady_) return false;
    if (testing_) ++testPlaySamples_;
    const auto list = sampleWindows();
    if (!current(offer.epoch) || !inMenu_ || menuSerial_ != serial ||
        offer.token != jumpOffer_.token || !keyboardLive() || jumpBusy()) return false;
    if (testing_) ++testPicks_;
    const auto accepted = ledge_.pick(core_, offer, choice, list, awake());
    windows_.sampled(now());
    return accepted;
}

Frame App::advanceWindows(Time delta) {
    // Before stepping, retain the last promised host deadline. A late
    // message or a slow capture must not give a due operation a fresh lease.
    stepDeadline_ = lastTick_ - delta + frame_.next_ms;
    const auto contact = frame_.has(PV_FLAG_CROSS_AIR) ? ledge_.state(core_).contact_ms : 0;
    return windows_.advance(core_, frame_, static_cast<Time>(lastTick_), delta,
                            [this](Sample reason) { refreshWindows(reason); }, contact);
}

bool App::refreshLedge(Sample reason) {
    const auto binding = epoch_;
    const auto request = ledge_.state(core_);
    const bool verify = reason == Sample::Verify;
    const bool corner = request.phase == PV_LEDGE_PHASE_CORNER;
    if (verify ? (!corner && request.phase != PV_LEDGE_PHASE_DUE &&
                  request.phase != PV_LEDGE_PHASE_POINT_DUE) :
                 request.phase != PV_LEDGE_PHASE_AIR) return false;
    WindowSnapshot list;
    if (reason == Sample::CrossLate || (verify && !canRoam())) list.fail();
    else list = sampleWindows(corner);
    const auto completed = awake();
    if (!current(binding) || visibility_.hidden() || syncing_) return false;
    const auto live = ledge_.state(core_);
    if (live.phase != request.phase || live.token != request.token) return false;
    if (testing_) {
        if (corner) ++testCorners_;
        else if (verify) ++testVerifies_;
        else if (reason == Sample::Cross) ++testCross_;
        if (!list.reliable()) ++testFailed_;
    }
    if (verify) {
        if (!canRoam()) list.fail();
        if (!corner) windows_.sampled(static_cast<Time>(completed));
        return ledge_.verify(core_, request, list, completed, stepDeadline_);
    }
    if (!list.reliable()) {
        ledge_.send(core_, PV_LEDGE_MISS, request.token);
        return false;
    }
    return ledge_.send(core_, PV_LEDGE_AIR, request.token, &list);
}

} // namespace pv
