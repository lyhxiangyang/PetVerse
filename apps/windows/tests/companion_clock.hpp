#pragma once

#include "../src/companion.hpp"

namespace pv::test {

inline void companionClock() {
    const auto check = [](bool ok, const char* why) { if (!ok) throw std::runtime_error(why); };
    constexpr Awake start = 0x1fffffff0ULL;
    for (const Time first : {0u, 0x7ffffff0u, 0xfffffff0u}) {
        for (const Time interval : {1u, 200u, 500u, 900u, 2000u}) {
            PvCompanionState s{};
            s.phase = PV_COMPANION_PHASE_RHYTHM_OFFER;
            s.left_ms = 4500;
            s.token = 13;
            PlayCue cue;
            cue.show(s, start, first);
            cue.show(s, start + 15, first + 15);
            check(cue.until == start + 4500 && cue.presented == first &&
                  cue.accepts(s, start + 4399, start + 4499, first + 4499, first + 4499) &&
                  !cue.accepts(s, start + 4398, start + 4499, first + 4499, first + 4499) &&
                  !cue.accepts(s, start + 4499, start + 4500, first + 4499, first + 4500) &&
                  !cue.accepts(s, start, start + 16, first - 1, first + 16) &&
                  !cue.accepts(s, start, start + 16, first + 17, first + 16) &&
                  !cue.accepts(s, start, start + 16, first + 1, first + 0x80000000u),
                  "stale or extended companion invitation");
            ++s.token;
            check(!cue.accepts(s, start, start + 16, first + 16, first + 16), "stale cue token");
            s.phase = PV_COMPANION_PHASE_RHYTHM_HELD;
            PlayPress press{12, s.token, 31, s.phase, start, 0, first, interval};
            check(press.matches(12, s, 31) && !press.matches(11, s, 31) &&
                  !press.matches(12, s, 32) && !press.expired(start + 600) &&
                  press.delay(start + 600) == 1 && press.expired(start + 601), "held press lease");
            press.confirm = start + 600 + interval;
            check(!press.expired(start + 601) && press.delay(start + 600) == interval,
                  "released press lost system double-click interval");
            s.phase = PV_COMPANION_PHASE_RHYTHM_LISTEN;
            check(!press.matches(12, s, 31), "old press phase");
            press.phase = s.phase;
            press.confirm = 0;
            check(!press.expired(start + 1500) && !press.delay(start + 1500), "long beat became ordinary hold");
            Gesture g;
            g.down({500,380}, first, {interval, 2, 3, 4, 5}, 31);
            check(!g.move({503,384}) && g.up() == Release::Pending &&
                  g.pairs({502,383}, first + interval) && !g.pairs({503,383}, first + interval) &&
                  !g.pairs({502,384}, first + interval) && !g.pairs({500,380}, first + interval + 1) &&
                  !g.pairs({500,380}, first - 1), "wrapped double-click bounds");
        }
    }
    for (int size : {96, 104}) for (unsigned dpi : {96u, 120u, 144u, 192u}) {
        const auto n = Scale{dpi}.pixels(size);
        const companion_art::Body right{n, double(size), false}, left{n, double(size), true};
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
            const double dx = (x + .5) * size / n - .55 * size;
            const double dy = (y + .5) * size / n - .72 * size;
            const bool in = dx * dx + dy * dy <= 100;
            check(right.inside({x,y}) == in && left.inside({n-1-x,y}) == in, "DPI hit or mirror mismatch");
        }
        std::vector<Pixel> pixels(n * n, {5, 7, 7, 8});
        check(right.supported(pixels.data()), "alpha 8 backing refused");
        pixels[static_cast<int>(n * .72) * n + static_cast<int>(n * .55)].a = 7;
        check(!right.supported(pixels.data()), "unsupported pixel in cue");
    }
}

} // namespace pv::test
