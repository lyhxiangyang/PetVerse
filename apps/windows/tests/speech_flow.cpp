#include "prompt.hpp"

namespace pv {
namespace {
using Action = PromptAction;
}

void PromptTest::advance(Time ms) {
    app.testTime_ += ms;
    app.testCalendar_.unixMs += ms;
    // Drive the same one-shot deadline as GetMessage, including stopped
    // animation. A missing wake cannot be fixed by sending a fake WM_TIMER.
    app.serviceTimer();
    app.check();
}

void PromptTest::enable() {
    if (!app.frame_.reduced) menu(Command::Reduce);
    menu(Command::Speak);
    require(!app.testSignals_.reads && !app.speech_.active(), "idle was implicitly granted");
    menu(Command::IdleTime);
    require(app.speech_.active() && !app.testSignals_.reads && app.nextWake(app.now()) == 180000,
            "first proactive deadline");
}

void PromptTest::waitForDisplay() {
    for (int n = 0; n < 200 && !app.prompt_.window(); ++n) {
        const auto delay = app.nextWake(app.now());
        require(delay != 0, "no proactive wake");
        advance(delay);
    }
    const auto state = app.core_.proactive();
    require(state.phase == PV_PRO_SHOWING && state.token && app.prompt_.ticket() == state.token &&
            app.prompt_.entry().line_id == state.line_id && !app.prompt_.preview(),
            "scheduled speech was not acknowledged");
    checkControls();
}

std::wstring PromptTest::doubleClick() {
    const auto at = MAKELPARAM(app.sprite_.width() / 2, app.sprite_.height() * 2 / 3);
    for (int i = 0; i < 2; ++i) {
        SendMessageW(app.pet_, WM_LBUTTONDOWN, MK_LBUTTON, at);
        require(app.gesture_.held() && !app.prompt_.window() && (i || app.gesture_.ticket()),
                "body press lost its ticket or retained speech");
        SendMessageW(app.pet_, WM_LBUTTONUP, 0, at);
    }
    const auto window = app.panel_.window();
    require(app.panel_.view() == View::Chat && window && !IsWindowVisible(window),
            "double-click failed after speech");
    const auto button = GetDlgItem(window, id(Command::Greet));
    SendMessageW(window, WM_COMMAND, MAKEWPARAM(id(Command::Greet), BN_CLICKED), reinterpret_cast<LPARAM>(button));
    auto reply = app.panel_.text();
    require(button && !reply.empty() && reply != app.assets_.welcome, "missing legacy reply");
    SendMessageW(window, WM_CLOSE, 0, 0);
    app.check();
    return reply;
}

void PromptTest::accept() {
    enable();
    const auto focus = GetFocus(); // this hidden UI thread only
    advance(179999);
    require(!app.prompt_.window() && !app.testSignals_.reads, "early proactive delivery");
    advance(1);
    waitForDisplay();
    const auto before = app.core_.proactive();
    const auto life = app.core_.life();
    const auto clip = app.frame_.clip;
    const auto window = app.prompt_.window();
    const auto oldButton = child(Action::Accept);
    const auto reads = app.testSignals_.reads;
    require(before.kind == PV_PRO_ASK && reads == 2 && focus == GetFocus(), "poll/verify or activation");
    app.testSignals_.idleMs = 0; // the local click must not invalidate this invitation
    click(Action::Accept);
    const auto after = app.core_.proactive();
    const auto replied = app.core_.life();
    const auto action = app.frame_.clip;
    proof.focusKept = focus == GetFocus() && !app.prompt_.focused_;
    require(proof.focusKept && window == app.prompt_.window() && after.phase == PV_PRO_ANSWERED &&
            after.kind == PV_PRO_REPLY && after.line_id == before.line_id && after.token != before.token &&
            after.remaining_ms == 6000 && action != clip && !app.feedback_ && life.mood == replied.mood &&
            life.calm_habit == replied.calm_habit && life.play_habit == replied.play_habit &&
            life.reward_left_ms == replied.reward_left_ms && reads == app.testSignals_.reads,
            "answer did not swap tickets, changed focus/reward or sampled again");
    save(folder / L"accept.png");
    app.promptAction(app.epoch_, before.token, Action::Accept);
    SendMessageW(window, WM_COMMAND, MAKEWPARAM(static_cast<int>(Action::Accept), BN_CLICKED),
                 reinterpret_cast<LPARAM>(oldButton));
    require(app.core_.proactive().token == after.token && app.frame_.clip == action &&
            !IsWindow(oldButton), "stale invitation callback reached the reply");
    const auto tracking = app.prompt_.hovered_;
    require(tracking && (after.flags & PV_PRO_HELD) && (app.prompt_.hold() & PV_PRO_HOVER),
            "stationary pointer lost on affirmative reply");
    advance(7100);
    require(app.prompt_.visible() && app.core_.proactive().remaining_ms == 6000,
            "stationary pointer did not pause reply reading");
    SendMessageW(tracking, WM_MOUSELEAVE, 0, 0);
    require(!app.prompt_.hold(), "reply still held after leaving replacement control");
    advance(5999);
    require(app.core_.proactive().remaining_ms == 1 && app.prompt_.visible(), "early reply dismissal");
    advance(1);
    proof.replyOnce = !app.prompt_.window() && !IsWindow(window) && app.frame_.clip == clip &&
                      !app.core_.proactive().missed && !app.safety_.active() && reads == app.testSignals_.reads;
    require(proof.replyOnce, "reply timer, action or missed count");
    proof.idle += reads;
}

void PromptTest::pause() {
    enable();
    waitForDisplay();
    const auto body = child(Action::Body);
    const auto button = child(Action::Accept);
    advance(10000);
    SendMessageW(body, WM_MOUSEMOVE, 0, MAKELPARAM(18, 12));
    SendMessageW(button, WM_SETFOCUS, 0, 0);
    SendMessageW(body, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(18, 12));
    app.testSignals_.reading = true;
    advance(1000);
    require(app.prompt_.hold() == (PV_PRO_HOVER | PV_PRO_FOCUS | PV_PRO_PRESS | PV_PRO_ASSIST),
            "reading reasons did not compose");
    SendMessageW(body, WM_MOUSELEAVE, 0, 0);
    SendMessageW(button, WM_KILLFOCUS, 0, 0);
    advance(5000);
    SendMessageW(body, WM_LBUTTONUP, 0, MAKELPARAM(18, 12));
    require(app.prompt_.hold() == PV_PRO_ASSIST && app.core_.proactive().remaining_ms == 5000,
            "assistive hold lost");
    advance(3000);
    app.testSignals_.reading = false;
    advance(1000);
    require(!app.prompt_.hold() && app.core_.proactive().remaining_ms == 5000, "reading elapsed during hold");
    advance(4999);
    require(app.prompt_.visible() && !app.core_.proactive().missed, "paused reading expired early");
    advance(1);
    proof.pausedReading = !app.prompt_.window() && app.core_.proactive().missed == 1;
    require(proof.pausedReading, "reading did not resume");
}

void PromptTest::sequence() {
    enable();
    proof.intervals[0] = app.core_.proactive().interval_ms;
    Time previous = app.now();
    for (unsigned i = 0; i < 3; ++i) {
        waitForDisplay();
        const auto shown = app.now();
        const auto state = app.core_.proactive();
        require(i == 0 || shown - previous >= 3600000, "delivery before one-hour cooldown");
        require(state.kind == (i == 1 ? PV_PRO_SAY : PV_PRO_ASK), "unexpected fixed invitation sequence");
        previous = shown;
        const auto index = state.kind == PV_PRO_ASK ? 1u : 0u;
        require(state.remaining_ms > 1, "missing reading duration");
        advance(state.remaining_ms - 1);
        require(app.prompt_.visible() && app.core_.proactive().missed == state.missed, "early missed reply");
        advance(1);
        require(!app.prompt_.window(), "complete invitation did not expire");
        proof.durations[index] = app.now() - shown;
        proof.missed[i] = app.core_.proactive().missed;
    }
    proof.intervals[1] = app.core_.proactive().interval_ms;
    require(proof.missed[0] == 1 && proof.missed[1] == 1 && proof.missed[2] == 2 &&
            proof.durations[0] == 6000 && proof.durations[1] == 15000 &&
            proof.intervals[0] == 3600000 && proof.intervals[1] == 10800000,
            "incorrect unanswered history");
}

void PromptTest::interruption() {
    enable();
    waitForDisplay();
    const auto window = app.prompt_.window();
    const auto button = child(Action::Accept);
    const auto samples = app.testSignals_.reads;
    // Deliver the session edge at exactly the expiry timestamp, before
    // dispatching the stale WM_TIMER that was coalesced with it.
    app.testTime_ += 15000;
    app.testCalendar_.unixMs += 15000;
    SendMessageW(app.pet_, WM_WTSSESSION_CHANGE, WTS_SESSION_LOCK, 0);
    SendMessageW(app.pet_, WM_TIMER, app.timerId(tickTimer), 0);
    advance(5000);
    proof.hidden = !IsWindow(window) && !IsWindow(button) && !app.prompt_.window() &&
                   !app.timer_.active() && !app.speech_.active() && !app.safety_.active() &&
                   !app.nextWake(app.now()) && samples == app.testSignals_.reads;
    require(proof.hidden && !app.core_.proactive().missed, "hidden prompt, active timer or missed response");
    SendMessageW(app.pet_, WM_WTSSESSION_CHANGE, WTS_SESSION_UNLOCK, 0);
    advance(179999);
    proof.interrupted = !app.prompt_.window() && !app.core_.proactive().missed;
    require(proof.interrupted, "interrupted invitation replayed");
}

} // namespace pv
