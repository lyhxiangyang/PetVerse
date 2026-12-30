#pragma once
#include "scenes.hpp"

namespace pv::test {

// Inputs to a real poll, never a line selector. Start on the indicated
// fictional morning and let the public proactive protocol pick the line.
struct Invitation {
    unsigned line, seed, days, event;
    std::int64_t start() const { return 1704099600000LL + days * 86400000LL; }
};
constexpr Invitation invitations[] = {
    {7,19,11,1401}, {8,19,18,1402}, {9,4,5,1403}, {11,19,64,1401},
    {19,4,1,1404}, {20,4,14,1405}, {21,4,26,1406}, {22,4,6,1407},
    {23,19,0,1408}, {25,4,21,1409}, {26,4,57,1404}, {27,4,2,1403},
    {28,4,132,1410}, {29,19,1,1411}, {30,4,27,1402}, {35,19,0,1412}
};

template<class Driver>
void awaitInvitation(Driver& d, Invitation invitation) {
    const unsigned skips = invitation.line == 35 ? 46u : 0u;
    for (unsigned i = 0; i <= skips; ++i) {
        d.idle(i == skips);
        d.advance(i ? 59000 : 179000);
        d.command(Command::Sit);
        d.advance(1000);
        if (i < skips) check(!d.asking(), "unexpected early invitation");
    }
    check(d.asking() == invitation.line, "wrong invitation on recorded input");
}

template<class Driver>
void answerFrames(Driver& d, Invitation invitation) {
    const auto start = d.frame();
    check(!start.reduced && !transition(start) && start.event == invitation.event,
          "invitation answer did not start");
    d.painted();
    for (Time elapsed = 0; elapsed < 2000; ) {
        const Time delay = d.delay();
        check(delay && delay <= 2000 - elapsed, "no second answer pose");
        d.advance(delay);
        elapsed += delay;
        const auto& f = d.frame();
        check(!transition(f) && f.event == start.event && f.x == start.x && f.y == start.y &&
              f.facing_left == start.facing_left, "answer displaced pet or lost its clip");
        if (f.physical != start.physical) {
            d.painted();
            return;
        }
    }
    check(false, "answer never animated");
}

} // namespace pv::test
