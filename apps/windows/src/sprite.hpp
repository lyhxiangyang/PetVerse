#pragma once

#include <algorithm>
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
constexpr int rows = 28;
constexpr unsigned starts[]{0, 4, 8, 18, 25, 30, 34, 42, 47, 55, 63, 71, 79, 87, 95,
                            103, 111, 119, 127, 135, 151, 163, 175, 187, 199, 211, 223};
constexpr unsigned actionCount = std::size(starts) - 1;
constexpr unsigned tileCount = starts[actionCount];
static_assert(tileCount + 1 == columns * rows);

// Downsample one isolated atlas cell in *premultiplied* space. Integer box
// coverage avoids bleeding from the next tile and preserves fine fur at 96 px.
// A zero alpha is important for hit testing across process boundaries.
inline void rasterize(const Pixel* atlas, unsigned tile, Pixel* dest, int size, bool left,
                      bool pressed) {
    if (!atlas || !dest || size < 8 || size > 2048) throw std::runtime_error("sprite size");
    if (tile >= tileCount) tile = 0;
    const auto* src = atlas + (tile / columns * cell * columns + tile % columns) * cell;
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
                for (int i = start / size; i * size < end; ++i) {
                    const int dx = std::min(end, (i + 1) * size) - std::max(start, i * size);
                    const auto pixel = src[j * columns * cell + i];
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
