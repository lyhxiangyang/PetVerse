#include "../src/interaction.hpp"
#include "../src/sprite.hpp"

#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <vector>

namespace pv {

void checkPortable() {
    const auto check = [](bool ok, const char* reason) {
        if (!ok) throw std::runtime_error(reason);
    };
    for (const Scale scale : {Scale{96}, Scale{120}, Scale{144}, Scale{192}, Scale{240}}) {
        for (int pixel = -3840; pixel <= 3840; ++pixel) {
            check(scale.pixels(scale.points(pixel)) == pixel, "negative monitor conversion");
        }
        const Area work{-2560, -1400, 0, 0};
        const int side = scale.pixels(104), width = scale.pixels(360), height = scale.pixels(206);
        for (int x : {work.left, -1500, -side}) {
            for (int y : {work.top, -760, -side}) {
                const auto bubble = placeBubble(work, {x, y}, side, width, height, scale.pixels(38));
                check(bubble.origin.x >= work.left && bubble.origin.x + width <= work.right &&
                          bubble.origin.y >= work.top && bubble.origin.y + height <= work.bottom &&
                          bubble.origin.x + bubble.tailX == x + side / 2,
                      "bubble work area");
                check(bubble.below ? bubble.origin.y >= y + side : bubble.origin.y + height <= y,
                      "bubble overlap");
            }
        }
    }

    Gesture gesture;
    for (auto ms : {250U, 500U, 900U, 2000U}) {
        const Limits limits{ms, 3, 3, 6, 6};
        for (Time i = 0; i < 20; ++i) {
            const Time t = 0xffffff00U + i * 7000;
            check(!gesture.down({10, 20}, t, limits), "down fired a pat");
            check(!gesture.move({14, 19}), "jitter dragged");
            check(gesture.up() == Release::Pending && !gesture.flush(t + ms), "early pat");
            check(!gesture.down({11, 20}, t + ms, limits), "second press fired a pat");
            check(gesture.up() == Release::Chat && !gesture.flush(t + ms + 10), "double click");
            gesture.down({12, 15}, t + ms + 30, limits);
            gesture.up();
            check(gesture.flush(t + 2 * ms + 31) && !gesture.flush(t + 2 * ms + 32), "single click");
            gesture.down({12, 15}, t + 2 * ms + 40, limits);
            gesture.up();
            gesture.down({12, 15}, t + 2 * ms + 90, limits);
            check(gesture.move({-15, 90}) && gesture.up() == Release::Drop &&
                      gesture.up() == Release::None && !gesture.waiting(),
                  "drag/double-click exclusion");
            gesture.down({-20, 80}, t + 2 * ms + 120, limits);
            gesture.up();
            check(gesture.down({-30, 80}, t + 2 * ms + 150, limits), "separate tap distance");
            gesture.cancel();
            check(!gesture.held() && !gesture.waiting(), "capture loss");
        }
    }

    Velocity speed;
    const auto stopped = [&] { return speed.release().x == 0 && speed.release().y == 0; };
    for (int sign : {-1, 1}) {
        speed.reset(5, {100, 0});
        speed.add(80, {100 + sign * 5.0, 0});
        check(std::abs(speed.release().x - sign * 5000.0 / 75) < .001 && speed.release().y == 0,
              "slow drop raw speed");
        speed.add(210, {});
        speed.add(240, {sign * 15.0, -sign * 18.0});
        speed.add(260, {sign * 25.0, -sign * 30.0});
        check(speed.release().x == sign * 500 && speed.release().y == -sign * 600, "fast throw");
        speed.add(310, {sign * 25.0, -sign * 30.0});
        check(stopped(), "stopped throw");
        speed.add(500, {sign * 100.0, 100});
        speed.add(500, {sign * 200.0, 200});
        check(stopped(), "duplicate sample clock");
        speed.add(507, {sign * 210.0, 210});
        check(stopped(), "undersampled throw");
        speed.reset(600, {});
        speed.add(700, {0, sign * 34.0});
        check(speed.release().x == 0 && speed.release().y == sign * 340, "vertical velocity");
        speed.add(699, {300, 300});
        check(stopped(), "reversed sample clock");
    }
    const Scale scale{144};
    speed.reset(0xffffffe0U, {scale.points(-150), scale.points(-90)});
    speed.add(0x12U, {scale.points(-102), scale.points(-138)});
    check(speed.release().x == 640 && speed.release().y == -640, "DPI and clock wrap");
    speed.add(0x22U, {0, std::numeric_limits<double>::infinity()});
    check(stopped(), "non-finite sample");

    std::vector<Pixel> atlas(columns * rows * cell * cell, Pixel{255, 0, 255, 255});
    for (int y = 0; y < cell; ++y) {
        auto* row = atlas.data() + (((rows - 1) * cell + y) * columns + columns - 2) * cell;
        std::fill_n(row, cell / 2, Pixel{});
        std::fill_n(row + cell / 2, cell / 2, Pixel{9, 17, 110, 110});
    }
    for (const int size : {96, 104, 120, 144, 156, 191, 208, 312}) {
        std::vector<Pixel> right(size * size), left(size * size);
        rasterize(atlas.data(), tileCount - 1, right.data(), size, false, false);
        rasterize(atlas.data(), tileCount - 1, left.data(), size, true, false);
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const auto& pixel = right[y * size + x];
                const auto& mirrored = left[y * size + size - 1 - x];
                check(pixel.premultiplied() && pixel.a <= 110 &&
                          std::memcmp(&pixel, &mirrored, sizeof(Pixel)) == 0,
                      "premultiplication, cell clipping or mirror");
            }
        }
        check(!hasInk(right.data(), size, 0, 0) && hasInk(right.data(), size, size - 1, size - 1) &&
                  !hasInk(right.data(), size, size, -1), "transparent hit");
        rasterize(atlas.data(), tileCount - 1, left.data(), size, false, true);
        check(!hasInk(left.data(), size, size - 1, 0) && hasInk(left.data(), size, size - 1, size - 1),
              "press keeps feet anchored");
        rasterize(atlas.data(), tileCount, left.data(), size, false, false);
        check(left.front().a == 255, "unknown tile fallback");
    }
}

} // namespace pv

#ifdef PV_PORTABLE_TEST
int main() { pv::checkPortable(); }
#endif
