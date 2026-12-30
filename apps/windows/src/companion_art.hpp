#pragma once

#include "desktop.hpp"
#include "sprite.hpp"

namespace pv::companion_art {

// The final mirror bit already accounts for the pack's native direction.
// All tests, the overlay and PRESS use pixel centres on the same square.
struct Body {
    int side;
    double size;
    bool left;
    double u() const { return left ? .45 : .55; }
    static constexpr double v = .72;
    double dx(double x) const { return (x / side - u()) * size; }
    double dy(double y) const { return (y / side - v) * size; }
    bool inside(Point p) const {
        return side > 0 && std::hypot(dx(p.x + .5), dy(p.y + .5)) <= 10;
    }
    Area bounds() const {
        const int x = static_cast<int>(side * u()), y = static_cast<int>(side * v);
        const int r = static_cast<int>(std::ceil(side * 10 / size)) + 1;
        return {x - r, y - r, x + r + 1, y + r + 1};
    }
    bool supported(const Pixel* pixels) const {
        if (!pixels || side < 8 || (size != 96 && size != 104)) return false;
        const auto box = bounds();
        if (box.left < 0 || box.top < 0 || box.right > side || box.bottom > side) return false;
        const int cx = static_cast<int>(side * u()), cy = static_cast<int>(side * v);
        for (int y = box.top; y < box.bottom; ++y) for (int x = box.left; x < box.right; ++x) {
            if (pixels[y * side + x].a < 8 &&
                (inside({x,y}) || (std::abs(x - cx) <= 1 && std::abs(y - cy) <= 1))) return false;
        }
        return true;
    }
};

inline bool supported(const Atlas& atlas, const std::vector<unsigned>& base, Scale scale) {
    if (base.empty()) return false;
    std::vector<Pixel> image;
    for (int size : {96, 104}) {
        const int side = scale.pixels(size);
        if (side < 8 || side > 2048) return false;
        image.resize(static_cast<std::size_t>(side * side));
        for (const auto cell : base) for (bool left : {false, true}) {
            rasterize(atlas, cell, image.data(), side, left, false);
            if (!Body{side, double(size), left}.supported(image.data())) return false;
        }
    }
    return true;
}

struct Cue {
    bool bubble, listen;
    unsigned count;
    double grow;
    double bounce[3]{};

    Cue(const PvCompanionState& s, Time elapsed)
        : bubble(s.phase == PV_COMPANION_PHASE_BUBBLE_OFFER ||
                 s.phase == PV_COMPANION_PHASE_BUBBLE_HELD),
          listen(s.phase == PV_COMPANION_PHASE_RHYTHM_LISTEN), count(s.count),
          grow(std::min(1., elapsed / 360.)) {
        grow = grow * (2 - grow);
        for (unsigned i = 0; i < 3; ++i)
            bounce[i] = std::max(0., std::cos((elapsed - 240. * i) * .005236));
    }

    Pixel sample(double x, double y) const {
        constexpr Pixel ink{92, 49, 63, 255}, white{255, 255, 255, 255};
        constexpr Pixel gold{69, 194, 255, 255}, cream{173, 246, 255, 255};
        const double r = std::hypot(x, y);
        if (bubble) {
            const double radius = 3.8 + 4.9 * grow;
            const double h = y - (1 - grow) * 2.6;
            const double d = std::hypot(x, h);
            if (d > radius || (grow < .7 && h > radius * (grow * 2 - .42))) return {};
            if (d > radius - 1) return ink;
            if (d > radius - 2.35)
                return h > radius * .28 ? Pixel{255, 176, 207, 255} : Pixel{255, 241, 151, 255};
            if (std::hypot(x + .37 * radius, h + .36 * radius) < 1.4 ||
                std::hypot(x + .04 * radius, h + .54 * radius) < .82) return white;
            return {45, 40, 22, 47}; // translucent cyan wash in premultiplied BGRA
        }
        if (listen && r > 6.9) {
            if (r > 9.5) return {};
            if (r > 8.65 || r < 7.3) return ink;
            return y < 0 ? white : cream;
        }
        for (unsigned i = 0; i < 3; ++i) {
            const double a = listen ? 0. : bounce[i];
            const double d = std::hypot(x - (double(i) - 1) * (listen ? 4.6 : 5.7), y + 1.8 * a);
            if (listen) {
                if (d > 2.2) continue;
                if (d > 1.5) return ink;
                if (i < count) return gold;
                return d > .9 ? white : Pixel{90, 49, 71, 195};
            }
            if (d > 2.55 + .23 * a) continue;
            if (d > 1.72 + .23 * a) return ink;
            return d < .8 || a > .65 ? cream : gold;
        }
        return {};
    }
};

// Supersample a small bounded patch only. Even a fractional edge must
// land on preflighted ink. Never modify the pet DIB used for hit testing.
inline void paint(Pixel* layer, Body body, const Cue& cue) {
    std::fill_n(layer, body.side * body.side, Pixel{});
    const auto box = body.bounds();
    for (int y = box.top; y < box.bottom; ++y) for (int x = box.left; x < box.right; ++x) {
        if (!body.inside({x, y})) continue;
        unsigned b = 0, g = 0, r = 0, a = 0;
        for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
            const auto p = cue.sample(body.dx(x + (i + .5) / 4), body.dy(y + (j + .5) / 4));
            b += p.b; g += p.g; r += p.r; a += p.a;
        }
        const auto mean = [](unsigned n) { return static_cast<std::uint8_t>((n + 8) / 16); };
        layer[y * body.side + x] = {mean(b), mean(g), mean(r), mean(a)};
    }
}

} // namespace pv::companion_art
