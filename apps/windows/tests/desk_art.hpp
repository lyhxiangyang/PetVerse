#pragma once

#include "../src/desk_art.hpp"

namespace pv::test {

inline void deskArt() {
    const auto verify = [](bool ok) { if (!ok) throw std::runtime_error("desk ornament"); };
    for (unsigned dpi : {96u, 120u, 144u, 192u}) for (int size : {96,104}) {
        const int side = Scale{dpi}.pixels(size);
        std::vector<Pixel> base(side * side), layer(side * side);
        for (unsigned kind = PV_DESK_TIDY; kind <= PV_DESK_MISHAP; ++kind) {
            PvDesktopState s{};
            s.scene = kind;
            s.phase = PV_DESK_ACTIVITY;
            s.flags = PV_DESK_SAFE;
            Frame f;
            s.event = f.event = PV_EVT_POSE_BASE;
            verify(desk_art::scene(s, f) == kind);
            f.reduced = 1;
            verify(!desk_art::scene(s, f));
            f.reduced = 0;
            s.flags |= PV_DESK_HIDE;
            verify(!desk_art::scene(s, f));
            for (bool left : {false, true}) {
                verify(desk_art::paint(layer.data(), base.data(), side, kind, 1, left));
                int ink = 0;
                for (int i = 0; i < side * side; ++i) if (layer[i].a) {
                    verify(layer[i].premultiplied() && ((i % side < side / 2) == left));
                    ++ink;
                }
                verify(ink > 12);
            }
        }
        for (unsigned gift = PV_DESK_STAR; gift <= PV_DESK_LETTER; ++gift) {
            PvDesktopState s{};
            s.flags = PV_DESK_SAFE;
            s.phase = PV_DESK_GIFT;
            s.gift = gift;
            Frame frame;
            frame.event = s.event = PV_EVT_POSE_BASE;
            verify(desk_art::paint(layer.data(), base.data(), side, desk_art::scene(s, frame), 0, false));
            s.phase = PV_DESK_IDLE;
            verify(!desk_art::scene(s, frame));
        }
        std::fill(base.begin(), base.end(), desk_art::paper);
        verify(!desk_art::paint(layer.data(), base.data(), side, PV_DESK_TIDY, 0, false));
    }
}

} // namespace pv::test
