#include "app.hpp"

namespace pv {
namespace {
constexpr Time visibleRecheck = 1000;
constexpr Time blockedRecheck = 60000;
using Action = PromptAction;

struct Busy {
    bool& flag;
    explicit Busy(bool& value) : flag(value) { flag = true; }
    ~Busy() { flag = false; }
};

bool permitted(unsigned gate) {
    return gate == PV_PRO_CLEAR || gate == PV_PRO_UNAVAILABLE;
}
}

void App::withdrawSpeech() {
    speech_ = safety_ = {};
    const auto token = prompt_.ticket();
    if (prompt_.window()) prompt_.close();
    if (!token) return;
    auto state = core_.proactive();
    if (state.token == token)
        core_.notify({token, PV_PRO_CANCEL, PV_PRO_UNKNOWN, 0, 0, 0, 0}, state);
}

// next_ms is relative to the time already advanced in the core. An unrelated
// repaint, hover, or shell callback must not restart a relative deadline.
void App::updateSpeech(bool refreshGate) {
    const auto previous = std::exchange(speech_, {});
    if (!frame_.adopted || preview_ || core_.transient() || exitStarted_) return;
    if (!speechEnabled_ && !refreshGate) return;
    auto state = core_.proactive();
    speechEnabled_ = canSpeak(state);
    if (!speechEnabled_) speechBlocked_ = false;
    if (prompt_.ticket() && (state.token != prompt_.ticket() || !canPresent() ||
        speechAnchor_.x != origin_.x || speechAnchor_.y != origin_.y)) withdrawSpeech();
    if (!canPresent()) {
        safety_ = {};
        return;
    }
    if (refreshGate && !state.token) {
        Busy busy(speechBusy_);
        decision(state, PV_PRO_ENV);
    }
    if (prompt_.ticket()) {
        if (!safety_.active()) safety_.set(now(), visibleRecheck);
    } else if (speechBlocked_ && (state.options & PV_PRO_IDLE)) {
        if (!safety_.active()) safety_.set(now(), blockedRecheck);
    } else safety_ = {};
    if (!speechBlocked_) {
        auto delay = state.next_ms;
        const bool held = (state.flags & PV_PRO_HELD) != 0;
        if (delay && !refreshGate && scheduledTicket_ == state.token && scheduledHold_ == held)
            delay = earlier(delay, previous.remaining(static_cast<Time>(lastTick_)));
        scheduledTicket_ = state.token;
        scheduledHold_ = held;
        speech_.set(static_cast<Time>(lastTick_), delay);
    }
}

// The UI loop is serial. Reconfirm time, support, consent and notification
// state even across the synchronous measure/paint boundary. Once shown, a
// click must never re-test idle (the click itself would revoke its evidence).
bool App::decision(PvProactiveState& state, unsigned op) {
    if (!canPresent()) return false;
    const auto token = state.token;
    const bool visible = op >= PV_PRO_SHOWN;
    if (op != PV_PRO_POLL && op != PV_PRO_ENV) {
        settleBoundary();
        if (core_.support()) {
            const bool reliable = refreshWindows();
            windows_.sampled(now());
            if (!reliable) return false;
            frame_ = core_.step();
        }
        if (screen_.scale.pixels(frame_.x) != speechAnchor_.x ||
            screen_.scale.pixels(frame_.y) != speechAnchor_.y) return false;
    }
    const auto clock = calendar();
    const bool synced = clock.reliable && core_.sync(clock, visibility_.mask());
    if (!synced) speechBlocked_ = true;
    state = core_.proactive();
    if (state.token != token || !canSpeak(state)) return false;
    const auto gate = synced ? notificationGate() : PV_PRO_UNKNOWN;
    if (!permitted(gate)) {
        speechBlocked_ = true;
        core_.notify({0, PV_PRO_ENV, gate, 0, 0, 0, 0}, state);
        return false;
    }
    speechBlocked_ = false;
    if (visible && (prompt_.ticket() != token || !prompt_.visible())) return false;
    unsigned flags = PV_PRO_READY;
    if (visible) flags |= PV_PRO_VISIBLE;
    if (op > PV_PRO_SHOWN) flags |= PV_PRO_CONTINUOUS;
    const auto idle = needsIdle(state, op, gate) ? sampleIdle() : PV_PRO_NO_SAMPLE;
    const auto hold = visible ? prompt_.hold() : 0u;
    return core_.notify({token, op, gate, flags, hold, idle, 0}, state) == PV_PACK_OK;
}

void App::deliver(PvProactiveState state) {
    const auto token = state.token;
    speechAnchor_ = origin_;
    const auto layout = promptLayout(screen_.work, screen_.scale, origin_, sprite_.width(),
                                     false, state.kind == PV_PRO_ASK);
    if (layout && prompt_.prepare({state.line_id, state.bubble, state.kind}, token, *layout) &&
        decision(state, PV_PRO_VERIFY) && state.phase == PV_PRO_VERIFIED &&
        state.token == token && prompt_.present()) {
        prompt_.assist_ = screenReader();
        if (decision(state, PV_PRO_SHOWN) && state.phase == PV_PRO_SHOWING && state.token == token)
            return;
    }
    // This covers layout failure before the view acquired its ticket too.
    if (prompt_.ticket() == token) prompt_.close();
    state = core_.proactive();
    if (state.token == token) core_.notify({token, PV_PRO_CANCEL, PV_PRO_UNKNOWN, 0, 0, 0, 0}, state);
}

void App::serviceSpeech(bool due, bool recheck) {
    if ((!due && !recheck) || !canPresent()) {
        updateSpeech();
        return;
    }
    Busy busy(speechBusy_);
    if (due) speech_ = {};
    if (recheck) safety_ = {};
    auto state = core_.proactive();
    if (prompt_.ticket()) {
        if (state.token != prompt_.ticket() || !prompt_.visible()) withdrawSpeech();
        else if (due) {
            const bool assist = screenReader();
            const auto operation = prompt_.assist_ != assist ? PV_PRO_READ : PV_PRO_EXPIRE;
            prompt_.assist_ = assist;
            if (!decision(state, operation)) withdrawSpeech();
        } else {
            const auto gate = notificationGate();
            if (!permitted(gate)) {
                speechBlocked_ = true;
                core_.notify({0, PV_PRO_ENV, gate, 0, 0, 0, 0}, state);
                withdrawSpeech();
            } else if (prompt_.assist_ != screenReader()) {
                prompt_.assist_ = !prompt_.assist_;
                if (!decision(state, PV_PRO_READ)) withdrawSpeech();
            }
        }
    } else if (!state.token) {
        const auto op = speechWake(state, speechBlocked_);
        if ((due || op == PV_PRO_ENV) && decision(state, op) &&
            op == PV_PRO_POLL && state.phase == PV_PRO_PREPARED) deliver(state);
    }
    // Showing and withdrawing can both change the animation deadline.
    step(true);
    updateSpeech();
}

void App::promptAction(Epoch epoch, Ticket token, Action action, std::optional<Point> released) {
    if (!current(epoch) || epoch != prompt_.epoch_ || !prompt_.window() || prompt_.ticket() != token || speechBusy_) return;
    if (prompt_.preview()) {
        if (action == Action::Journal) {
            openJournal(prompt_.window());
            return;
        }
        if (action == Action::Another) {
            showExample(true);
            return;
        }
        auto entry = prompt_.entry();
        if (action == Action::Accept && entry.kind == PV_PRO_ASK) {
            entry.kind = PV_PRO_REPLY;
            auto layout = prompt_.layout_;
            layout.asking = false;
            if (prompt_.prepare(entry, 0, layout) && prompt_.present()) return;
        }
        prompt_.close();
        step();
        updateSpeech();
        schedule();
        return;
    }
    Busy busy(speechBusy_);
    auto state = core_.proactive();
    if (state.token != token || !token) {
        withdrawSpeech();
    } else if (action == Action::Close) {
        withdrawSpeech();
    } else {
        const auto op = action == Action::Accept ? PV_PRO_YES :
                        action == Action::Later ? PV_PRO_LATER : PV_PRO_READ;
        const bool consumed = decision(state, op);
        if (op == PV_PRO_YES && consumed && state.phase == PV_PRO_ANSWERED &&
            state.token && state.token != token) {
            const auto layout = promptLayout(screen_.work, screen_.scale, origin_, sprite_.width(),
                                              false, false);
            const bool shown = layout &&
                prompt_.prepare({state.line_id, state.bubble, state.kind}, state.token, *layout) &&
                prompt_.present();
            if (shown && released) prompt_.resumeHover(*released);
            if (!shown || !decision(state, PV_PRO_READ)) {
                if (state.token) core_.notify({state.token, PV_PRO_CANCEL, PV_PRO_UNKNOWN, 0, 0, 0, 0}, state);
                withdrawSpeech();
            }
        } else if (!consumed || op != PV_PRO_READ) withdrawSpeech();
    }
    step(true);
    updateSpeech();
    schedule();
}

} // namespace pv
