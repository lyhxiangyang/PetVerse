#pragma once

#include "chain_geometry.hpp"

namespace pv::chain_art {

// Distances are in logical points. A light keyline and a dark inner stroke
// keep the same static drawing readable on a light or dark desktop.
inline Pixel sample(unsigned mark, double x, double y) {
    constexpr Pixel snow{245, 253, 255, 255}, ink{94, 48, 55, 255};
    constexpr Pixel honey{65, 192, 255, 255}, aqua{246, 208, 66, 255};
    const auto band = [&](double d, Pixel fill) {
        return d > 2.05 ? Pixel{} : d > .95 ? snow : d > -.35 ? ink : fill;
    };
    switch (mark) {
    case PV_CHAIN_MARK_FEATHER: {
        // Leaned vane, two cuts in the trailing edge, and an exposed quill.
        const double u = .8 * x + .6 * y, v = -.6 * x + .8 * y;
        const double spine = u - .035 * v * v + .5;
        const double vane = std::hypot(u, (v + 1.15) * .63) - 3.85;
        const double stem = std::hypot(spine, std::max(0., std::abs(v - 1.8) - 5.0)) - .45;
        if (vane < -.2 && (std::abs(spine) < .56 ||
            (u < 0 && std::abs(v - .65 * u - 1.3) < .6) ||
            (u > 0 && std::abs(v + .65 * u - 2.1) < .55))) return ink;
        return band(std::min(vane, stem), u < 0 ? Pixel{255, 226, 191, 255} : snow);
    }
    case PV_CHAIN_MARK_STAR: {
        // Distance to one edge of a folded five-point star.
        constexpr double turn = 1.2566370614359172;
        const double a = std::abs(std::remainder(std::atan2(x, -y), turn));
        const double r = std::hypot(x, y), u = r * std::sin(a), v = r * std::cos(a);
        constexpr double dx = 2.116, dy = -4.088;
        const double t = std::clamp((u * dx + (v - 7) * dy) / (dx * dx + dy * dy), 0., 1.);
        const double d = std::hypot(u - t * dx, v - 7 - t * dy);
        return band((v - 7) * dx > u * dy ? d : -d, y < -1 ? Pixel{139, 233, 255, 255} : honey);
    }
    case PV_CHAIN_MARK_DROP: {
        const double d = y < -.5 ? std::max(std::abs(x) * .8 - (y + 7.5) * .60, -7.3 - y)
                                 : std::hypot(x, y - 2.1) - 5;
        return band(d, std::hypot(x + 2, y - 1.5) < 1.35 ? snow : aqua);
    }
    case PV_CHAIN_MARK_RIPPLE: {
        const double d = std::abs(std::hypot(x, (y - 2.4) * 1.85) - 5.8) * .86 - 1.05;
        const double bead = std::hypot(x, y + 4.4) - 2.35;
        return band(std::min(d, bead), y < -2 ? aqua : Pixel{230, 244, 136, 255});
    }
    case PV_CHAIN_MARK_RING:
        return band(std::abs(std::hypot(x, y) - 5.6) - 1.65, honey);
    default: return {};
    }
}

inline void paint(Pixel* layer, int side, Scale scale, const PvChainState& state) {
    std::fill_n(layer, side * side, Pixel{});
    const double cx = state.u * side, cy = state.v * side;
    const double pixel = 96. / scale.dpi;
    const double unit = std::min({cx, cy, side - cx, side - cy}) * pixel < 10 ? pixel * 1.25 : pixel;
    const int radius = scale.pixels(10) + 1;
    const int x0 = static_cast<int>(cx), y0 = static_cast<int>(cy);
    for (int y = std::max(0, y0 - radius); y < std::min(side, y0 + radius + 1); ++y) {
        for (int x = std::max(0, x0 - radius); x < std::min(side, x0 + radius + 1); ++x) {
            if ((std::abs(x + .5 - cx) + .5) * pixel > 10 ||
                (std::abs(y + .5 - cy) + .5) * pixel > 10) continue;
            unsigned b = 0, g = 0, r = 0, a = 0;
            for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
                const auto p = sample(state.mark, (x + (i + .5) / 4 - cx) * unit,
                                                  (y + (j + .5) / 4 - cy) * unit);
                b += p.b; g += p.g; r += p.r; a += p.a;
            }
            const auto mean = [](unsigned value) { return static_cast<std::uint8_t>((value + 8) / 16); };
            layer[y * side + x] = {mean(b), mean(g), mean(r), mean(a)};
        }
    }
}

// Only for offscreen evidence. The live host never paints into the input DIB.
inline Pixel over(Pixel p, Pixel background) {
    const auto blend = [p](unsigned a, unsigned b) {
        return static_cast<std::uint8_t>(a + (b * (255 - p.a) + 127) / 255);
    };
    return {blend(p.b, background.b), blend(p.g, background.g), blend(p.r, background.r), blend(p.a, background.a)};
}
} // namespace pv::chain_art
