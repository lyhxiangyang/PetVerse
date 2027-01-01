#pragma once
#include "../src/desk_dialog.hpp"

namespace pv::test {
inline void deskDialog() {
    for (unsigned dpi : {96u, 120u, 144u, 192u}) {
        const Scale scale{dpi};
        const DeskSpace live{1, 2, {-1900,-1400,-400,-200}, scale};
        DeskBatch batch{};
        batch.survey = {live, 20, {{},false,false,false,true}, true};
        const Point pet{-1300,-900};
        const auto layout = [&] { return deskPlacement(batch, live, 20, pet, scale.pixels(96), true); };
        const auto above = layout();
        if (!above || above->place.below || above->physical(above->accept).right >=
            above->physical(above->later).left) throw std::runtime_error("desktop button placement");
        batch.windows.add(5, {-1510,-1210,-840,-920}, live.work, scale);
        const auto below = layout();
        if (!below || !below->place.below) throw std::runtime_error("covered context placement");
        batch.windows.add(6, {-1510,-706,-840,-300}, live.work, scale);
        if (layout()) throw std::runtime_error("blocked context obscured window");
    }
}
} // namespace pv::test
