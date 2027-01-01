#pragma once

#include "desktop_bridge.hpp"
#include "sprite.hpp"

namespace pv::desk_art {

// Tiny props follow the core's scene/stage. They share the already
// non-activating, click-through cue window, never the sprite's hit bitmap.
constexpr Pixel ink{92, 51, 53, 255}, paper{212, 251, 255, 255}, blue{243, 202, 136, 255},
                honey{75, 197, 255, 255}, blush{174, 146, 255, 255};

inline Pixel sparkle(double x, double y, double r) {
    const auto d = std::sqrt(std::abs(x)) + std::sqrt(std::abs(y));
    return d < std::sqrt(r) ? paper : d < std::sqrt(r + 2.2) ? ink : Pixel{};
}

// Keep item IDs in their own rendering range, independent of scene IDs.
constexpr unsigned souvenir = PV_DESK_CLOSE + 1;
inline Pixel prop(unsigned scene, unsigned stage, double x, double y) {
    const auto d = std::hypot(x, y);
    switch (scene) {
    case souvenir + PV_DESK_STAR: {
        const auto r = 6.3 + 1.65 * std::cos(5 * std::atan2(x, -y));
        if (d > r) return {};
        if (d > r - 1.35) return ink;
        return std::hypot(x + 1.6, y + 1.8) < 1.5 ? paper : honey;
    }
    case souvenir + PV_DESK_LEAF: {
        const auto u = (x - y) * .707, v = (x + y) * .707;
        const auto rim = 5.2 * (1 - u * u / 80);
        if (std::abs(v) > rim) return {};
        if (std::abs(v) > rim - 1.25 || (u < 5 && std::abs(v) < .6)) return ink;
        return Pixel{149,217,133,255};
    }
    case souvenir + PV_DESK_LETTER:
        if (std::abs(x) > 8 || std::abs(y) > 6) return {};
        if (std::abs(x) > 6.7 || std::abs(y) > 4.7) return ink;
        if (d < 2.2) return blush;
        return std::abs(y - 1.5 + std::abs(x) * .84) < .8 ? ink : paper;
    case PV_DESK_TIDY:
        return x < 1 ? sparkle(x + 3, y - 1, 4) : sparkle(x - 5, y + 3, 2);
    case PV_DESK_STUDY: { // a folded page
        const auto v = y + std::abs(x) * .22;
        if (std::abs(x) > 8 || std::abs(v) > 5.5) return {};
        if (std::abs(x) > 7 || std::abs(v) > 4.4 || std::abs(x) < .6) return ink;
        if (std::abs(v + 1.6) < .6 && std::abs(std::abs(x) - 4) < 1.8) return blush;
        return x > 0 ? paper : blue;
    }
    case PV_DESK_GAME:
        if (d > 7) return {};
        if (d > 5.8) return ink;
        if (std::hypot(x + 2, y + 2.4) < 1.6) return paper;
        return std::abs(x + y + (stage % 2 ? 2 : -2)) < 2.6 ? honey : blush;
    case PV_DESK_NAP: {
        const auto shadow = std::hypot(x - 3.6, y + 3.5);
        if (d > 7.5 || shadow < 6) return {};
        return d > 6.3 || shadow < 7.2 ? ink : honey;
    }
    case PV_DESK_MISHAP: {
        const auto v = std::abs(x + y * .24);
        if (std::hypot(x + 1.4, y - 5.5) < 2.4)
            return std::hypot(x + 1.4, y - 5.5) < 1.25 ? paper : ink;
        if (y < -8 || y > 2 || v > 1.9 - y * .14) return {};
        return y < -7 || y > 1 || v > .8 - y * .14 ? ink : blush;
    }
    default: return {};
    }
}

inline unsigned scene(const PvDesktopState& s, const Frame& f) {
    if ((s.flags & (PV_DESK_SAFE | PV_DESK_HIDE)) != PV_DESK_SAFE || f.reduced || f.paused ||
        !s.event || s.event != f.event || s.token || f.has(PV_FLAG_HELD | PV_FLAG_AIRBORNE)) return 0;
    if (s.phase >= PV_DESK_RETURN && s.phase <= PV_DESK_KEEP &&
        s.gift >= PV_DESK_STAR && s.gift <= PV_DESK_LETTER) return souvenir + s.gift;
    return s.phase == PV_DESK_ACTIVITY && s.scene >= PV_DESK_TIDY && s.scene <= PV_DESK_MISHAP ? s.scene : 0;
}

// Find a clear corner on the real raster. A crowded or edge-to-edge custom
// sprite loses the ornament, never part of its face or the underlying pose.
inline bool paint(Pixel* layer, const Pixel* pet, int side, unsigned kind, unsigned stage, bool left) {
    if (side < 48 || side > 2048 || !kind) return false;
    const int span = (side * 20 + 95) / 96;
    for (const bool mirror : {left, !left}) {
        const int start = mirror ? 0 : side - span;
        bool clear = true;
        for (int y = 0; y < span && clear; ++y)
            for (int x = start; x < start + span; ++x)
                if (pet[y * side + x].a >= 8) { clear = false; break; }
        if (!clear) continue;
        std::fill_n(layer, side * side, Pixel{});
        bool visible = false;
        for (int y = 0; y < span; ++y) for (int x = 0; x < span; ++x) {
            unsigned b = 0, g = 0, r = 0, a = 0;
            for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) {
                const auto p = prop(kind, stage, (x + (i + .5) / 3) * 20 / span - 10,
                                    (y + (j + .5) / 3) * 20 / span - 10);
                b += p.b; g += p.g; r += p.r; a += p.a;
            }
            const auto avg = [](unsigned n) { return static_cast<std::uint8_t>((n + 4) / 9); };
            layer[y * side + start + x] = {avg(b), avg(g), avg(r), avg(a)};
            visible |= a > 0;
        }
        return visible;
    }
    return false;
}

} // namespace pv::desk_art
