#pragma once

#include "play.hpp"
#include "../src/blow_input.hpp"

namespace pv::test {

struct EndingCase {
    const char* label;
    unsigned event, phase, action, first, second, still;
    Time beat, duration;
};
constexpr EndingCase endings[2][2]{
    {{"lift", PV_EVT_BUBBLE_LIFT, PV_BUBBLE_LIFTING, 85, 255, 59, 255, 460, 1250},
     {"pop", PV_EVT_BUBBLE_POP, PV_BUBBLE_POPPING, 86, 198, 197, 189, 190, 1000}},
    {{"lift", PV_EVT_BUBBLE_LIFT, PV_BUBBLE_LIFTING, 96, 214, 215, 216, 200, 1130},
     {"pop", PV_EVT_BUBBLE_POP, PV_BUBBLE_POPPING, 97, 217, 218, 218, 210, 1100}}
};

// The same assertions run through the hidden Win32 controls and the portable
// ABI stream. The expected physical cells and authored times are independent
// of the atlas loader, step result and next wake.
template<class Driver>
void blowEndings(Driver& d, bool wet, bool flip, bool reduced, std::bitset<actionCount>& actions) {
    const auto before = d.life();
    const auto side = d.frame().size;
    d.openPanel();
    const auto initial = d.bubbleState();
    check(initial.token && !initial.round && (initial.flags & PV_BUBBLE_CAN_BLOW) &&
          ((initial.flags & PV_BUBBLE_REDUCED) != 0) == reduced, "wrong initial bubble");
    unsigned round = 0;
    for (const auto& e : endings[wet ? 1 : 0]) {
        const bool wind = e.event == PV_EVT_BUBBLE_LIFT;
        const auto phase = [&](unsigned expected, unsigned size) {
            const auto s = d.bubbleState();
            check(s.token == initial.token && s.phase == expected && s.round == round &&
                  s.size_permille == size, "wrong bubble phase, size or round");
        };
        const auto pose = [&](unsigned expected) {
            const auto& f = d.frame();
            check(f.size == side && f.event == e.event && f.action == e.action && !f.zoneSet &&
                  f.physical == (reduced ? e.still : expected) && !transition(f) &&
                  f.facing_left == static_cast<unsigned>(flip) && (f.reduced != 0) == reduced &&
                  !f.has(PV_FLAG_HOVER_ELIGIBLE), "wrong bubble outcome frame");
            if (!wet) {
                checkFrame(f);
                actions.set(actionIndex(f.action));
            }
            d.verifyPixels();
        };
        d.fixed();
        ++round;
        phase(PV_BUBBLE_WAIT_WIND, 600);
        check(d.delay() == 2400 && (d.bubbleState().flags & PV_BUBBLE_CAN_WIND), "wrong wind deadline");
        d.tick(2399);
        phase(PV_BUBBLE_WAIT_WIND, 600);
        check(d.delay() == 1, "missed last wind chance");
        if (wind) d.wind();
        else d.tick(1);
        phase(e.phase, 600);
        pose(e.first);
        check(d.delay() == (reduced ? e.duration : e.beat), "wrong bubble first wake");
        d.record(e, reduced ? 0u : 1u);
        d.tick(e.beat - 1);
        pose(e.first);
        d.tick(1);
        pose(e.second);
        if (!reduced) d.record(e, 2);
        d.tick(e.duration - e.beat - 1);
        phase(e.phase, 600);
        if (reduced) pose(e.still);
        d.tick(1);
        phase(PV_BUBBLE_READY, 0);
        check(d.frame().event == PV_EVT_POSE_BASE && d.delay() == 12000, "bubble readiness or idle clock");
    }
    const auto after = d.life();
    check(before.quiet_left_ms > 8000 && after.quiet_left_ms == before.quiet_left_ms -
          (4799 + endings[wet ? 1 : 0][0].duration + endings[wet ? 1 : 0][1].duration) &&
          before.calm_habit == after.calm_habit && before.play_habit == after.play_habit &&
          after.reward_left_ms == 0, "bubble interrupted manual hold or awarded points");
    d.tick(11999);
    check(d.bubbleState().phase == PV_BUBBLE_READY && d.delay() == 1, "early ready expiry");
    d.tick(1);
    check(!d.bubbleState().token, "late ready expiry");
}

template<class Driver>
void holdBoundaries(Driver& d, bool reduced) {
    d.openPanel();
    const auto token = d.bubbleState().token;
    for (unsigned i = 0; i < 32; ++i)
        check(d.bubbleState().token == token && d.delay() == 12000, "STATE changed idle deadline");
    d.beginBlow();
    const auto sample = [&](unsigned size, Time wake = 0) {
        const auto s = d.bubbleState();
        check(s.phase == PV_BUBBLE_BLOWING && s.round == 1 && s.size_permille == size &&
              s.token == token && (!wake || d.delay() == wake), "bubble hold size or wake");
    };
    sample(250, reduced ? 600 : 180);
    d.tick(180);
    sample(250);
    d.tick(419);
    sample(reduced ? 250 : 471);
    d.tick(1);
    sample(reduced ? 600 : 471, reduced ? 600 : 0);
    d.tick(599);
    sample(reduced ? 600 : 788);
    d.tick(1);
    sample(reduced ? 1000 : 788, reduced ? 3800 : 0);
    d.tick(399);
    sample(reduced ? 1000 : 999);
    d.tick(1);
    sample(1000, 3400);
    d.tick(3399);
    sample(1000, 1);
    d.tick(1);
    const auto expired = d.bubbleState();
    check(expired.phase == PV_BUBBLE_IDLE && (expired.flags & PV_BUBBLE_HOLD_EXPIRED) &&
          (expired.flags & PV_BUBBLE_CAN_BLOW) && !expired.size_permille && d.delay() == 12000,
          "hold expiration triggered a response");
    d.lostUp();
    d.beginBlow();
    d.tick(179);
    d.releaseBlow();
    const auto wait = d.bubbleState();
    check(wait.phase == PV_BUBBLE_WAIT_WIND && wait.round == 2 && wait.size_permille == 250 &&
          !(wait.flags & PV_BUBBLE_HOLD_EXPIRED) && d.delay() == 2400, "lost up recovery or small bubble");
    d.tick(5000);
    check(d.bubbleState().phase == PV_BUBBLE_READY && d.frame().event == PV_EVT_POSE_BASE &&
          d.delay() < 12000, "late frame replayed the ending or extended the idle clock");
    d.dismissPanel();
}
} // namespace pv::test
