#pragma once

#include "sprite.hpp"

namespace pv {

// Only the image layer sees decoded alpha. Use the same visibility test as
// the pack author tool, on the actual premultiplied Windows raster.
struct BlowGeometry {
    struct Clip {
        std::vector<unsigned> frames;
        unsigned reduced = 0;
        unsigned at(std::size_t i) const { return frames.at(std::min(i, frames.size() - 1)); }
    };
    std::array<Clip, 2> clips{};
    bool available = false;
    using Image = std::vector<Pixel>;

    static bool distinct(const Image& a, const Image& b, int side) {
        // Twelve visible differences on each backing, in BOTH orientations.
        // Alpha alone or a reflected copy can't supply the second beat.
        for (bool flip : {false, true}) for (bool light : {false, true}) {
            unsigned count = 0;
            for (int y = 0; y < side && count < 12; ++y) for (int x = 0; x < side; ++x) {
                const auto p = a[y * side + x], q = b[y * side + (flip ? side - 1 - x : x)];
                const int bias = light ? q.a - p.a : 0;
                if (std::max({std::abs(p.b - q.b + bias), std::abs(p.g - q.g + bias),
                              std::abs(p.r - q.r + bias)}) >= 16) ++count;
            }
            if (count < 12) return false;
        }
        return true;
    }

    void validate(const Atlas& atlas) const {
        if (!available) return;
        const auto& lift = clips[0];
        const auto& pop = clips[1];
        const int cell = static_cast<int>(atlas[lift.at(0)].strips.size());
        for (int side : {cell, 96, 104}) {
            const auto draw = [&](unsigned index) {
                Image image(static_cast<std::size_t>(side * side));
                rasterize(atlas, index, image.data(), side, false, false);
                if (std::none_of(image.begin(), image.end(), [](Pixel p) { return p.a >= 8; }))
                    throw std::runtime_error("invisible bubble artwork");
                return image;
            };
            const auto a = draw(lift.at(0)), b = draw(lift.at(1));
            const auto c = draw(pop.at(0)), d = draw(pop.at(1));
            if (!distinct(a, b, side) || !distinct(c, d, side) ||
                !distinct(draw(lift.reduced), draw(pop.reduced), side))
                throw std::runtime_error("indistinguishable or mirrored bubble artwork");
            bool different = distinct(a, c, side) || distinct(b, d, side);
            // Shared opening poses are legal if a later beat separates the endings.
            const auto n = std::max(lift.frames.size(), pop.frames.size());
            for (std::size_t i = 2; !different && i < n; ++i)
                if (lift.at(i) != pop.at(i)) different = distinct(draw(lift.at(i)), draw(pop.at(i)), side);
            if (!different) throw std::runtime_error("identical bubble endings");
        }
    }
};
} // namespace pv
