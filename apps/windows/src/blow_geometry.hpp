#pragma once

#include "sprite.hpp"

namespace pv {

// Only the image layer sees decoded alpha. Check the two directly bound
// endings at source resolution and at the two actual presentation sizes.
struct BlowGeometry {
    struct Clip { unsigned first, second, reduced; };
    std::array<Clip, 2> clips{};
    bool available = false;

    void validate(const Atlas& atlas) const {
        if (!available) return;
        const int cell = static_cast<int>(atlas[clips.front().first].strips.size());
        for (int side : {cell, 96, 104}) {
            using Image = std::vector<Pixel>;
            const auto count = static_cast<std::size_t>(side * side);
            const auto draw = [&](unsigned index) {
                Image image(count);
                rasterize(atlas, index, image.data(), side, false, false);
                if (std::none_of(image.begin(), image.end(), [](Pixel p) { return p.a >= 8; }))
                    throw std::runtime_error("invisible bubble artwork");
                return image;
            };
            const auto differs = [&](const Image& a, const Image& b) {
                for (const bool flip : {false, true}) {
                    std::size_t changed = 0;
                    for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
                        const auto p = a[y * side + x], q = b[y * side + (flip ? side - 1 - x : x)];
                        if (std::max({std::abs(p.a - q.a), std::abs(p.b - q.b),
                                      std::abs(p.g - q.g), std::abs(p.r - q.r)}) >= 16) ++changed;
                    }
                    if (changed < std::max<std::size_t>(3, count / 1000)) return false;
                }
                return true;
            };
            const auto a = draw(clips[0].first), b = draw(clips[0].second);
            const auto c = draw(clips[1].first), d = draw(clips[1].second);
            if (!differs(a, b) || !differs(c, d) || (!differs(a, c) && !differs(b, d)) ||
                !differs(draw(clips[0].reduced), draw(clips[1].reduced)))
                throw std::runtime_error("indistinguishable or mirrored bubble artwork");
        }
    }
};

} // namespace pv
