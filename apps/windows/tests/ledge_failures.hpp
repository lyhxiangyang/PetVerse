#pragma once
#include "ledge.hpp"

namespace pv::test {

template<class Driver>
void bankAge(Driver& d, Time gap) {
    // No target at touchdown. The next regular sample is the first
    // evidence of the bank, regardless of rendering or input timing.
    d.list = banks(false, false, true);
    placeLedge(d, 248 - static_cast<int>(d.frame().size) / 2, 174);
    d.list = banks(false);
    const auto before = d.reads();
    d.tick(200);
    d.tick(0);
    d.tick(gap);
    check(d.reads() == before + 2, "extra or missing bank observation");
    const auto offer = d.offer();
    const bool stable = gap >= 300 && gap <= 400;
    check(!!offer.token == stable && offer.directions == (stable ? PV_LEDGE_DIR_RIGHT : 0u),
          "bank age or sample lease boundary");
}

template<class Driver>
void crossAttempt(Driver& d) {
    atBank(d, false);
    ledgeWait(d, 800);
    const auto offer = d.offer();
    check(offer.directions == PV_LEDGE_DIR_RIGHT && d.pick(offer, false, 0), "cross attempt");
}

// One clean binding per case. Returning to the same geometry never revives
// a spent offer or restores the exclusive landing after a missed contact.
enum class Change {
    MenuTimeout, OtherDirection, Moved, FailedPick, MovedBack, FailedLaunch,
    Early, Late, Withdrawn, NoSample, MissContact, Thin, Layer, Translation
};
constexpr Change denials[]{
    Change::MenuTimeout, Change::OtherDirection, Change::Moved, Change::FailedPick, Change::MovedBack,
    Change::FailedLaunch, Change::Early, Change::Late, Change::Withdrawn, Change::NoSample,
    Change::MissContact, Change::Thin, Change::Layer, Change::Translation
};

template<class Driver>
void denial(Driver& d, Change which) {
    const auto size = static_cast<int>(d.frame().size);
    if (which == Change::Layer || which == Change::Translation) {
        const bool layer = which == Change::Layer;
        d.list = layer ? sides(size, true, false, true) : scene(high);
        placeLedge(d, 500 - size / 2, 360);
        ledgeWait(d, 800);
        d.list = layer ? sides(size, true, false) : scene({120, 360, 920, 650});
        for (unsigned i = 0; i < 7; ++i) {
            d.tick(200);
            check(d.support() == ledgeId && d.frame().event < PV_EVT_LEDGE_HIDE,
                  "layer or translation triggered shelter");
        }
        return;
    }
    atBank(d, false);
    ledgeWait(d, 800);
    if (which == Change::Thin) {
        d.list = scene({240, 46, 246, 52}, 64);
        d.list.add(ledgeId, {100,174,300,600}, room, {96});
        d.list.add(72, {332,174,532,600}, room, {96});
        check(!d.offer().token && d.support() == ledgeId, "thin mid-arc obstacle was ignored");
        return;
    }
    const auto offer = d.offer();
    check(offer.token && offer.directions == PV_LEDGE_DIR_RIGHT, "missing rejection fixture offer");
    if (which == Change::Moved) d.list = banks(false, false, false, 1);
    if (which == Change::FailedPick) d.list.fail();
    const auto accepted = d.pick(offer, which == Change::OtherDirection, which == Change::MenuTimeout ? 12000 : 0);
    if (which <= Change::FailedPick) {
        check(!accepted && !d.status().token && d.support() == ledgeId &&
              d.life().quiet_left_ms == 299200, "expired, unavailable or changed direction accepted");
        return;
    }
    check(accepted && d.status().phase == PV_LEDGE_PHASE_READY, "denial fixture preparation");
    if (which <= Change::Late) {
        if (which == Change::MovedBack) {
            d.list = banks(false, false, false, 1);
            d.tick(200);
            d.list = banks(false);
            d.tick(220);
        } else {
            d.tick(400);
            check(d.status().phase == PV_LEDGE_PHASE_READY, "400 ms sample gap lost preparation");
            if (which == Change::FailedLaunch) d.list.fail();
            d.tick(which == Change::Early ? 170 : which == Change::Late ? 171 : 20);
        }
        if (which == Change::Early)
            check(d.frame().has(PV_FLAG_CROSS_AIR), "150 ms verification was refused");
        else check(!d.status().token && d.support() == ledgeId && d.life().quiet_left_ms > 298000 &&
                   d.frame().event != PV_EVT_CROSS_READY, "veto retained jump or lost original support");
        return;
    }
    ledgeWait(d, 420);
    check(d.frame().event == PV_EVT_CROSS_AIR, "missing flight");
    const auto start = d.frame().x;
    if (which == Change::Withdrawn) {
        d.list = banks(false, false, true);
        d.tick(80);
        check(!d.status().contact_ms, "withdrawal retained prediction");
        const auto count = d.reads();
        for (int i = 0; i < 4; ++i) d.tick(16);
        check(d.reads() == count + 1, "zero contact triggered every frame");
        d.list = banks(false);
    } else if (which == Change::NoSample) {
        d.list.fail();
        d.tick(80);
        check(!d.status().contact_ms, "failed sample retained prediction");
        d.list = banks(false);
    } else {
        ledgeWait(d, 480);
        d.list.fail();
        d.tick(10);
        check(!d.support() && d.frame().has(PV_FLAG_CROSS_AIR), "stale contact");
        d.list = banks(false);
    }
    for (Time elapsed = 0; d.frame().has(PV_FLAG_CROSS_AIR) && elapsed < 1500; ) {
        check(d.frame().x >= start, "crossing reversed after loss");
        const auto dt = d.delay();
        check(dt && dt <= 16, "missing flight timer");
        d.tick(dt);
        elapsed += dt;
    }
    if (which == Change::MissContact)
        check(!d.support() && d.frame().y == 720 - size && d.frame().event == PV_EVT_LAND_HARD,
              "backdated catch after failed contact");
    else check(d.support() == 72 && d.frame().event == PV_EVT_LAND_CATCH_LEDGE,
               "reappearance restored a successful cross");
}
} // namespace pv::test
