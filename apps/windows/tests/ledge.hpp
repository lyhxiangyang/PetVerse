#pragma once
#include "roam.hpp"
#include "../src/ledge.hpp"
#include <cstring>
#include <string>

namespace pv::test {

// Public inputs only. This script is shared by the hidden Win32 application
// and the standalone C++ replay. The expected cells are independent of the
// ABI pair lookup used by the loader.
struct LedgePose {
    const char* name;
    unsigned star, rain, second, feature;
};
constexpr LedgePose ledgePoses[]{
    {"hide", 226, 175, 1, 2}, {"reveal", 229, 178, 0, 0}, {"balance", 230, 179, 1, 1},
    {"fish", 235, 184, 1, 4}, {"nap", 241, 190, 1, 2}, {"nest", 232, 181, 1, 2},
    {"point", 244, 193, 1, 1}, {"ready", 246, 195, 1, 1},
    {"air", 248, 197, 1, 1}, {"land", 251, 200, 1, 1}
};
static_assert(std::size(ledgePoses) == std::size(ledgeEvents));

struct LedgeChecks {
    std::bitset<actionCount> actions;
    std::bitset<10> poses[2];
    bool jump = false, caught = false, menu = false, stale = false;
    bool protectedVisit = false, quiet = false, privacy = false;
};

template<class Driver>
void ledgeWait(Driver& d, Time duration) {
    while (duration) {
        const auto ms = std::min(duration, d.delay());
        check(ms && ms <= 10000, "stopped ledge clock");
        d.tick(ms);
        duration -= ms;
        check(!d.frame().has(PV_FLAG_LEDGE_DUE), "unanswered ledge deadline");
    }
}

template<class Driver>
Time waitForLedge(Driver& d, unsigned event, Time limit) {
    Time elapsed = 0;
    while (d.frame().event != event && elapsed < limit) {
        const auto ms = std::min(limit - elapsed, d.delay());
        check(ms != 0, "ledge clock stopped before event");
        d.tick(ms);
        elapsed += ms;
    }
    if (d.frame().event != event)
        throw std::runtime_error("expected event " + std::to_string(event) + ", saw " +
                                 std::to_string(d.frame().event));
    return elapsed;
}

// Consume the entire clip, checking the actual painted first two beats
// and saving a characteristic frame only when it is truly on screen.
template<class Driver>
Time witness(Driver& d, LedgeChecks& result, unsigned slot, bool left) {
    const auto& pose = ledgePoses[slot];
    const auto code = ledgeEvents[slot];
    const auto first = d.rain ? pose.rain : pose.star;
    const auto second = slot == 1 ? first - 3 : first + pose.second;
    // Qingya opens the umbrella on entry, then curls up beneath it.
    const auto feature = d.rain && slot == 5 ? first : first + pose.feature;
    const auto& f = d.frame();
    const auto start = f;
    const auto pair = d.pair(code);
    check(pair[0] == first && pair[1] == second && start.physical == first, "wrong ledge pair or entry");
    std::vector<Pixel> pixels;
    bool painted = false, captured = false;
    Time elapsed = 0;
    while (f.event == code && elapsed < 1500) {
        check(!transition(f) && !f.reduced && !f.zoneSet && f.next_ms &&
              f.facing_left == static_cast<unsigned>(left) && f.action == (d.rain ? 83u : 71u) + slot,
              "ledge facing, action or beat");
        if (code != PV_EVT_CROSS_AIR) check(f.x == start.x && f.y == start.y, "scene displaced body");
        else check(f.has(PV_FLAG_CROSS_AIR) && f.has(PV_FLAG_AIRBORNE) && !f.has(PV_FLAG_ROAM_AIR) &&
                   f.next_ms <= 16 && !d.support(), "wrong cross air flags or timing");
        if (!d.rain) checkFrame(f);
        if (!elapsed) pixels = d.pixels();
        if (!painted && f.physical != first) {
            const auto next = d.pixels();
            check(f.physical == second && elapsed >= 40 && elapsed <= 100 && next.size() == pixels.size() &&
                  (pixels.empty() || std::memcmp(pixels.data(), next.data(), next.size() * sizeof(Pixel))),
                  "identical first two live ledge beats");
            painted = true;
        }
        if (!captured && f.physical == feature) {
            d.feature(pose.name, left);
            captured = true;
        }
        const auto ms = d.delay();
        check(ms && ms <= 1400, "missing ledge beat deadline");
        d.tick(ms);
        elapsed += ms;
    }
    check(painted && captured && f.event != code, "missing live pair or feature");
    result.poses[left ? 1 : 0].set(slot);
    if (!d.rain) result.actions.set(actionIndex(start.action));
    return elapsed;
}

template<class Driver>
void placeLedge(Driver& d, int x, int top) {
    const auto size = static_cast<int>(d.frame().size);
    const int y = top == room.bottom ? top - size : top - size + 5;
    d.begin(x, y);
    d.move(x, y, 80, true);
    check(d.frame().event == (top == room.bottom ? PV_EVT_LAND_SOFT : PV_EVT_LAND_PLACE_LEDGE) &&
          d.support() == (top == room.bottom ? 0 : ledgeId), "manual ledge placement");
    d.tick(349);
    check(d.life().quiet_left_ms == 300001, "early manual settle");
    d.tick(1);
    check(d.life().quiet_left_ms == 300000 && d.frame().has(PV_FLAG_IDLE), "manual settle 350ms");
}

template<class Driver>
void visit(Driver& d, LedgeChecks& result, bool left, unsigned slot) {
    const int size = static_cast<int>(d.frame().size);
    const bool corner = slot == 5;
    if (!corner) d.list = scene(high);
    const int x = corner ? (left ? room.right - size - 5 : 5) : (left ? 600 : 400) - size / 2;
    placeLedge(d, x, corner ? room.bottom : high.top);
    const auto scans = d.reads();
    Time elapsed = 0;
    bool ordinary = false;
    while (d.frame().event != ledgeEvents[slot] && elapsed < 16000) {
        check(d.frame().x == x && d.frame().event < 1701 && d.life().quiet_left_ms == 300000 - elapsed,
              "wrong scene or lost placement protection");
        ordinary |= localShow(d.frame());
        const auto dt = d.delay();
        check(dt && (corner || dt <= 200), "visit schedule");
        d.tick(dt);
        elapsed += dt;
    }
    check(ordinary && elapsed >= 7000 && elapsed <= 16000 && d.frame().event == ledgeEvents[slot],
          "missing ordinary or ledge scene");
    if (!corner) check(slot == 3 ? d.life().energy >= 75 : d.life().energy <= 55, "wrong energy branch");
    const auto length = witness(d, result, slot, left);
    check(length >= 800 && length <= 1400 && d.frame().x == x &&
          d.life().quiet_left_ms == 300000 - elapsed - length, "scene reset placement clock");
    if (corner) check(d.reads() == scans && d.corners() == 1, "corner enumerated windows");
    else check(d.reads() > scans && d.reads() - scans <= 1 + (elapsed + length) / 200,
               "new per-frame window scans");
    for (Time t = 0; t < 1999; ) {
        check(!localShow(d.frame()) && d.frame().event < 1701 && d.frame().x == x,
              "catch-up show or movement");
        const auto dt = std::min(d.delay(), 1999u - t);
        check(dt != 0, "visit clock stopped");
        d.tick(dt);
        t += dt;
    }
    result.protectedVisit = true;
}

inline WindowSnapshot sides(int size, bool narrowLeft, bool narrowRight, bool behind = false) {
    const int margin = static_cast<int>(std::lround(size * 5. / 6 * .65));
    const Area frontBox{0, 300, narrowLeft ? 500 - margin : 300, 610};
    const Area base{100, 360, narrowRight ? 500 + margin : 900, 600};
    WindowSnapshot sample;
    if (behind) sample.add(ledgeId, base, room, {96});
    sample.add(63, frontBox, room, {96});
    if (!behind) sample.add(ledgeId, base, room, {96});
    return sample;
}

template<class Driver>
void shelter(Driver& d, LedgeChecks& result, bool left, bool both) {
    const int size = static_cast<int>(d.frame().size);
    d.list = sides(size, both && !left, both && left);
    placeLedge(d, 500 - size / 2, high.top);
    ledgeWait(d, 800);
    d.list = sides(size, both || left, both || !left);
    const auto elapsed = waitForLedge(d, both ? PV_EVT_LEDGE_BALANCE : PV_EVT_LEDGE_HIDE, 1000);
    check(elapsed >= 300 && d.support() == ledgeId, "premature side reaction");
    witness(d, result, both ? 2 : 0, left);
    if (!both) {
        d.list = sides(size, false, false);
        check(waitForLedge(d, PV_EVT_LEDGE_REVEAL, 1000) >= 300, "early reveal");
        witness(d, result, 1, left);
    }
}

inline WindowSnapshot banks(bool left, bool lower = false, bool gone = false, int dx = 0) {
    const auto add = [left](WindowSnapshot& rows, std::uint64_t key, Area r) {
        if (left) r = {1000 - r.right, r.top, 1000 - r.left, r.bottom};
        rows.add(key, r, room, {96});
    };
    WindowSnapshot list;
    add(list, ledgeId, {100,174,300,600});
    if (!gone) add(list, 72, {332 + dx,174,532 + dx,600});
    if (lower) add(list, 73, {323,239,649,467});
    return list;
}

template<class Driver>
void atBank(Driver& d, bool left, bool lower = false) {
    d.list = banks(left, lower);
    placeLedge(d, (left ? 752 : 248) - static_cast<int>(d.frame().size) / 2, 174);
}

template<class Driver>
void jump(Driver& d, LedgeChecks& result, bool left, unsigned supportChecks = 0) {
    atBank(d, left);
    check(waitForLedge(d, PV_EVT_CROSS_POINT, 1800) >= 1000, "premature point");
    witness(d, result, 6, left);
    const auto scans = d.reads();
    const auto offer = d.offer();
    const auto dir = left ? PV_LEDGE_DIR_LEFT : PV_LEDGE_DIR_RIGHT;
    check(offer.token && offer.directions == dir && d.reads() == scans + supportChecks + 1, "wrong menu direction");
    const auto hold = d.life().quiet_left_ms;
    check(d.pick(offer, left, 6500) && d.reads() == scans + supportChecks + 2 &&
          d.life().quiet_left_ms == hold && d.frame().event == PV_EVT_CROSS_READY,
          "selection reused geometry or charged menu time");
    const auto ready = d.status();
    check(ready.phase == PV_LEDGE_PHASE_READY && ready.token != offer.token, "preparation ticket");
    const auto verified = d.verifies();
    check(witness(d, result, 7, left) == 420 && d.verifies() == verified + 1 &&
          d.reads() == scans + supportChecks + 5 && d.status().phase == PV_LEDGE_PHASE_AIR &&
          d.status().token != ready.token, "launch without independent verification");
    const auto inAir = d.reads();
    check(witness(d, result, 8, left) == 490 && d.support() == 72 &&
          d.reads() > inAir + 1 && d.reads() < inAir + 12 && d.frame().event == PV_EVT_CROSS_LAND,
          "wrong crossing or scan count");
    check(witness(d, result, 9, left) == 350 && d.life().quiet_left_ms == 300000 &&
          d.support() == 72, "new bank settle or five minute protection");
    result.jump = true;
    result.menu = true;
}

template<class Driver>
void missedBank(Driver& d, LedgeChecks& result, bool late) {
    atBank(d, false, true);
    ledgeWait(d, 800);
    const auto offer = d.offer();
    check(d.pick(offer, false, 0), "missing lower-catch choice");
    ledgeWait(d, 420);
    const auto start = d.frame();
    check(start.event == PV_EVT_CROSS_AIR, "lower-catch launch");
    ledgeWait(d, 350);
    const auto prior = d.frame();
    d.list = banks(false, true, true);
    const auto count = d.reads();
    d.tick(late ? 151 : 80);
    check(d.frame().x > prior.x && d.frame().y > prior.y && d.frame().has(PV_FLAG_CROSS_AIR) &&
          !d.support() && d.reads() == count + (late ? 0u : 1u), "loss steered or stopped crossing");
    waitForLedge(d, PV_EVT_LAND_CATCH_LEDGE, 500);
    check(d.support() == 73 && std::abs(d.frame().y + start.size * 250. / 256 - 239) < .001 &&
          d.frame().x > start.x + 140, "missed low bank or kept exclusive landing");
    result.caught = true;
}
} // namespace pv::test
