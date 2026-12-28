#pragma once

#include "pet_core.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace pv {

struct Pixel {
    std::uint8_t b, g, r, a;
    bool premultiplied() const { return b <= a && g <= a && r <= a; }
};
static_assert(sizeof(Pixel) == 4, "Expected BGRA8");

constexpr int cell = 256;
constexpr int columns = 8;
constexpr int rows = 29;
constexpr unsigned physicalTiles = rows * columns;
constexpr unsigned starts[]{0, 4, 8, 18, 25, 30, 34, 42, 47, 55, 63, 71, 79, 87, 95,
                            103, 111, 119, 127, 135, 151, 163, 175, 187, 199, 211, 223};
constexpr unsigned actionCount = std::size(starts) - 1;
constexpr unsigned actionTiles = starts[actionCount];
constexpr unsigned transitionTiles = 16;
constexpr unsigned tileCount = actionTiles + transitionTiles;
static_assert(actionCount == 26 && actionTiles == 223 && tileCount == 239 && physicalTiles == 232);

inline bool transition(unsigned tile) {
    return tile >= actionTiles && tile < tileCount;
}

// action 决定行为，tile 和 facing_left 决定当下显示和命中。
// 过渡有明确的下一帧时限，减弱动效时只能使用本动作原画。
inline bool validPose(const PvFrame& f) {
    if (!f.action || f.action > actionCount || f.facing_left > 1) return false;
    if (transition(f.tile)) return !f.reduced && f.next_ms != 0;
    return f.tile >= starts[f.action - 1] && f.tile < starts[f.action];
}

// 每个物理格只保存一次。逐行去掉全透明的两端，保留中间所有半透明像素，
// 让绘制、镜像和命中共用同一张预乘色位图。stride 的单位为像素，可为负数。
struct Strip {
    int begin, end, offset;
};

struct Tile {
    std::array<Strip, cell> strips{};
    std::vector<Pixel> pixels;

    void decode(const Pixel* source, std::ptrdiff_t stride) {
        int count = 0;
        for (int y = 0; y < cell; ++y) {
            const auto* line = source + y * stride;
            int first = 0, last = cell;
            while (first < last && !line[first].a) ++first;
            while (last > first && !line[last - 1].a) --last;
            strips[y] = {first, last, count};
            count += last - first;
        }
        pixels.resize(count);
        for (int y = 0; y < cell; ++y) {
            const auto [first, last, offset] = strips[y];
            if (last > first)
                std::copy_n(source + y * stride + first, last - first, pixels.data() + offset);
        }
    }
};

class Atlas {
    std::vector<Tile> cells_ = std::vector<Tile>(physicalTiles);

public:
    void decode(const Pixel* source, std::ptrdiff_t stride) {
        if (!source || std::abs(stride) < columns * cell) throw std::runtime_error("atlas stride");
        for (unsigned i = 0; i < physicalTiles; ++i) {
            const auto* row = source + (i / columns) * cell * stride;
            cells_[i].decode(row + (i % columns) * cell, stride);
        }
    }
    const Tile& operator[](unsigned logical) const {
        return cells_.at(pv_physical_tile(logical));
    }
    std::size_t bytes() const {
        auto n = cells_.capacity() * sizeof(Tile);
        for (const auto& tile : cells_) n += tile.pixels.capacity() * sizeof(Pixel);
        return n;
    }
};

// Downsample one isolated atlas cell in *premultiplied* space. Integer box
// coverage avoids bleeding from the next tile and preserves fine fur at 96 px.
// A zero alpha is important for hit testing across process boundaries.
inline void rasterize(const Atlas& atlas, unsigned tile, Pixel* dest, int size, bool left,
                      bool pressed) {
    if (!dest || size < 8 || size > 2048) throw std::runtime_error("sprite size");
    const auto& src = atlas[tile];
    const int inset = pressed ? std::max(1, size / 36) : 0;
    const int height = size - inset;
    std::fill_n(dest, inset * size, Pixel{});
    for (int y = 0; y < height; ++y) {
        const int top = y * cell, bottom = top + cell;
        for (int x = 0; x < size; ++x) {
            const int start = x * cell, end = start + cell;
            int b = 0, g = 0, r = 0, a = 0;
            for (int j = top / height; j * height < bottom; ++j) {
                const int dy = std::min(bottom, (j + 1) * height) - std::max(top, j * height);
                const auto& strip = src.strips[j];
                for (int i = std::max(strip.begin, start / size); i < strip.end && i * size < end; ++i) {
                    const int dx = std::min(end, (i + 1) * size) - std::max(start, i * size);
                    const auto pixel = src.pixels[strip.offset + i - strip.begin];
                    const int weight = dx * dy;
                    b += pixel.b * weight;
                    g += pixel.g * weight;
                    r += pixel.r * weight;
                    a += pixel.a * weight;
                }
            }
            const auto avg = [](int value) {
                return static_cast<std::uint8_t>((value + cell * cell / 2) / (cell * cell));
            };
            const Pixel output{avg(b), avg(g), avg(r), avg(a)};
            dest[(y + inset) * size + (left ? size - 1 - x : x)] =
                output.a < 8 ? Pixel{} : output;
        }
    }
}

inline bool hasInk(const Pixel* pixels, int size, int x, int y) {
    return pixels && x >= 0 && y >= 0 && x < size && y < size && pixels[y * size + x].a != 0;
}

} // namespace pv
