#pragma once

#include "desktop.hpp"
#include "sprite.hpp"
#include <string>

namespace pv {

// The core checks continuous hit geometry. A Windows pointer reaches pixel
// centres only. Check that quantization doesn't change the winning part.
struct ChainZone {
    std::string part;
    std::array<double, 4> rect{};
    std::array<bool, 4> closed{true, true, false, false};

    bool covers(double u, double v, bool flip) const {
        const auto spans = [&](double x, unsigned a, unsigned b, bool mirror) {
            const double low = mirror ? 1 - rect[a] : rect[a];
            const double high = mirror ? 1 - rect[b] : rect[b];
            return (x > low || (closed[a] && x == low)) && (x < high || (closed[b] && x == high));
        };
        return spans(u, flip ? 2u : 0u, flip ? 0u : 2u, flip) && spans(v, 1, 3, false);
    }
};

struct ChainGeometry {
    struct Anchor {
        double u, v;
        std::string target;
    };
    struct Ending { unsigned first, second, reduced; };
    std::vector<unsigned> base;
    std::vector<ChainZone> zones;
    std::vector<Anchor> anchors;
    std::vector<Ending> endings;

    bool enabled() const { return !anchors.empty(); }

    const std::string* part(double u, double v, bool flip) const {
        for (const auto& zone : zones)
            if (zone.covers(u, v, flip)) return &zone.part;
        return nullptr;
    }

    static bool sourceHit(const Tile& tile, double u, double v) {
        const int cell = static_cast<int>(tile.strips.size());
        const int x = static_cast<int>(u * cell), y = static_cast<int>(v * cell);
        const auto strip = tile.strips.at(y);
        return x >= strip.begin && x < strip.end && tile.pixels.at(strip.offset + x - strip.begin).a >= 8;
    }

    bool reachable(double u, double v, bool flip, const Tile& source, const Pixel* pixels,
                   int side, Scale scale) const {
        if (!(u > 0 && u < 1 && v > 0 && v < 1) || side < 8) return false;
        const double x = u * side, y = v * side;
        const int ix = static_cast<int>(x), iy = static_cast<int>(y);
        const double radius = 8.0 * scale.dpi / 96;
        if (std::min({x, y, side - x, side - y}) < radius ||
            !hasInk(pixels, side, ix, iy) || pixels[iy * side + ix].a < 8) return false;
        const auto target = part(u, v, flip);
        const double cx = (ix + .5) / side, cy = (iy + .5) / side;
        const auto hit = part(cx, cy, flip);
        return target && hit && *target == *hit && sourceHit(source, flip ? 1 - cx : cx, cy);
    }

    bool matches(const Frame& frame, const PvChainState& state, const Atlas& atlas, const Pixel* pixels,
                 int side, Scale scale) const {
        return frame.event == PV_EVT_POSE_BASE && frame.zoneSet &&
               frame.has(PV_FLAG_TAPPABLE) && !frame.has(PV_FLAG_TRANSITION) &&
               side == scale.pixels(frame.size) &&
               std::find(base.begin(), base.end(), frame.physical) != base.end() &&
               reachable(state.u, state.v, frame.facing_left != 0, atlas[frame.physical], pixels, side, scale);
    }

    void validate(const Atlas& atlas) const {
        if (!enabled()) return;
        // Check original alpha too. Box filtering can fill a transparent
        // hole in the source, or erase a point even when the source is ink.
        std::vector<Pixel> pixels;
        for (const auto tile : base) {
            const auto& source = atlas[tile];
            for (const auto& anchor : anchors) {
                if (!sourceHit(source, anchor.u, anchor.v))
                    throw std::runtime_error("transparent chain source");
            }
            for (const int side : {96, 104}) {
                pixels.resize(side * side);
                for (const bool flip : {false, true}) {
                    rasterize(atlas, tile, pixels.data(), side, flip, false);
                    for (const auto& anchor : anchors) {
                        const double u = flip ? 1 - anchor.u : anchor.u;
                        const auto target = part(u, anchor.v, flip);
                        if (!target || *target != anchor.target ||
                            !reachable(u, anchor.v, flip, source, pixels.data(), side, {96}))
                            throw std::runtime_error("unreachable chain anchor");
                    }
                }
            }
        }
        for (const auto& end : endings) {
            const int cell = static_cast<int>(atlas[end.first].strips.size());
            for (const int side : {96, 104, cell}) {
                pixels.resize(side * side);
                std::vector<Pixel> first(pixels.size());
                rasterize(atlas, end.first, first.data(), side, false, false);
                const auto empty = [](const std::vector<Pixel>& image) {
                    return std::none_of(image.begin(), image.end(), [](Pixel p) { return p.a >= 8; });
                };
                if (empty(first)) throw std::runtime_error("invisible chain opening");
                for (const bool flip : {false, true}) {
                    rasterize(atlas, end.second, pixels.data(), side, flip, false);
                    const auto indistinguishable = [](Pixel p, Pixel q) {
                        return std::max({std::abs(p.a - q.a), std::abs(p.b - q.b),
                                         std::abs(p.g - q.g), std::abs(p.r - q.r)}) < 8;
                    };
                    if (empty(pixels) || std::equal(first.begin(), first.end(), pixels.begin(), indistinguishable))
                        throw std::runtime_error("missing, duplicate or mirrored chain beat");
                }
                rasterize(atlas, end.reduced, pixels.data(), side, false, false);
                if (empty(pixels)) throw std::runtime_error("invisible reduced chain ending");
            }
        }
    }
};

} // namespace pv
