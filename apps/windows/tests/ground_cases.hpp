#pragma once

#include "ledge.hpp"
#include "../src/companion.hpp"

namespace pv::test {

inline WindowSnapshot neighbours(bool left) {
    WindowSnapshot list;
    const int split = left ? 486 : 760;
    list.add(1, {32,360,split,685}, room, {96});
    list.add(2, {split + 28,360,968,685}, room, {96});
    return list;
}

inline Point chest(const Frame& f, int side) {
    return {static_cast<int>((f.facing_left ? .45 : .55) * side), static_cast<int>(.72 * side)};
}

// All arrival times, poses, facing and opportunities come from the public
// schedule. Both drivers start with an empty desktop or two fictional rows.
template<class Driver>
void reachPoint(Driver& d, bool left) {
    d.list = neighbours(left);
    bool rise = false, bank = false;
    for (Time t = 0; t < 60000 && d.status().phase != PV_LEDGE_PHASE_POINT;) {
        t += wake(d);
        rise |= d.frame().has(PV_FLAG_ROAM_AIR);
        bank |= rise && d.support() && d.frame().event == PV_EVT_LAND_CATCH_LEDGE;
        check(!d.life().quiet_left_ms && !d.game().token, "hand placement or two concurrent scenes");
    }
    const auto s = d.status();
    check(rise && bank && s.token && s.phase == PV_LEDGE_PHASE_POINT && s.contact_ms == 480 &&
          s.directions == (left ? PV_LEDGE_DIR_LEFT : PV_LEDGE_DIR_RIGHT) &&
          d.support() == (left ? 2u : 1u) && d.frame().event == PV_EVT_CROSS_POINT &&
          !d.frame().zoneSet && d.frame().facing_left == unsigned(left), "autonomous point");
}

template<class Driver>
void verifyBank(Driver& d, bool point) {
    const auto prior = d.status();
    const auto verifies = d.verifies();
    ledgeWait(d, point ? 479u : 419u);
    check(d.status().token == prior.token && d.verifies() == verifies &&
          (!point || d.status().contact_ms == 1), "changed launch token or early VERIFY");
    const auto scans = d.reads();
    d.tick(1);
    const auto current = d.status();
    check(current.phase == (point ? PV_LEDGE_PHASE_READY : PV_LEDGE_PHASE_AIR) &&
          current.token && current.token != prior.token && current.directions == prior.directions &&
          d.frame().event == (point ? PV_EVT_CROSS_READY : PV_EVT_CROSS_AIR) &&
          !d.frame().zoneSet && d.verifies() == verifies + 1 && d.reads() == scans + 1,
          "missing, early or duplicate autonomous VERIFY");
    d.tick(0);
    check(d.reads() == scans + 1 && d.status().token == current.token, "VERIFY followed by SAMPLE");
}

// Finish the last millisecond with a delayed callback or a new survey.
// A late POINT must not borrow READY's deadline, or vice versa.
template<class Driver, class BeforeSurvey>
void lastSurvey(Driver& d, bool point, Time lateness, bool moved, bool permitted, BeforeSurvey before) {
    reachPoint(d, true);
    if (!point) verifyBank(d, true);
    const auto token = d.status().token;
    ledgeWait(d, point ? 479 : 419);
    const auto verifies = d.verifies();
    if (moved) d.list = scene({514,360,968,685}, 2);
    before();
    d.tick(lateness + 1);
    const auto current = d.status();
    if (permitted) {
        check(current.phase == (point ? PV_LEDGE_PHASE_READY : PV_LEDGE_PHASE_AIR) && current.token &&
              current.token != token && d.verifies() == verifies + 1, "permitted VERIFY refused");
    } else {
        check(!current.token && !d.frame().has(PV_FLAG_CROSS_AIR) && d.support() == 2 &&
              !d.life().quiet_left_ms, "invalid VERIFY launched or protected an automatic trip");
        d.list = neighbours(true);
        d.tick(0);
        d.tick(200);
        check(!d.status().token && !d.frame().has(PV_FLAG_CROSS_AIR), "restored bank revived a stale trip");
    }
}

template<class Driver>
void automaticTrip(Driver& d, bool left) {
    reachPoint(d, left);
    d.record("point");
    verifyBank(d, true);
    d.record("ready");
    verifyBank(d, false);
    d.record("air");
    check(d.frame().has(PV_FLAG_CROSS_AIR) && d.verifies() == 2, "missing independent flight");
    const auto scans = d.reads();
    check(waitForLedge(d, PV_EVT_CROSS_LAND, 1500) > 0 && d.support() == (left ? 1u : 2u) &&
          d.reads() > scans && !d.life().quiet_left_ms, "false touchdown or manual protection");
    d.record("land");
    ledgeWait(d, 349);
    check(d.frame().event == PV_EVT_CROSS_LAND, "shortened landing");
    d.tick(1);
    check(d.frame().event != PV_EVT_CROSS_LAND && d.support(), "stuck landing");
    Time stay = 0;
    while (d.support() && stay < 90000) {
        stay += wake(d);
        const auto event = d.frame().event;
        check((event < PV_EVT_CROSS_POINT || event > PV_EVT_CROSS_LAND) &&
              !d.life().quiet_left_ms, "repeated crossing or stranded by manual protection");
    }
    check(stay >= 34000 && stay < 90000 && !d.support(), "autonomous stay or return deadline");
    for (Time t = 0; d.frame().has(PV_FLAG_AIRBORNE) && t < 5000;) t += wake(d);
    check(!d.frame().has(PV_FLAG_AIRBORNE) && !d.support() && !d.life().quiet_left_ms &&
          d.frame().y + d.frame().size == 720, "autonomous return to floor");
    d.record("floor");
}

template<class Driver>
void firstShow(Driver& d, bool rhythm, bool left) {
    Time t = 0;
    while (!d.game().token && t < 150000) t += wake(d);
    const auto s = d.game();
    check(t >= 45000 && s.enabled == 7 && s.phase == (rhythm ? PV_COMPANION_PHASE_RHYTHM_DEMO :
          PV_COMPANION_PHASE_BUBBLE_OFFER) && !d.support() && !d.life().quiet_left_ms &&
          !d.life().reward_left_ms && !d.status().token && d.frame().facing_left == unsigned(left),
          "unexpected grounded game, time, mirror or eligibility");
}

template<class Driver>
void reachOffer(Driver& d, bool rhythm, bool left, bool hover = false) {
    firstShow(d, rhythm, left);
    if (rhythm) {
        const auto length = d.game().left_ms;
        for (unsigned i = 0; i < 3; ++i) {
            if (i) ledgeWait(d, i == 1 ? 420 : 540);
            check(d.frame().event == PV_EVT_ECHO_FIRST + i && d.game().count == i + 1 &&
                  !d.cue() && !d.life().reward_left_ms, "incorrect demonstration beat");
            if (hover) d.watch(i);
            d.record(i == 0 ? "demo1" : i == 1 ? "demo2" : "demo3");
        }
        check(length > 960, "short demo");
        ledgeWait(d, length - 960);
    }
    const auto s = d.game();
    check(s.token && s.token == d.cue() && s.left_ms == (rhythm ? 4500u : 4000u) &&
          s.phase == (rhythm ? PV_COMPANION_PHASE_RHYTHM_OFFER : PV_COMPANION_PHASE_BUBBLE_OFFER) &&
          d.frame().event == PV_EVT_POSE_BASE && d.frame().facing_left == unsigned(left) &&
          !d.frame().has(PV_FLAG_INVITING | PV_FLAG_HOVER_PENDING | PV_FLAG_HOVER_GREETING) &&
          d.delay() && d.delay() <= 50, "missing visible invitation or hover stole stage");
}

template<class Driver>
void joinOffer(Driver& d, bool rhythm, Time debt, Time hold, Time doubleMs) {
    const auto remaining = d.game().left_ms;
    check(remaining > debt && hold <= 600, "join input bounds");
    ledgeWait(d, remaining - debt - 1);
    const auto old = d.game().token;
    d.elapse(debt);
    d.down();
    const auto claim = d.claim();
    check(claim && d.game().phase == (rhythm ? PV_COMPANION_PHASE_RHYTHM_HELD :
          PV_COMPANION_PHASE_BUBBLE_HELD) && d.game().token != old &&
          d.game().left_ms == 750 + doubleMs - debt, "PRESS or unsettled down debt");
    d.elapse(hold);
    d.up();
    check(d.claim() == claim && d.game().left_ms == 750 + doubleMs - debt - hold &&
          !d.life().reward_left_ms, "held time skipped or rewarded early");
    ledgeWait(d, doubleMs - 1);
    check(d.claim() == claim && !d.life().reward_left_ms, "double click window shortened");
    d.tick(1);
    check(!d.claim() && d.rejected(claim) && d.game().phase == (rhythm ?
          PV_COMPANION_PHASE_RHYTHM_LISTEN : PV_COMPANION_PHASE_BUBBLE_LIFT) &&
          d.life().reward_left_ms == (rhythm ? 0u : 5000u), "late join, replayed ticket or reward");
}

template<class Driver>
void beat(Driver& d, Time interval, Time hold) {
    check(hold <= interval, "invalid test beat");
    ledgeWait(d, interval - hold);
    d.down();
    check(d.claim() && listening(d.game().phase), "beat was not taken on press");
    d.elapse(hold);
    d.up();
    check(!d.claim(), "beat queued an ordinary click");
}

template<class Driver>
void edgeBeats(Driver& d) {
    reachOffer(d, true, true);
    joinOffer(d, true, 0, 0, 500);
    beat(d, 2999, 500);
    const auto first = d.game();
    check(first.count == 1 && first.left_ms == 1501, "2999ms first beat");
    beat(d, 179, 40);
    check(d.game().token == first.token && d.game().count == 1 && d.game().left_ms == 1322,
          "179ms beat counted or extended listening");
    beat(d, 1, 0);
    check(d.game().token != first.token && d.game().count == 2 && d.game().left_ms == 1501,
          "180ms beat refused");
    beat(d, 1500, 100);
    check(d.life().reward_left_ms == 5000 && d.game().phase == PV_COMPANION_PHASE_RHYTHM_REPLY,
          "1500ms third beat");
    ledgeWait(d, 299);
    for (unsigned i = 0; i != 3; ++i) {
        if (i) ledgeWait(d, i == 1 ? 179 : 1499);
        check(d.game().count == i, "early reply on edge beat");
        d.tick(1);
        check(d.frame().event == PV_EVT_ECHO_FIRST + i && d.game().count == i + 1,
              "lost reply on edge beat");
    }
    ledgeWait(d, 4999 - 300 - 180 - 1500);
    check(d.life().reward_left_ms == 1 && !d.game().token, "early reward gate");
    d.tick(1);
    check(!d.life().reward_left_ms, "reward gate retained at 5000ms");
}

template<class Driver>
void threeBeats(Driver& d, bool longHolds) {
    const Time intervals[]{240, 300, 320};
    const Time holds[]{30, 40, 60};
    d.record("listen");
    for (unsigned i = 0; i < 3; ++i) {
        const auto token = d.game().token;
        beat(d, intervals[i], holds[i] + (longHolds ? 60u : 0u));
        check(d.game().token && d.game().token != token, "accepted beat did not retire its token");
        if (i < 2) {
            check(d.game().count == i + 1 && d.game().left_ms == 1501 &&
                  !d.life().reward_left_ms && d.cue() == d.game().token, "early beat ending");
            if (i) d.record("two");
        }
    }
    check(d.game().phase == PV_COMPANION_PHASE_RHYTHM_REPLY && !d.cue() &&
          !d.game().count && d.life().reward_left_ms == 5000, "third beat or reward");
    for (unsigned i = 0; i < 3; ++i) {
        ledgeWait(d, (i == 0 ? 300u : intervals[i]) - 1);
        check(d.game().count == i, "early reply");
        d.tick(1);
        check(d.game().count == i + 1 && d.frame().event == PV_EVT_ECHO_FIRST + i, "wrong reply time");
        d.record(i == 0 ? "reply1" : i == 1 ? "reply2" : "reply3");
    }
    ledgeWait(d, d.game().left_ms);
    check(!d.game().token && !d.cue() && d.life().reward_left_ms < 4100, "reply restarted or rewarded twice");
}

template<class Driver>
void bodyShow(Driver& d, bool rhythm, bool left, bool join, Time doubleMs, bool hover) {
    reachOffer(d, rhythm, left, hover);
    ledgeWait(d, 1000);
    d.record(rhythm ? "invite" : "bubble");
    if (join) joinOffer(d, rhythm, 80, 600, doubleMs);
    else ledgeWait(d, d.game().left_ms);
    if (!rhythm) {
        check(!d.cue() && d.frame().event == (join ? PV_EVT_BUBBLE_LIFT : PV_EVT_BUBBLE_POP) &&
              d.game().phase == (join ? PV_COMPANION_PHASE_BUBBLE_LIFT : PV_COMPANION_PHASE_BUBBLE_POP),
              "bubble ending mismatch");
        d.record(join ? "lift" : "pop");
        const auto length = d.game().left_ms;
        ledgeWait(d, length);
        check(d.life().reward_left_ms == (join ? 5000 - length : 0), "bubble reward changed");
    } else if (join) threeBeats(d, left);
    check(!d.game().token && !d.cue() && (join || !d.life().reward_left_ms),
          "abandoned play retained a prompt or reward");
}

} // namespace pv::test
