#pragma once

#include "../src/surroundings.hpp"
#include <stdexcept>

namespace pv::test {

inline void deskSpace() {
    const auto check = [](bool value) {
        if (!value) throw std::runtime_error("unsafe or stale companion surface");
    };
    for (const unsigned dpi : {96u, 120u, 144u, 168u, 192u}) {
        const Area work{-2021, -1137, -101, -57};
        const DeskSpace desk{7, 2, work, {dpi}};
        constexpr Awake begin = 0xfffffff0ULL;
        DeskSurvey sample{desk, begin, {{}, false, false, false, true}, true};
        check(sample.fresh(desk, begin + 100));
        check(!sample.fresh(desk, begin + 101) && !sample.fresh(desk, begin - 1));
        for (int change = 0; change < 4; ++change) {
            auto live = desk;
            if (change == 0) ++live.epoch;
            if (change == 1) ++live.monitor;
            if (change == 2) ++live.work.bottom;
            if (change == 3) ++live.scale.dpi;
            check(!sample.fresh(live, begin));
        }
        sample.cover.reliable = false;
        check(!sample.fresh(desk, begin));
        sample.cover.reliable = true;
        const auto side = desk.scale.pixels(104);
        const Area body{-600, -300, -600 + side, -300 + side};
        WindowSnapshot frames;
        frames.add(1, {-750, body.bottom, 200, 200}, work, desk.scale);
        check(sample.free(frames, body));
        check(!sample.free(frames, {-200, -300, -100, -200}));
        check(!sample.free(frames, {-600, -300, -600, -200}));
        // A single covered physical pixel, including on a straddling window,
        // is enough to withdraw. An interrupted survey is never an empty one.
        frames.add(2, {body.right - 1, -301, 500, -200}, work, desk.scale);
        check(!sample.free(frames, body));
        frames = {};
        frames.fail();
        check(!sample.free(frames, body));
        sample.clear = false;
        check(!sample.fresh(desk, begin) && !sample.free({}, body));
    }
}

} // namespace pv::test
