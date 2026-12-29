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
void answerFrames(Driver& d, Invitation invitation, bool rain) {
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
            // In addition to animation, check the intended pose at its
            // authored instant, including B07 and B11 sharing cozy.
            struct Pose { unsigned line, star, wet; Time starAt, wetAt; };
            constexpr Pose poses[] = {{7,21,210,250,500}, {11,21,210,250,500},
                                      {20,46,212,0,525}, {21,6,213,200,220}, {35,162,53,750,510}};
            for (const auto& pose : poses) if (invitation.line == pose.line) {
                const auto at = rain ? pose.wetAt : pose.starAt;
                if (!at) check(start.physical == pose.star, "look at shadow");
                else {
                    check(at >= elapsed, "missed invitation key frame");
                    if (at != elapsed) d.advance(at - elapsed);
                    const auto& key = d.frame();
                    check(key.event == start.event && !transition(key) && key.x == start.x && key.y == start.y &&
                          key.facing_left == start.facing_left && key.physical == (rain ? pose.wet : pose.star),
                          "incorrect invitation key frame");
                    d.painted();
                }
            }
            return;
        }
    }
    check(false, "answer never animated");
}

} // namespace pv::test
