#pragma once
#include "play.hpp"

namespace pv::test {

// Cross-check the displayed-frame gate with both native input paths. The
// two authored windows are different, including their last valid frame.
inline void inviteBoundaries(const Pack& pack, int size, bool rain) {
    const auto start = rain ? 360u : 417u;
    const auto end = rain ? 3360u : 3300u;
    for (const auto ms : {start - 1, start, end - 1, end}) {
        for (const bool physical : {false, true}) {
            std::unique_ptr<void, decltype(&pv_close)> session{
                openSession(":memory:", pack.handle.get(), PV_OPEN_PREVIEW), pv_close};
            auto* core = session.get();
            syncLife(core);
            pv_bounds(core, 0, 0, 1000, 720);
            check(!pv_adopt(core, ""), "invite fixture");
            const auto epoch = epochOf(core);
            PvFrameEx shown{};
            check(!pv_command(core, epoch, id(size == 96 ? Command::Small : Command::Large)) &&
                  !pv_command(core, epoch, id(Command::Find)) && !pv_step_v2(core, 0, &shown) &&
                  Frame(shown).has(PV_FLAG_CAN_PERFORM), "invite placement");
            check(!pv_perform(core, epoch, 0), "invite route");
            const bool valid = ms >= start && ms < end;
            check(!pv_step_v2(core, ms, &shown) && Frame(shown).valid(pack.info) &&
                  Frame(shown).has(PV_FLAG_CAN_ACCEPT) == valid, "accept window");
            const MenuTouch offer(Frame(shown), pv_support(core), true);
            const auto ticket = physical ? pv_probe_touch_v2(core, &shown, .5, .5) :
                                           pv_probe_intent(core, &shown, PV_INTENT_ACCEPT);
            if (valid) {
                check(offer.intent == PV_INTENT_ACCEPT && ticket && pv_commit_touch(core, ticket) >= 0 &&
                      !pv_step_v2(core, 0, &shown) && shown.event == PV_EVT_INVITE_HIT &&
                      pv_commit_touch(core, ticket) < 0, "displayed high-five or ticket replay");
            } else {
                check(offer.intent != PV_INTENT_ACCEPT && (physical || !ticket), "wrong acceptance intent");
                if (ticket) {
                    check(pv_commit_touch(core, ticket) >= 0 && !pv_step_v2(core, 0, &shown) &&
                          shown.event != PV_EVT_INVITE_HIT, "early or late body acceptance");
                }
            }
        }
    }
    std::cout << "PASS " << (rain ? "qingya" : "starmoon") << " " << size << " body + keyboard ["
              << start << "," << end << ") and one-shot commit" << std::endl;
}

// Extra C ABI probes exercise the host assumptions independently of Win32.
// Geometry may arrive early through an input or a display notification.
inline void playBoundaries(const Pack& pack, int size) {
    for (const auto cadence : {100u, 200u, 250u}) {
        for (const auto delay : {320u, 600u, 601u}) {
            PlayStream d(pack, size);
            d.place();
            for (const auto dx : {1, 26, 51}) {
                d.list = platform(dx);
                d.sample(cadence);
                check((d.frame().event == PV_EVT_RIDE_RIGHT) == (dx == 51),
                      "ride displacement, cadence or jitter");
            }
            d.sample(delay);
            check((d.frame().event == PV_EVT_RIDE_STOP) == (delay <= 600), "late or missing brake");
            d.sample(200);
            check(d.frame().event != PV_EVT_RIDE_RIGHT, "stale ride restarted");
        }
    }
    for (const auto elapsed : {449u, 450u, 1800u, 1801u}) {
        PlayStream d(pack, size);
        d.command(Command::Find);
        d.begin(300, 210);
        d.move(380, 210, elapsed / 3, false);
        d.move(300, 210, elapsed / 3, false);
        d.move(380, 210, elapsed - 2 * (elapsed / 3), false);
        const bool swing = elapsed >= 450 && elapsed <= 1800;
        check((d.frame().event == PV_EVT_DRAG_SWING) == swing, "swing time boundary");
        d.tick(1);
        check((d.frame().event == PV_EVT_DRAG_SWING) == swing, "still pointer changed swing");
    }
    const double halfBody = size * 5.0 / 12.0;
    for (const double drift : {halfBody - .25, halfBody, halfBody + .25}) {
        PlayStream d(pack, size);
        d.command(Command::Find);
        d.begin(300, 0);
        d.move(380, drift, 200, false);
        d.move(300, 0, 200, false);
        d.move(380, 0, 200, false);
        check((d.frame().event == PV_EVT_DRAG_SWING) == (drift < halfBody),
              "vertical swing boundary");
    }
    {
        PlayStream d(pack, size);
        d.command(Command::Find);
        d.begin(300, 210);
        d.move(380, 210, 200, false);
        d.move(300, 210, 200, false);
        d.boundary();
        d.move(380, 210, 200, false);
        check(d.frame().event != PV_EVT_DRAG_SWING && d.frame().x == 380, "cross-screen swing");
        d.cancelDrag();
    }
    {
        PlayStream d(pack, size);
        d.place();
        d.list = platform(60, 0, 10);
        d.sample(200);
        check(d.frame().event != PV_EVT_RIDE_RIGHT && d.support() == ledgeId, "ride on resized support");
        d.boundary();
        d.list = platform(120, 0, 10);
        d.sample(200);
        check(d.frame().x == 500 && d.frame().event != PV_EVT_RIDE_RIGHT, "blocked sample began ride");
        d.list = platform(180, 0, 10);
        d.sample(200);
        check(d.frame().event == PV_EVT_RIDE_RIGHT, "new motion ignored after boundary");
        d.list = {};
        d.sample(200);
        check(!d.support() && d.frame().has(PV_FLAG_AIRBORNE) && d.frame().event != PV_EVT_RIDE_RIGHT,
              "ride survived support loss");
    }
    PlayStream d(pack, size);
    d.pressDuringEcho();
    std::cout << "PASS " << pack.text(PV_TEXT_DISPLAY_NAME, 0) << " awake boundaries " << size
              << "pt, 100/200/250 ms, 320/600/601, jitter, resize, reset, 449/450/1800/1801, "
                 "strict vertical swing limit, probe-close-commit\n";
}
} // namespace pv::test
