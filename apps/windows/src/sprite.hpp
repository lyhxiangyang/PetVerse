#pragma once

#include "pet_core.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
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

// 每个物理格只保存一次。逐行去掉全透明的两端，保留中间所有半透明像素，
// 让绘制、镜像和命中共用同一张预乘色位图。stride 的单位为像素，可为负数。
struct Strip {
    int begin, end, offset;
};

struct Tile {
    std::vector<Strip> strips;
    std::vector<Pixel> pixels;

    void decode(const Pixel* source, std::ptrdiff_t stride, int cell) {
        strips.resize(cell);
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
    std::vector<Tile> cells_;

public:
    template<class Used>
    void decode(const Pixel* source, std::ptrdiff_t stride, const PvPackInfo& info, Used used) {
        const auto cell = static_cast<int>(info.cell);
        const auto columns = info.columns;
        if (!source || !columns || !info.rows || cell < 16 || cell > 512 ||
            std::uint64_t(columns) * info.rows != info.physical_count ||
            std::uint64_t(info.physical_count) * cell * cell > PV_PACK_MAX_PIXELS ||
            std::abs(stride) < std::int64_t(columns) * cell) throw std::runtime_error("atlas geometry");
        std::vector<Tile> cells(info.physical_count);
        for (unsigned i = 0; i < info.physical_count; ++i) {
            if (!used(i)) continue;
            const auto* row = source + (i / columns) * cell * stride;
            cells[i].decode(row + (i % columns) * cell, stride, cell);
            const auto& pixels = cells[i].pixels;
            if (std::none_of(pixels.begin(), pixels.end(), [](Pixel p) { return p.a >= 8; }))
                throw std::runtime_error("invisible referenced atlas tile");
        }
        cells_.swap(cells);
    }
    const Tile& operator[](unsigned physical) const {
        const auto& tile = cells_.at(physical);
        if (tile.strips.empty()) throw std::runtime_error("unused atlas tile");
        return tile;
    }
    std::size_t bytes() const {
        auto n = cells_.capacity() * sizeof(Tile);
        for (const auto& tile : cells_)
            n += tile.pixels.capacity() * sizeof(Pixel) + tile.strips.capacity() * sizeof(Strip);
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
    const int cell = static_cast<int>(src.strips.size());
    const auto area = std::int64_t(cell) * cell;
    const int inset = pressed ? std::max(1, size / 36) : 0;
    const int height = size - inset;
    std::fill_n(dest, inset * size, Pixel{});
    for (int y = 0; y < height; ++y) {
        const int top = y * cell, bottom = top + cell;
        for (int x = 0; x < size; ++x) {
            const int start = x * cell, end = start + cell;
            std::int64_t b = 0, g = 0, r = 0, a = 0;
            for (int j = top / height; j * height < bottom; ++j) {
                const int dy = std::min(bottom, (j + 1) * height) - std::max(top, j * height);
                const auto& strip = src.strips[j];
                for (int i = std::max(strip.begin, start / size); i < strip.end && i * size < end; ++i) {
                    const int dx = std::min(end, (i + 1) * size) - std::max(start, i * size);
                    const auto pixel = src.pixels[strip.offset + i - strip.begin];
                    const auto weight = std::int64_t(dx) * dy;
                    b += pixel.b * weight;
                    g += pixel.g * weight;
                    r += pixel.r * weight;
                    a += pixel.a * weight;
                }
            }
            const auto avg = [area](std::int64_t value) {
                return static_cast<std::uint8_t>((value + area / 2) / area);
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

inline constexpr unsigned ledgeEvents[]{
    PV_EVT_LEDGE_HIDE, PV_EVT_LEDGE_REVEAL, PV_EVT_LEDGE_BALANCE, PV_EVT_LEDGE_FISH,
    PV_EVT_LEDGE_NAP, PV_EVT_CORNER_NEST, PV_EVT_CROSS_POINT, PV_EVT_CROSS_READY,
    PV_EVT_CROSS_AIR, PV_EVT_CROSS_LAND
};

// Compare what the transparent window can actually show. Transparent RGB,
// erased low alpha and opposite facing alone cannot supply the second beat.
inline void checkLedgePair(const Atlas& atlas, unsigned first, unsigned second) {
    if (first == second) throw std::runtime_error("aliased ledge cells");
    for (const int side : {96, 104}) {
        const auto count = static_cast<std::size_t>(side * side);
        std::vector<Pixel> a(count), b(count);
        rasterize(atlas, first, a.data(), side, false, false);
        const auto visible = [](Pixel pixel) { return pixel.a != 0; };
        if (std::none_of(a.begin(), a.end(), visible)) throw std::runtime_error("invisible ledge cell");
        for (const bool left : {false, true}) {
            rasterize(atlas, second, b.data(), side, left, false);
            if (std::none_of(b.begin(), b.end(), visible) ||
                !std::memcmp(a.data(), b.data(), count * sizeof(Pixel)))
                throw std::runtime_error("missing, duplicate or mirrored ledge beat");
        }
    }
}

} // namespace pv
