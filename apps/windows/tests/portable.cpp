#include "../src/desktop.hpp"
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
    const Area desktop{-2400, -1080, -480, 0};
    WindowSnapshot list;
    check(!list.count() && !list.data(), "empty desktop clears support");
    for (const Area bad : {Area{1, -300, 50, 0}, Area{-800, -1079, -800, 100},
                           Area{-800, 0, -700, 30}, Area{-800, -1500, -600, -1080}}) {
        list.add(1, bad, desktop, {144});
    }
    list.add(0, desktop, desktop, {144});
    check(!list.count(), "invalid or out-of-monitor window");
    constexpr std::uint64_t front = 0x1020304050607080ULL;
    list.add(front, {-2700, -900, -1200, 300}, desktop, {144});
    list.add(2, {-1800, -780, 300, -45}, desktop, {144});
    check(list.count() == 2 && list.data()[0].id == front && list.data()[1].id == 2 &&
              list.data()[0].left == -1800 && list.data()[0].top == -600 &&
              list.data()[1].right == 200 && list.data()[0].bottom == 200,
          "unclipped front-to-back geometry at 150 percent");
    for (unsigned i = 3; i <= 300; ++i) list.add(i, desktop, desktop, {96});
    check(list.full() && list.count() == 256 && list.data()[255].id == 256, "front 256 windows");

    WindowWatch watch;
    const Time epoch = 0xffffff90U;
    check(watch.delay(epoch, 0, false, 15) == 0 && watch.due(epoch, 6, false), "idle and first flight");
    watch.sampled(epoch);
    for (Time t = 0; t < 96; t += 16)
        check(!watch.due(epoch + t, 6, false), "enumerated at frame rate");
    check(watch.due(epoch + 96, 7, false), "glide refresh");
    check(watch.delay(epoch, 0, true, 15) == 200 && watch.delay(epoch, 42, true, 15) == 42 &&
              watch.delay(epoch + 150, 250, true, 15) == 50 &&
              !watch.due(epoch + 199, 15, true) && watch.due(epoch + 200, 16, true),
          "support deadline, animation and clock wrap");
    struct ChaseSession {
        PvFrame frame{};
        bool perched = true;
        bool refreshed = false;
        std::uint64_t support() const { return perched ? 81 : 0; }
        PvFrame step(Time) const { return frame; }
    } jump;
    jump.frame.adopted = 1;
    jump.frame.action = 15;
    const auto refresh = [&] { jump.refreshed = true; };
    watch.advance(jump, 15, epoch, 0, refresh);
    jump.frame.action = 20;
    jump.perched = false;
    watch.advance(jump, 20, epoch + 90, 90, refresh);
    check(!jump.refreshed && watch.delay(epoch, 0, true, 20) == 96 &&
              watch.delay(epoch + 90, 42, false, 20) == 6 && watch.due(epoch + 96, 20, false),
          "lost window clock between jump and fall");
    watch.invalidate();
    watch.advance(jump, 20, epoch + 91, 1, refresh);
    check(jump.refreshed, "closing the menu disabled mid-jump scans");
    jump.frame.action = 15;
    watch.advance(jump, 20, epoch + 92, 1, refresh);
    for (unsigned action : {1U, 2U, 3U, 4U, 8U, 11U, 15U, 16U, 17U, 18U, 19U,
                            20U, 21U, 22U, 23U, 24U, 25U, 26U})
        check(!watch.due(epoch + 5000, action, false), "floor must not enumerate");
    check(watch.due(epoch + 20, 1, true), "screen change needs fresh geometry");

    PvFrame resting{};
    resting.action = 15;
    resting.tile = 95;
    resting.next_ms = 250;
    resting.size = 96;
    resting.x = -800;
    resting.y = -360;
    const auto nearSample = nearby({-1308, -516}, desktop, {144}, resting);
    check(nearSample.kind == PointerKind::Nearby && nearSample.point.x == -872 && nearSample.point.y == -344,
          "logical pointer on negative monitor");
    const auto farSample = nearby({-2200, -516}, desktop, {144}, resting);
    const auto outside = nearby({-2500, -516}, desktop, {144}, resting);
    check(farSample.kind == PointerKind::Far && outside.kind == PointerKind::Unavailable &&
              farSample.point.x == 0 && farSample.point.y == 0 && outside.point.x == 0 && outside.point.y == 0,
          "a same-display departure must be anonymous and distinct from unavailable");
    check(nearby({-1608, -468}, desktop, {144}, resting).kind == PointerKind::Nearby &&
              nearby({-1609, -468}, desktop, {144}, resting).kind == PointerKind::Far,
          "4B radius at 150 percent");
    for (const auto corner : {Point{-1200, -540}, Point{-1057, -397}}) {
        const auto body = nearby(corner, desktop, {144}, resting);
        check(body.kind == PointerKind::Unavailable && !body.point.x && !body.point.y,
              "transparent corner entered the play detector");
    }
    auto moved = resting;
    moved.x += 120;
    check(nearby({-1128, -468}, desktop, {144}, moved).kind == PointerKind::Nearby &&
              nearby({-1020, -540}, desktop, {144}, moved).kind == PointerKind::Unavailable,
          "pointer used stale sprite coordinates");
    struct InputSession {
        Time period = 180;
        unsigned clears = 0;
        Time pointerDelay() const { return period; }
        void pointer(PointerSample sample) { if (sample.kind == PointerKind::Unavailable) ++clears; }
        PvFrame step(Time) const { return {}; }
    } input;
    PointerWatch pointer;
    PvFrame observed{};
    unsigned reads = 0;
    const auto read = [&] { ++reads; return nearSample; };
    pointer.update(input, observed, epoch, true, read);
    pointer.update(input, observed, epoch + 180, true, read);
    input.period = 60;
    pointer.update(input, observed, epoch + 225, true, read);
    check(reads == 1 && pointer.remaining(epoch + 225) == 15, "new delay reset the observation clock");
    pointer.update(input, observed, epoch + 440, true, read);
    pointer.update(input, observed, epoch + 440, false, read);
    check(reads == 2 && input.clears == 1 && !pointer.remaining(epoch + 440), "replay or stale candidate");
    Deadline animation;
    animation.frame(epoch, {}, resting);
    animation.frame(epoch + 180, resting, resting);
    check(animation.remaining(epoch + 180) == 70, "pointer wake postponed idle frame");
    PvFrame chase = resting;
    chase.action = 20;
    chase.tile = 135;
    chase.next_ms = 42;
    animation.frame(epoch + 245, resting, chase);
    check(animation.remaining(epoch + 245) == 42, "old frame timer truncated chase wind-up");
    PvFrame turning = resting;
    turning.tile = 227;
    turning.next_ms = 42;
    animation.frame(epoch, resting, turning);
    animation.frame(epoch + 20, turning, turning);
    check(animation.remaining(epoch + 20) == 22, "intermediate wake postponed transition");
    auto reflected = turning;
    reflected.facing_left = 1;
    animation.frame(epoch + 32, turning, reflected);
    check(animation.remaining(epoch + 32) == 42, "missed a change in display direction");
    auto quiet = resting;
    quiet.next_ms = 0;
    animation.frame(epoch + 33, reflected, quiet);
    check(!animation.active(), "stale transition timer");
    watch.sampled(epoch);
    check(watch.delay(epoch + 180, earlier(70, 60), true, 15) == 20 &&
              watch.delay(epoch + 180, earlier(70, 60), false, 15) == 60 &&
              earlier(0, 180) == 180 && !earlier(0, 0), "independent desktop deadlines");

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

    Hover hover;
    hover.ignore({-10, 30});
    check(!hover.enter({-10, 30}) && !hover.leave(), "walked under stationary pointer");
    check(hover.enter({-11, 30}) && !hover.enter({-12, 33}) && hover.inside(), "single hover");
    check(hover.leave() && !hover.leave() && hover.enter({-12, 33}), "hover leave and reentry");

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
            gesture.down({-20, 80}, t + 2 * ms + 120, limits, Command::Belly);
            gesture.up();
            check(gesture.down({-30, 80}, t + 2 * ms + 150, limits, Command::Face) == Command::Belly,
                  "separate tap distance");
            gesture.up();
            check(gesture.down({-30, 80}, t + 3 * ms + 151, limits, Command::Paws) == Command::Face,
                  "late second press lost first zone");
            gesture.up();
            check(gesture.flush(t + 4 * ms + 152) == Command::Paws, "second zone overwritten");
            gesture.down({10, 20}, t + 4 * ms + 160, limits, Command::Wings);
            gesture.cancel();
            check(!gesture.held() && !gesture.waiting(), "capture loss");
        }
    }

    Velocity speed;
    const auto close = [](double actual, double expected) { return std::abs(actual - expected) < 1e-7; };
    const auto stopped = [&] { return speed.release().x == 0 && speed.release().y == 0; };
    for (int sign : {-1, 1}) {
        speed.reset(5, {100, 0});
        speed.add(80, {100 + sign * 5.0, 0});
        check(std::abs(speed.release().x - sign * 5000.0 / 75) < .001 && speed.release().y == 0,
              "slow drop raw speed");
        speed.add(210, {});
        speed.add(240, {sign * 15.0, -sign * 18.0});
        speed.add(260, {sign * 25.0, -sign * 30.0});
        check(close(speed.release().x, sign * 500) && close(speed.release().y, -sign * 600), "fast throw");
        speed.add(310, {sign * 25.0, -sign * 30.0});
        check(stopped(), "stopped throw");
        speed.add(500, {sign * 100.0, 100});
        speed.add(500, {sign * 200.0, 200});
        check(stopped(), "duplicate sample clock");
        speed.add(507, {sign * 210.0, 210});
        check(stopped(), "undersampled throw");
        speed.reset(600, {});
        speed.add(700, {0, sign * 34.0});
        check(speed.release().x == 0 && close(speed.release().y, sign * 340), "vertical velocity");
        speed.add(699, {300, 300});
        check(stopped(), "reversed sample clock");
    }
    const Scale scale{144};
    speed.reset(0xffffffe0U, {scale.points(-150), scale.points(-90)});
    speed.add(0x12U, {scale.points(-102), scale.points(-138)});
    check(close(speed.release().x, 640) && close(speed.release().y, -640), "DPI and clock wrap");
    speed.add(0x22U, {0, std::numeric_limits<double>::infinity()});
    check(stopped(), "non-finite sample");

    speed.reset(0, {});
    speed.add(40, {40, 0});
    speed.add(60, {80, 0});
    check(close(speed.release().x, 68 / .048), "48 ms interpolation at x=12");
    for (const auto target : {Vector{240, -115}, Vector{1800, -300}}) {
        speed.reset(0, {});
        speed.add(20, {target.x * .020, target.y * .020});
        check(close(speed.release().x, target.x) && close(speed.release().y, target.y),
              "short 20 ms flick or shallow release angle");
    }
    speed.reset(0, {});
    speed.add(8, {.3, -.3});
    check(stopped(), "subpixel jitter");
    speed.add(8, {.5, 0});
    check(close(speed.release().x, 62.5), "timestamp merge at noise threshold");
    speed.add(109, {150, 90});
    check(stopped(), "forgot to drop stale motion");
    for (const int sign : {-1, 1}) {
        speed.reset(0, {});
        speed.add(52, {sign * 100., -sign * 52.});
        speed.add(100, {sign * 106., -sign * 55.});
        const auto slow = speed.release();
        speed.reset(0, {});
        speed.add(52, {sign * 6., -sign * 3.});
        speed.add(100, {sign * 106., -sign * 55.});
        const auto fast = speed.release();
        check(close(slow.x, sign * 125) && close(slow.y, -sign * 62.5) &&
                  std::abs(fast.x) > std::abs(slow.x) * 10 && std::abs(fast.y) > 1000,
              "release ignored acceleration or clipped velocity");
        speed.reset(0, {});
        speed.add(40, {sign * 100., -sign * 60.});
        speed.add(88, {sign * 52., -sign * 36.});
        check(close(speed.release().x, -sign * 1000) && close(speed.release().y, sign * 500),
              "turnaround kept earlier direction");
    }
    for (const auto rate : {640., 800., 1100., 2100.}) {
        for (const Time period : {1U, 4U, 8U, 16U, 20U, 33U, 50U, 70U, 100U}) {
            speed.reset(epoch, {-765, -350});
            for (Time t = period; t < 205; t += period)
                speed.add(epoch + t, {-765 + rate * t / 1000, -350 - rate * t / 1000});
            speed.add(epoch + 205, {-765 + rate * .205, -350 - rate * .205});
            check(close(speed.release().x, rate) && close(speed.release().y, -rate),
                  "frequency-dependent velocity or missing interpolation endpoint");
        }
    }

    PvFrame pose = resting;
    pose.adopted = 1;
    pose.next_ms = 42;
    for (unsigned action = 1; action <= actionCount; ++action) {
        pose.action = action;
        for (unsigned tile = 0; tile < tileCount; ++tile) {
            pose.tile = tile;
            const bool original = tile >= starts[action - 1] && tile < starts[action];
            check(validPose(pose) == (original || tile >= 223), "cross-action tile accepted");
            pose.reduced = 1;
            check(validPose(pose) == original, "reduced motion accepted a transition");
            pose.reduced = 0;
        }
    }
    pose.action = 15;
    for (const unsigned tile : {tileCount, UINT32_MAX}) {
        pose.tile = tile;
        check(!validPose(pose), "invalid display tile");
    }
    for (unsigned tile = actionTiles; tile < tileCount; ++tile) {
        pose.tile = tile;
        for (const auto facing : {0U, 1U}) {
            pose.facing_left = facing;
            for (const int size : {96, 104, 144, 156})
                check(touchAt(pose, {size / 2, size / 2}, size) == Command::Pat,
                      "transition used the target pose's face zone");
        }
    }
    pose.next_ms = 0;
    check(!validPose(pose), "transition without a deadline");
    pose.next_ms = 41;
    pose.facing_left = 2;
    check(!validPose(pose), "invalid display direction");
    pose.facing_left = 0;
    for (const unsigned action : {0U, actionCount + 1, UINT32_MAX}) {
        pose.action = action;
        check(!validPose(pose), "invalid action with transition");
    }

    Atlas atlas;
    {
        std::vector<Pixel> pixels(columns * rows * cell * cell);
        for (unsigned i = 0; i < physicalTiles; ++i) {
            auto* mark = pixels.data() + ((i / columns) * cell * columns + i % columns) * cell;
            *mark = {static_cast<std::uint8_t>(i), 0, 0, 255};
        }
        for (int y = 0; y < cell; ++y) {
            auto* line = pixels.data() + (((rows - 1) * cell + y) * columns + columns - 1) * cell;
            std::fill_n(line, cell / 2, Pixel{});
            std::fill_n(line + cell / 2, cell / 2, Pixel{9, 17, 110, 110});
        }
        atlas.decode(pixels.data(), columns * cell);
    }
    unsigned occupied = 0;
    for (unsigned i = 0; i < tileCount; ++i) {
        const auto expected = i == 46 ? 0 : i >= 150 && i <= 210 && (i - 150) % 12 == 0 ? 94 : occupied++;
        check(pv_physical_tile(i) == expected && !atlas[i].pixels.empty(), "logical tile mapping");
        if (i + 1 < tileCount) check(atlas[i].pixels.front().b == expected, "decoded physical tile");
    }
    check(occupied == physicalTiles && &atlas[46] == &atlas[0] && &atlas[150] == &atlas[95] &&
              atlas.bytes() < 1024 * 1024, "duplicated cells or untrimmed cache");
    for (const auto invalid : {tileCount, UINT32_MAX}) {
        check(pv_physical_tile(invalid) == UINT32_MAX, "invalid map index");
        Pixel out[64]{};
        bool rejected = false;
        try { rasterize(atlas, invalid, out, 8, false, false); }
        catch (const std::out_of_range&) { rejected = true; }
        check(rejected, "out-of-range tile was read");
    }
    for (const int size : {96, 104, 120, 144, 156, 191, 208, 312}) {
        std::vector<Pixel> right(size * size), left(size * size);
        rasterize(atlas, tileCount - 1, right.data(), size, false, false);
        rasterize(atlas, tileCount - 1, left.data(), size, true, false);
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
        rasterize(atlas, tileCount - 1, left.data(), size, false, true);
        check(!hasInk(left.data(), size, size - 1, 0) && hasInk(left.data(), size, size - 1, size - 1),
              "press keeps feet anchored");
    }
}

} // namespace pv

#ifdef PV_PORTABLE_TEST
int main() { pv::checkPortable(); }
#endif
