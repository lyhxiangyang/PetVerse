#pragma once
#include "roam.hpp"

namespace pv::test {

// Messages on the native side, public drag/release calls on the portable
// side. Check contact cues at their actual time, separately from the grip.
template<class Driver>
std::bitset<actionCount> contacts(Driver& d, bool rain, int size) {
    std::bitset<actionCount> seen;
    const auto& f = d.frame();
    const auto event = [&](unsigned code, unsigned star, unsigned sun) {
        check(f.event == code && f.action == (rain ? sun : star) && !transition(f), "contact reaction");
        if (!rain) {
            checkFrame(f);
            seen.set(actionIndex(f.action));
        }
        d.painted();
    };
    const auto drop = [&](int x, int y) {
        d.begin(x, y);
        d.move(x, y, 80, true);
    };
    const auto wait = [&](unsigned code, Time limit) {
        for (Time t = 0; f.event != code && t < limit; ) {
            const auto dt = d.delay();
            check(dt && dt <= 500, "missing contact deadline");
            d.tick(dt);
            t += dt;
        }
        check(f.event == code, "missed contact deadline");
    };
    const auto floor = room.bottom - size;
    d.command(Command::Find);
    for (const bool right : {false, true}) {
        const int edge = right ? room.right - size : 0;
        const int start = edge + (right ? -5 : 5);
        drop(start, 224);
        event(PV_EVT_PLACE_SIDE, 47, 52);
        d.tick(124);
        check(f.has(PV_FLAG_EDGE) && f.event == PV_EVT_PLACE_SIDE, "early side snap");
        d.tick(1);
        event(PV_EVT_EDGE_PEEK, 12, 47);
        const auto peek = f.physical;
        check(f.x == edge && f.facing_left == unsigned(right), "wrong attachment side");
        d.tick(375);
        event(PV_EVT_EDGE_PEEK, 12, 47);
        check(f.physical != peek && f.facing_left == unsigned(right), "motionless peek");
        d.tick(1499);
        check(f.event == PV_EVT_EDGE_PEEK, "early climb");
        d.tick(1);
        event(PV_EVT_EDGE_CLIMB, 13, 48);
        const auto first = f;
        d.tick(50);
        check(f.y == first.y, "missed wall grip");
        d.tick(290);
        event(PV_EVT_EDGE_CLIMB, 13, 48);
        const auto next = f;
        if (!right) d.capture("climb");
        d.tick(333);
        check(f.x == edge && f.facing_left == unsigned(right) && first.y < next.y && next.y < f.y &&
              first.physical != next.physical && f.has(PV_FLAG_EDGE), "wrong climb direction or steps");
        wait(PV_EVT_LAND_CLIMB, 4500);
        event(PV_EVT_LAND_CLIMB, 57, 62);
        check(f.x == edge && f.y == floor && !f.has(PV_FLAG_EDGE), "climb floor");
        d.tick(350);

        drop(start, 5);
        event(PV_EVT_PLACE_TOP, 48, 53);
        d.tick(125);
        event(PV_EVT_EDGE_HANG, 14, 49);
        const auto hook = f.physical;
        check(f.y == 0 && f.has(PV_FLAG_EDGE), "corner did not prefer ceiling");
        if (!right) d.capture("hang");
        d.tick(250);
        event(PV_EVT_EDGE_HANG, 14, 49);
        check(f.physical != hook && f.y == 0, "motionless hook");
        d.tick(3624);
        check(f.event == PV_EVT_EDGE_HANG, "early hang drop");
        d.tick(1);
        event(PV_EVT_EDGE_HANG_DROP, 55, 60);
        check(f.has(PV_FLAG_AIRBORNE), "stuck on ceiling");
        d.command(Command::Find);
    }
    drop(5, 224);
    d.tick(181);
    d.begin(400, 40);
    event(PV_EVT_DRAG_UNHOOK, 45, 51);
    d.move(400, 8, 50, true);
    event(PV_EVT_THROW_UP, 29, 54);
    wait(PV_EVT_AIR_CEILING, 150);
    event(PV_EVT_AIR_CEILING, 52, 57);
    d.command(Command::Find);
    d.begin(400, 200);
    d.move(400, 232, 50, true);
    event(PV_EVT_THROW_DOWN, 50, 56);
    d.command(Command::Find);
    d.begin(368, floor - 24);
    d.move(400, floor - 24, 50, true);
    event(PV_EVT_THROW_LEVEL, 49, 55);
    wait(PV_EVT_LAND_THROW, 200);
    event(PV_EVT_LAND_THROW, 59, 24);

    d.command(Command::Find);
    d.list = scene(high);
    drop(400, high.top - size + 5);
    d.tick(350);
    check(d.support() == ledgeId && d.life().quiet_left_ms == 300000, "manual ledge protection");
    d.list = scene({100, 330, 440, 600}, 42);
    d.list.add(ledgeId, high, room, {96});
    d.tick(200);
    event(PV_EVT_LEDGE_ADJUST, 61, 7);
    check(d.support() == ledgeId && f.x > 430, "occlusion failed to displace pet");
    d.begin(400, 100);
    event(PV_EVT_DRAG_LIFT, 46, 17);
    d.cancelDrag();
    d.list = {};
    d.command(Command::Find);
    drop(50, floor);
    d.tick(350);
    d.command(Command::Walk);
    wait(PV_EVT_TRAVEL_TURN, 1500);
    event(PV_EVT_TRAVEL_TURN, 62, 64);
    d.command(Command::Find);
    d.command(Command::Reduce);
    drop(5, 224);
    check(!f.has(PV_FLAG_EDGE) && f.reduced, "reduced mode grabbed a wall");
    d.command(Command::Normal);
    d.command(Command::Find);
    return seen;
}
} // namespace pv::test
