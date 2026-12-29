#pragma once

#include "desktop.hpp"

namespace pv {

constexpr int drumWidth = 300, drumHeight = 262;

// Keep the entire panel outside the pet's square, including transparent
// padding. The preferred side can change as the supporting window moves.
inline std::optional<Point> drumPosition(Area work, Scale scale, Point pet, int side) {
    const int w = scale.pixels(drumWidth), h = scale.pixels(drumHeight);
    if (w > work.width() || h > work.height()) return {};
    const int gap = scale.pixels(8);
    const auto center = work.fit(pet.x + (side - w) / 2, pet.y + (side - h) / 2, w, h);
    const auto above = pet.y - gap - h;
    const auto below = pet.y + side + gap;
    if (above >= work.top) return Point{center.x, std::min(above, work.bottom - h)};
    if (below + h <= work.bottom) return Point{center.x, std::max(below, work.top)};
    const auto right = pet.x + side + gap;
    const auto left = pet.x - gap - w;
    if (right + w <= work.right) return Point{std::max(right, work.left), center.y};
    if (left >= work.left) return Point{std::min(left, work.right - w), center.y};
    return {};
}

class DrumSpace {
    bool held_ = false;
public:
    bool down(bool focused, bool modified, bool repeated) {
        const bool first = !std::exchange(held_, true);
        return first && focused && !modified && !repeated;
    }
    void up() { held_ = false; }
};

} // namespace pv
