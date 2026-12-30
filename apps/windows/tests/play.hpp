#pragma once

#include "scenes.hpp"

namespace pv::test {

// The same time series drives Win32 messages and the portable C ABI stream.
// No host-side reproduction of the detectors or replay clock.
struct PlayChecks {
    std::bitset<actionCount> star;
    bool ride = false, brake = false, caught = false, place = false, swing = false, release = false;
    bool echo = false, reduced = false, stale = false;
    bool complete() const {
        return ride && brake && caught && place && swing && release && echo && reduced && stale;
    }
};

template<class Capability>
unsigned playEventCount(Capability capability) {
    unsigned n = 0;
    const auto group = [&](unsigned first, unsigned last) {
        for (unsigned code = first; code <= last; ++code) {
            const auto kind = capability(code);
            check(kind == PV_CAP_DIRECT, "missing direct bundled event");
            ++n;
        }
    };
    group(PV_EVT_POSE_BASE, PV_EVT_REUNION_PLAY);
    group(PV_EVT_DRAG_CATCH, PV_EVT_INVITE_TIMEOUT);
    group(PV_EVT_IDLE_LOOK, PV_EVT_IDLE_SURPRISE);
    group(PV_EVT_CHAT_GREET, PV_EVT_CHAT_JOKE);
    group(PV_EVT_ANSWER_COZY, PV_EVT_ANSWER_STRETCH);
    group(PV_EVT_RIDE_LEFT, PV_EVT_DRAG_SWING);
    group(PV_EVT_ECHO_FIRST, PV_EVT_ECHO_THIRD);
    group(PV_EVT_ROAM_FLY_READY, PV_EVT_ROAM_HOP_DOWN);
    check(n == 88, "legacy play event table");
    group(PV_EVT_LEDGE_HIDE, PV_EVT_CORNER_NEST);
    group(PV_EVT_CROSS_POINT, PV_EVT_CROSS_LAND);
    check(n == 98, "play event table");
    return n;
}

template<class Capability>
unsigned eventCount(Capability capability) {
    unsigned n = playEventCount(capability); // preserve the 98-event play report
    for (unsigned code : {PV_EVT_CHAIN_PAIR, PV_EVT_CHAIN_REPEAT}) {
        check(capability(code) == PV_CAP_DIRECT, "missing direct chain event");
        ++n;
    }
    check(n == 100, "chain event table");
    for (unsigned code : {PV_EVT_BUBBLE_LIFT, PV_EVT_BUBBLE_POP}) {
        check(capability(code) == PV_CAP_DIRECT, "missing direct bubble event");
        ++n;
    }
    check(n == 102, "event table");
    return n;
}

inline WindowSnapshot platform(int dx = 0, int dy = 0, int resize = 0) {
    WindowSnapshot list;
    list.add(ledgeId, {140 + dx, 420 + dy, 840 + dx + resize, 610 + dy}, {0, 0, 1000, 720}, {96});
    return list;
}

template<class Driver>
PlayChecks playScenes(Driver& d, int size, bool rain) {
    PlayChecks result;
    const auto& f = d.frame();
    const auto event = [&](unsigned code, unsigned action) {
        check(f.event == code && f.action == action && !transition(f), "play action or event");
        if (!rain) {
            checkFrame(f);
            result.star.set(actionIndex(f.action));
        }
        d.painted();
    };
    const auto reset = [&] {
        d.list = {};
        d.command(Command::Find);
        check(f.size == size && !d.support() && !f.paused && f.has(PV_FLAG_IDLE), "play home");
    };
    const auto place = [&] {
        reset();
        d.list = platform();
        d.begin(380, 420 - size + 5);
        d.move(380, 420 - size + 5, 80, true);
        event(PV_EVT_LAND_PLACE_LEDGE, rain ? 36 : 33);
        check(d.support() == ledgeId && std::abs(f.y + size * 250. / 256 - 420) < .01,
              "play placement contact");
        d.tick(182);
        event(PV_EVT_LAND_PLACE_LEDGE, rain ? 36 : 33);
        d.tick(168);
        check(f.has(PV_FLAG_IDLE) && d.life().quiet_left_ms == 300000, "lost placement protection");
    };
    place();
    result.place = true;
    const auto left = f.facing_left;
    const auto travel = [&](int x, int y, unsigned code, unsigned star, unsigned mirror) {
        d.list = platform(x, y);
        d.tick(200);
        event(code, star + (rain ? 3 : 0));
        check(d.support() == ledgeId && f.x == 380 + x && f.facing_left == mirror &&
              std::abs(f.y + size * 250. / 256 - (420 + y)) < .01 &&
              d.delay() && d.delay() <= 200, "ride placement, orientation or timer");
    };
    travel(60, 0, PV_EVT_RIDE_RIGHT, 36, 0);
    travel(120, 0, PV_EVT_RIDE_RIGHT, 36, 0);
    check(f.tile == (rain ? 124U : 216U), "same direction restarted the ride");
    travel(60, 0, PV_EVT_RIDE_LEFT, 35, 1);
    travel(60, -60, PV_EVT_RIDE_UP, 37, left);
    travel(60, 0, PV_EVT_RIDE_DOWN, 38, left);
    travel(0, 0, PV_EVT_RIDE_LEFT, 35, 1);
    result.ride = d.life().quiet_left_ms == 298800;
    const auto reads = d.reads();
    d.tick(200);
    d.tick(119);
    check(f.event == PV_EVT_RIDE_LEFT && d.delay() == 1, "brake before deadline");
    d.tick(1);
    check(f.event != PV_EVT_RIDE_STOP && d.reads() == reads + 1 && d.delay() && d.delay() <= 80,
          "stale snapshot braked or spun");
    d.tick(80);
    event(PV_EVT_RIDE_STOP, rain ? 42 : 39);
    check(d.reads() == reads + 2 && f.facing_left && f.tile == (rain ? 126U : 218U),
          "brake did not use new identical sample");
    d.tick(600);
    check(f.event != PV_EVT_RIDE_STOP && f.facing_left == left && f.x == 380 &&
          d.life().quiet_left_ms == 297800, "brake changed pose or protection");
    d.list = platform(60);
    d.tick(200);
    check(f.x == 440 && f.event != PV_EVT_RIDE_RIGHT, "ride cooldown");
    d.list = {};
    const auto beforeLoss = f.y;
    d.tick(200);
    result.brake = !d.support() && f.has(PV_FLAG_AIRBORNE) && f.y == beforeLoss;

    reset();
    d.list = platform();
    d.begin(380, 130);
    d.move(380, 130, 80, true);
    check(f.has(PV_FLAG_AIRBORNE), "descent setup");
    for (int i = 0; i < 300 && !d.support(); ++i) d.tick(10);
    event(PV_EVT_LAND_CATCH_LEDGE, rain ? 37 : 34);
    check(d.support() == ledgeId && f.tile == (rain ? 127U : 219U), "landing caught too late");
    d.tick(350);
    d.list = {};
    d.tick(200);
    check(f.has(PV_FLAG_AIRBORNE), "air catch setup");
    d.begin(320, 210);
    event(PV_EVT_DRAG_CATCH, rain ? 34 : 27);
    d.move(320, 210, 1199, false);
    check(f.event == PV_EVT_DRAG_HOLD && f.has(PV_FLAG_HELD), "early held wait");
    d.move(320, 210, 1, false);
    event(PV_EVT_DRAG_WAIT, rain ? 35 : 28);
    d.tick(200);
    result.caught = f.event == PV_EVT_DRAG_HOLD;
    d.cancelDrag();

    const auto launch = [&](bool swing) {
        reset();
        d.begin(300, 245);
        d.move(swing ? 375 : 325, 245, 150, false);
        d.move(swing ? 300 : 350, 245, 150, false);
        d.move(375, 245, 150, false);
        if (swing) {
            event(PV_EVT_DRAG_SWING, rain ? 43 : 40);
            check(f.tile == (rain ? 128U : 220U) && f.has(PV_FLAG_HELD) && f.x == 375 &&
                  d.delay() && d.delay() <= f.next_ms, "missing swing first pose or deadline");
        } else check(f.event != PV_EVT_DRAG_SWING, "unidirectional drag triggered swing");
        d.move(423, 209, 48, true);
        check(f.has(PV_FLAG_AIRBORNE) && !f.has(PV_FLAG_HELD) && f.event != PV_EVT_DRAG_SWING &&
              f.x == 423 && f.y == 209, "release position");
        d.tick(96);
        check(f.x > 450 && f.y < 209, "swing lost toss");
        return Vector{f.x, f.y};
    };
    const auto swayed = launch(true), control = launch(false);
    result.release = std::abs(swayed.x - control.x) < 1e-8 && std::abs(swayed.y - control.y) < 1e-8;
    reset();
    d.begin(300, 245);
    d.move(375, 245, 400, false);
    d.move(300, 245, 400, false);
    d.move(375, 245, 400, false);
    event(PV_EVT_DRAG_SWING, rain ? 43 : 40);
    d.tick(459);
    check(f.event == PV_EVT_DRAG_SWING, "short swing");
    d.tick(1);
    check(f.event == PV_EVT_DRAG_HOLD, "swing looped or replayed wait");
    for (const int x : {300, 375, 300}) d.move(x, 245, 200, false);
    check(f.event == PV_EVT_DRAG_HOLD, "repeat swing");
    d.cancelDrag();
    result.swing = !f.has(PV_FLAG_HELD) && f.event != PV_EVT_DRAG_SWING;

    reset();
    const auto life = d.life();
    const auto open = [&] {
        d.open();
        const auto s = d.state();
        check(s.token && s.phase == PV_ECHO_LISTENING && !s.input_count && !s.replay_count &&
              (s.flags & PV_ECHO_CAN_TAP) && d.delay() && d.delay() <= 12000, "open echo");
        return s.token;
    };
    const auto first = open();
    const auto phase = [&](unsigned kind, unsigned count, unsigned played) {
        const auto s = d.state();
        check(s.phase == kind && s.input_count == count && s.replay_count == played &&
              !!(s.flags & PV_ECHO_CAN_TAP) == (kind == PV_ECHO_LISTENING || kind == PV_ECHO_READY),
              "echo count, lock or phase");
    };
    const auto round = [&](Time gap1, Time gap2, bool reduced, bool images) {
        const auto still = f.physical;
        check(d.tap(0), "echo first tap");
        phase(PV_ECHO_LISTENING, 1, 0);
        check(d.tap(179), "early tap is a successful no-op");
        phase(PV_ECHO_LISTENING, 1, 0);
        check(d.tap(gap1 - 179), "second echo tap");
        phase(PV_ECHO_LISTENING, 2, 0);
        if (images) d.image(false);
        check(d.tap(gap2), "third echo tap");
        phase(PV_ECHO_PAUSING, 3, 0);
        check(d.delay() && d.delay() <= 300, "old timer survived third tap");
        d.tick(299);
        phase(PV_ECHO_PAUSING, 3, 0);
        check(d.delay() == 1, "late first reply deadline");
        for (unsigned i = 0; i < 3; ++i) {
            d.tick(1);
            phase(PV_ECHO_REPLAYING, 3, i + 1);
            if (reduced) {
                check(f.reduced && f.physical == still && (d.state().flags & PV_ECHO_REDUCED),
                      "reduced echo animated");
            } else {
                event(PV_EVT_ECHO_FIRST + i, (rain ? 44 : 41) + i);
                check(f.tile == (rain ? 131 : 222) + i && !f.zoneSet, "wrong strike frame");
            }
            if (i == 1 && images) d.image(true);
            check(!d.tap(0), "accepted replay tap");
            phase(PV_ECHO_REPLAYING, 3, i + 1);
            const auto gap = i == 0 ? gap1 : i == 1 ? gap2 : 180u;
            Time elapsed = 0;
            // 85 + 75 ms. The quiet interval holds the shared recovery
            // cell. Its event is provenance, not an additional beat.
            for (const auto at : {84u, 85u, 159u, 160u, gap - 1}) {
                d.tick(at - elapsed);
                elapsed = at;
                phase(PV_ECHO_REPLAYING, 3, i + 1);
                const auto deadline = !reduced && at < 85 ? 85 - at : gap - at;
                check(f.next_ms && f.next_ms <= deadline && d.delay() && d.delay() <= deadline,
                      "replay skipped deadline");
                if (reduced) {
                    check(f.physical == still, "reduced replay changed tile");
                } else {
                    const auto expected = at < 85 ? (rain ? 131 : 222) + i : (rain ? 134U : 225U);
                    check(f.event == PV_EVT_ECHO_FIRST + i && f.tile == expected && !f.zoneSet,
                          "repeated beat, lost recovery pose or false hot zone");
                    d.painted();
                }
            }
            check(d.delay() == 1, "missed reply deadline");
        }
        d.tick(1);
        phase(PV_ECHO_READY, 3, 3);
        check((f.event < PV_EVT_ECHO_FIRST || f.event > PV_EVT_ECHO_THIRD) && f.tile != (rain ? 134U : 225U),
              "echo frame survived READY");
    };
    round(300, 700, false, size == 96);
    round(180, 1500, false, false);
    d.tick(11999);
    phase(PV_ECHO_READY, 3, 3);
    d.tick(1);
    phase(PV_ECHO_CLOSED, 0, 0);
    check(open() != first, "echo token reused");
    result.stale = d.rejectStale(first);
    check(d.tap(0) && d.tap(1501), "expired half group");
    phase(PV_ECHO_LISTENING, 1, 0);
    check(d.tap(300) && d.tap(700), "late wake setup");
    d.tick(5000);
    phase(PV_ECHO_READY, 3, 3);
    d.close();
    phase(PV_ECHO_CLOSED, 0, 0);
    const auto after = d.life();
    result.echo = after.mood == life.mood && after.calm_habit == life.calm_habit &&
                  after.play_habit == life.play_habit && !after.reward_left_ms;
    d.command(Command::Reduce);
    open();
    round(180, 1500, true, false);
    d.close();
    result.reduced = f.reduced && !d.state().token;
    d.command(Command::Normal);
    check(result.complete(), "play scene evidence incomplete");
    return result;
}
} // namespace pv::test
