#pragma once

#include "../src/desktop.hpp"
#include "../src/sprite.hpp"
#include <bitset>

namespace pv::test {

inline void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

inline void checkFrame(const PvFrame& f) {
    check(validPose(f), "action/tile mismatch");
}

// 事件已切换行为，首张可见的动作原画可能在过渡之后才到达。
// 沿现有时钟走到那一格，不能把过渡当作原画或跳过整段动作。
template<class Driver>
void original(Driver& driver, unsigned action) {
    for (unsigned n = 0; n < 32 && transition(driver.frame().tile); ++n) {
        const auto wake = driver.delay();
        check(driver.frame().action == action && wake && wake <= driver.frame().next_ms,
              "transition lost action or deadline");
        driver.tick(wake);
    }
    checkFrame(driver.frame());
    check(driver.frame().action == action && !transition(driver.frame().tile), "missing original pose");
}

struct Touch {
    double u, v;
    Command event;
    unsigned action;
    Point local(int side, bool left) const {
        const auto x = static_cast<int>(u * side);
        return {left ? side - 1 - x : x, static_cast<int>(v * side)};
    }
};

constexpr Touch front[]{
    {.5, .25, Command::Pat, 4}, {.5, .45, Command::Face, 26}, {.5, .65, Command::Belly, 24},
    {.26, .59, Command::Wings, 25}, {.73, .59, Command::Wings, 25}, {.35, .85, Command::Paws, 2}
};
constexpr Touch loaf[]{
    {.5, .65, Command::Face, 26}, {.20, .80, Command::Wings, 25}, {.76, .71, Command::Wings, 25},
    {.36, .89, Command::Paws, 2}, {.50, .89, Command::Paws, 2}
};

// Entirely synthetic physical desktop, including a negative origin at 150%.
// A second window starts behind the ledge and can later obscure it.
constexpr Area work{-1500, -1080, 0, 0};
constexpr Scale scale{144};
constexpr std::uint64_t ledgeId = 0x100000006ULL;
constexpr Area ledge{-1290, -540, -255, -72};
constexpr Area occluder{-1461, -1020, -114, -45};
constexpr int dropX = -620;
constexpr int dropY = -650;

// 只移动合成指针，按真正的动画、窗口和观察时限依次唤醒。每轮以当前落脚点
// 为中心，经过中间动画帧时也只能采一次，不能回放错过的轨迹。
template<class Driver>
void sampleAt(Driver& driver, Point p) {
    driver.target(p);
    const auto before = driver.samples();
    Time remaining = driver.pointerWake();
    check(remaining > 0 && remaining <= 180, "pointer deadline not armed");
    while (remaining) {
        const auto wake = driver.delay();
        check(wake && wake <= remaining, "frame or pointer starved");
        driver.tick(wake);
        remaining -= wake;
    }
    check(driver.samples() == before + 1, "missed or replayed pointer sample");
}

template<class Driver>
void sample(Driver& driver, double dx, double dy) {
    const auto f = driver.frame();
    sampleAt(driver, {scale.pixels(f.x + f.size / 2 + dx * f.size / 96),
                      scale.pixels(f.y + f.size / 2 + dy * f.size / 96)});
}

struct Play {
    std::bitset<16> leaps;
    std::bitset<4> swats;
    unsigned rounds = 0, waves = 0;
};

// 在同一侧来回轻晃八秒。使用固定的屏幕坐标，新落点只影响宠物与指针的距离。
// 在手动安放后的第五分钟复测，逗玩结束仍不能自行走开。
template<class Driver>
unsigned waves(Driver& driver, int size, int sign, bool high) {
    driver.command(Command::Find);
    driver.drop(-600, -size);
    driver.tick(350);
    driver.target({work.left + 10, work.top + 10});
    driver.tick(280000);
    driver.command(Command::Sit);
    const auto start = driver.frame();
    check(start.x == -600 && start.y == -size, "left manual placement");
    const double factor = size / 96.;
    unsigned count = 0;
    Time now = 0;
    while (now < 8000) {
        const auto elapsed = std::min<Time>(driver.delay(), 8000 - now);
        check(elapsed != 0, "sleep during wave");
        now += elapsed;
        const auto offset = 96 + std::abs(double(now % 480) - 240) / 10;
        driver.target({scale.pixels(start.x + size / 2 + sign * factor * offset),
                       scale.pixels(start.y + size / 2 + factor * (high ? -64 : 8))});
        const auto before = driver.frame();
        driver.tick(elapsed);
        const auto f = driver.frame();
        check((f.x - before.x) * sign >= -1e-6 && f.mood == start.mood, "wave retreated or rewarded");
        if (before.action == 15 && (f.action == 2 || f.action == 20)) {
            if (!count) check(f.action == (high ? 20U : 2U), "wrong initial wave response");
            ++count;
        }
    }
    driver.target({work.left + 10, work.top + 10});
    driver.tick(800);
    const auto end = driver.frame();
    check(count >= 7 && (end.x - start.x) * sign > 8 && end.y == start.y, "continuous wave stalled");
    for (int i = 0; i < 20; ++i) {
        driver.tick(500);
        check(driver.frame().x == end.x && driver.frame().y == end.y &&
                  driver.frame().action != 3 && driver.frame().action != 18, "play cleared quiet period");
    }
    return count;
}

template<class Driver>
void leap(Driver& driver, Play& result, double distance, bool save) {
    const auto start = driver.frame();
    check(start.tile == 135 && start.facing_left == unsigned(distance < 0), "no directed crouch");
    const auto samples = driver.samples();
    Time duration = 0;
    double x = start.x;
    std::bitset<16> tiles;
    while (driver.frame().action == 20 && duration < 1000) {
        const auto f = driver.frame();
        checkFrame(f);
        check(driver.pointerWake() && f.next_ms && driver.delay() &&
                  driver.delay() <= earlier(driver.pointerWake(), f.next_ms), "chase schedule");
        check((f.x - x) * distance >= 0 && f.y <= start.y &&
                  f.facing_left == start.facing_left, "backtracking chase");
        if (duration <= 125) check(f.x == start.x && f.y == start.y, "crouch moved");
        if (f.tile == 144 && !tiles.test(9)) {
            const double body = start.size * 5 / 6;
            check(std::abs(f.x - start.x) > .25 * body && start.y - f.y > .45 * body &&
                      start.y - f.y <= 1.65 * body && f.y >= scale.points(work.top),
                  "missing airborne reach or insufficient clearance");
            if (save) driver.image(L"chase.png");
        }
        if (f.tile == 150) {
            check(f.y == start.y && pv_physical_tile(f.tile) == pv_physical_tile(95), "chase landing pose");
            if (save && !tiles.test(15)) driver.image(L"chase-landing.png");
        }
        tiles.set(f.tile - 135);
        x = f.x;
        duration += driver.delay();
        driver.tick(driver.delay());
    }
    const auto end = driver.frame();
    check(tiles.all() && duration == 667 && end.x == x && end.y == start.y && end.action == 15 &&
              end.facing_left == start.facing_left && end.mood == start.mood &&
              std::abs(end.x - start.x - distance * start.size / 96) < .7, "chase lost forward landing");
    check(driver.samples() >= samples + 5 && driver.pointerWake() && driver.pointerWake() <= 60,
          "chase or landing starved the pointer clock");
    result.leaps |= tiles;
    ++result.rounds;
}

template<class Driver>
void swat(Driver& driver, Play& result, bool save) {
    const auto start = driver.frame();
    const auto samples = driver.samples();
    Time elapsed = 0;
    while (elapsed < 400) {
        const auto f = driver.frame();
        const auto tile = 4 + elapsed / 100;
        check(f.action == 2 && f.tile == tile && driver.pointerWake() &&
                  driver.delay() == earlier(driver.pointerWake(), 100 - elapsed % 100) &&
                  f.y == start.y && std::abs(f.x - start.x) < .25 * f.size, "low swat timing or movement");
        if (save && elapsed == 200) driver.image(L"swat.png");
        result.swats.set(tile - 4);
        elapsed += driver.delay();
        driver.tick(driver.delay());
    }
    check(elapsed == 400 && driver.samples() >= samples + 3 && driver.frame().action == 15 &&
              driver.frame().mood == start.mood && driver.pointerWake() && driver.pointerWake() <= 60,
          "swat looped or blocked the next wave");
    ++result.rounds;
}

template<class Driver>
Play chase(Driver& driver, WindowSnapshot& list) {
    Play result;
    for (const int size : {96, 104}) {
        driver.command(size == 96 ? Command::Small : Command::Large);
        result.waves += waves(driver, size, -1, false);
        result.waves += waves(driver, size, 1, true);
        driver.command(Command::Find);
        driver.drop(-600, -size);
        driver.tick(350);
        original(driver, 15);
        check(driver.frame().action == 15 && driver.pointerWake(), "placement disabled pointer");
        for (int i = 0; i < 8; ++i) sample(driver, 120, 8);
        check(driver.frame().action == 15 && driver.pointerWake() == 180, "stationary pointer");
        sample(driver, 800, -32);
        check(driver.pointerWake() == 180, "cross-screen sample");
        for (int dx : {-136, 128, -138}) sample(driver, dx, -40);
        check(driver.frame().action == 15, "fast pass triggered a chase");
        sample(driver, 264, -32);
        check(driver.pointerWake() == 60, "outer ring pointer schedule");
        // 低帧迟到两拍，只送此刻一个绝对点，不补发错过的观察。
        const auto count = driver.samples();
        const auto f = driver.frame();
        driver.target({scale.pixels(f.x + f.size / 2 + 192 * f.size / 96),
                       scale.pixels(f.y + f.size / 2 - 32 * f.size / 96)});
        driver.tick(180);
        check(driver.samples() == count + 1, "late timer replayed samples");
        check(driver.pointerWake() == 60, "near pointer schedule");
        for (int dx : {166, 144}) sample(driver, dx, -32);
        check(driver.frame().action == 15, "premature chase");
        sample(driver, 124, -32);
        leap(driver, result, 61.6, size == 96);

        // 不离开、不重置动作、不等待冷却。新中心右下轻拨，再向左上方扑出。
        for (int dx : {120, 108, 96}) sample(driver, dx, 8);
        // 空中也有观察，落地时距下一拍常不足 60 ms。继续轻晃至满三拍。
        if (driver.frame().action == 15) sample(driver, 108, 8);
        swat(driver, result, size == 96);
        for (int dy : {-12, -36, -58}) sample(driver, -120, dy);
        if (driver.frame().action == 15) sample(driver, -120, -36);
        leap(driver, result, -57.6, false);
        for (int dx : {-120, -130, -120}) sample(driver, dx, 8);
        if (driver.frame().action == 15) sample(driver, -130, 8);
        check(driver.frame().facing_left != 0, "low wave did not face the pointer");
        swat(driver, result, false);
    }

    driver.command(Command::Small);
    // 上方净空不足，或被前窗挡住去路，只能轻拨。无阻挡的窗角另测扑空。
    for (bool narrow : {false, true}) {
        driver.command(Command::Find);
        list = {};
        list.add(9, narrow ? Area{-798, -825, -100, -300} : Area{-1290, -1000, -255, -687},
                 work, scale);
        list.add(ledgeId, ledge, work, scale);
        driver.drop(dropX, -448);
        driver.tick(350);
        original(driver, 15);
        for (int dy : {-12, -36, -58}) sample(driver, 120, dy);
        check(driver.frame().action == 2 && driver.support() == ledgeId, "unsafe leap instead of low swat");
        driver.tick(400);
        check(driver.frame().x == dropX && driver.support() == ledgeId, "swat left its ledge");
    }
    driver.command(Command::Find);
    list = {};
    list.add(ledgeId, ledge, work, scale);
    driver.drop(dropX, -448);
    driver.tick(350);
    original(driver, 15);
    check(driver.support() == ledgeId, "chase ledge placement");
    const auto start = driver.frame();
    for (int dy : {-12, -36, -58}) sample(driver, 120, dy);
    check(driver.frame().action == 20, "ledge prevented high chase");
    driver.tick(200);
    list = {};
    list.add(ledgeId, {-1170, -585, -135, -117}, work, scale);
    driver.tick(200);
    check(driver.support() == ledgeId && driver.frame().x > start.x + 90 &&
              driver.frame().y < start.y - 50, "moving ledge reset the jump");
    driver.tick(267);
    check(driver.support() == ledgeId && std::abs(driver.frame().x - start.x - 80 - 57.6) < .7 &&
              driver.frame().y == start.y - 30, "landing lost ledge displacement");
    for (int dy : {-12, -36, -58}) sample(driver, -120, dy);
    check(driver.frame().action == 20, "new landing did not accept another chase");
    list = {};
    driver.tick(200);
    check(!driver.support() && flying(driver.frame().action), "vanished ledge retained jump");

    driver.command(Command::Find);
    driver.command(Command::Sit);
    original(driver, 15);
    for (int dy : {-12, -36, -58}) sample(driver, -120, dy);
    check(driver.frame().action == 20 && driver.frame().facing_left, "return after ledge loss");
    return result; // 保留腾跃首帧，接下来用实际按下和拖放接管。
}

struct Show {
    Command command;
    const wchar_t* label;
    const wchar_t* image;
    unsigned still;
};

constexpr Show shows[]{
    {Command::HighFive, L"击掌", L"highfive.png", 156},
    {Command::Wash, L"洗脸", L"wash.png", 169},
    {Command::Yawn, L"伸懒腰", L"yawn.png", 181},
    {Command::Roll, L"打滚", L"roll.png", 193},
    {Command::Flutter, L"扇翅膀", L"flutter.png", 205},
    {Command::Sneeze, L"星星喷嚏", L"sneeze.png", 217},
};

// Follow actual native deadlines. The high-five invitation needs a real
// gesture (event 1) before the second half of the sheet can become visible.
template<class Driver>
unsigned performances(Driver& driver) {
    driver.command(Command::Sit);
    original(driver, 15);
    const auto home = driver.frame();
    unsigned seen = 0;
    for (const auto& show : shows) {
        driver.perform(show);
        const auto code = static_cast<unsigned>(id(show.command));
        const bool highFive = show.command == Command::HighFive;
        for (unsigned offset = 0; offset < 12; ++offset) {
            const auto f = driver.frame();
            check(f.action == code && f.tile == 151 + seen && f.x == home.x && f.y == home.y,
                  "performance skipped a tile or moved the pet");
            check(f.next_ms && driver.delay() == f.next_ms && !driver.pointerWake(), "performance clock");
            if (offset == (highFive ? 7U : 6U)) driver.showImage(show);
            if (highFive && offset == 5) {
                driver.tick(2700);
                check(driver.frame().tile == 156, "raised paw not held");
                driver.highFive();
            } else {
                driver.tick(driver.delay());
            }
            ++seen;
        }
        check(driver.frame().action != code && driver.frame().x == home.x && driver.frame().y == home.y,
              "performance looped or shifted its landing");
    }

    const auto mood = driver.frame().mood;
    driver.perform(shows[0]);
    driver.tick(3299);
    check(driver.frame().tile == 156, "early high-five timeout");
    driver.tick(1);
    check(driver.frame().tile == 155, "unanswered high-five did not withdraw");
    driver.tick(416);
    check(driver.frame().tile == 151, "unanswered high-five skipped the return");
    driver.tick(1);
    check(driver.frame().action != 21 && driver.frame().mood == mood, "high-five timeout penalty");

    driver.command(Command::Pause);
    for (const bool reduced : {false, true}) {
        if (reduced) driver.command(Command::Reduce);
        for (const auto& show : shows) {
            driver.perform(show);
            const auto code = static_cast<unsigned>(id(show.command));
            const auto f = driver.frame();
            check(f.paused && f.action == code && f.tile == (reduced ? show.still : starts[code - 1]) &&
                      driver.delay() && !driver.pointerWake(), "manual performance while paused");
            driver.tick(500);
            check(driver.frame().action == code && driver.frame().paused &&
                      (reduced ? driver.frame().tile == show.still : driver.frame().tile != f.tile),
                  "reduced or paused pose");
            driver.tick(4000);
            check(driver.frame().action != code && driver.frame().paused && !driver.delay(),
                  "paused performance did not return to sleep");
        }
    }
    driver.command(Command::Normal);
    driver.command(Command::Resume);
    return seen;
}

struct Arc {
    Vector apex{}, landing{};
    Time spread = 0, duration = 0;
    double descent = 0;
};

// 以松手帧为起点找展翼和落地事件。以相邻帧位移实测末段速度。
template<class Driver>
Arc arc(Driver& driver) {
    const auto start = driver.frame();
    const double body = start.size * 5 / 6;
    check(start.action == 6 && start.x == -600 && start.y == -start.size, "release position or DPI");
    Arc result;
    while (flying(driver.frame().action) && result.duration < 3000) {
        const auto before = driver.frame();
        driver.tick(2);
        result.duration += 2;
        const auto f = driver.frame();
        check(f.x >= before.x && f.x - start.x <= 5 * body + .01, "toss reversed or exceeded five bodies");
        if (f.action == 7 && !result.spread) {
            result.spread = result.duration;
            result.apex = {f.x + 1000, f.y + 720};
            check(start.y - f.y > .9 * body && start.y - f.y <= 2.5 * body &&
                      f.x - start.x > 1.5 * body, "upward velocity lost");
        } else if (f.action == 7) {
            check(f.y >= before.y, "wings opened before the apex");
            result.descent = (f.y - before.y) * 500;
        }
    }
    const auto end = driver.frame();
    result.landing = {end.x + 1000, end.y + 720};
    check(result.spread && result.duration - result.spread > 500 && std::abs(result.descent / body - 2.2) < .01,
          "missing slow glide after apex");
    check(end.action == 8 && end.y == start.y && end.x - start.x > 3.3 * body, "short toss or missed landing");
    return result;
}

// 150% 屏幕上以不同的真实间隔送达最终位移，覆盖短于和长于 48 ms 的时标。
struct Flick { int speed, pixels; Time ms; };
constexpr Flick flicks[]{{640, 72, 75}, {800, 60, 50}, {1100, 66, 40}, {1600, 72, 30}, {2100, 63, 20}};
using Trajectories = std::array<Arc, std::size(flicks)>;

template<class Driver>
Trajectories flights(Driver& driver, WindowSnapshot& list) {
    Trajectories standard{};
    for (const int size : {96, 104}) {
        driver.command(size == 96 ? Command::Small : Command::Large);
        const auto launch = [&](int x, int y, int sign, int vertical = -1, Flick flick = flicks[0]) {
            driver.command(Command::Find);
            driver.command(Command::Sit);
            driver.toss(x, y, flick.pixels * sign, flick.pixels * vertical, flick.ms);
            check(driver.frame().action == 6, "no launch after flick");
        };
        const auto contact = [&] {
            bool glided = false;
            for (int i = 0; flying(driver.frame().action) && i < 300; ++i) {
                driver.tick(8);
                glided |= driver.frame().action == 7;
            }
            return glided;
        };
        Trajectories paths{};
        for (std::size_t i = 0; i < paths.size(); ++i) {
            launch(-600, -size, 1, -1, flicks[i]);
            paths[i] = arc(driver);
            if (i) check(paths[i].apex.y < paths[i - 1].apex.y && paths[i].duration > paths[i - 1].duration &&
                             paths[i].landing.x > paths[i - 1].landing.x, "different velocities produced identical tosses");
        }
        if (size == 96) {
            standard = paths;
            const auto& slow = paths.front();
            check(std::abs(slow.apex.x - 531.072) < 1 && std::abs(slow.apex.y - 542.08) < 1 &&
                      std::abs(slow.landing.x - 688.54) < 1 && std::abs(paths[1].landing.x - 720.42) < 1 &&
                      std::abs(paths[3].landing.x - 761.92) < 1, "incorrect DPI or softened diagonal velocity");
        }
        // 150% 屏幕上的整数像素轨迹，约 (240, -115.56) 及 (1800, -300) 点/秒。
        for (const auto shortFlick : {false, true}) {
            driver.command(Command::Find);
            driver.command(Command::Sit);
            if (shortFlick) driver.toss(-600, -size, 54, -9, 20);
            else driver.toss(-600, -size, 27, -13, 75);
            driver.tick(48);
            check(flying(driver.frame().action) && driver.frame().x > -600 && driver.frame().y < -size - 1,
                  "lost shallow upward angle");
        }
        for (const auto sign : {-1, 1}) {
            const int edge = sign > 0 ? -size : -1000;
            launch(edge - sign * 100, -320, sign);
            check(!contact() && driver.frame().action == 13 && driver.frame().x == edge &&
                      driver.frame().facing_left == unsigned(sign > 0), "airborne wall catch");
            const auto y = driver.frame().y;
            driver.tick(50);
            check(driver.frame().y == y, "missing initial wall grip");
            driver.tick(280);
            const auto first = driver.frame().y;
            driver.tick(333);
            check(y < first && first < driver.frame().y && driver.frame().x == edge,
                  "wall descent did not step down");
            for (int i = 0; driver.frame().action == 13 && i < 300; ++i) driver.tick(16);
            check(driver.frame().action == 8 && driver.frame().y == -size, "climb did not land");
        }
        launch(-300, -400, 1);
        check(contact() && driver.frame().action == 13 && driver.frame().x == -size &&
                  driver.frame().facing_left, "gliding pet missed wall");
        if (size == 96) driver.image(L"wall-catch.png");

        launch(-size - 24, -size - 8, 1, 0);
        check(!contact() && driver.frame().action == 8 && driver.frame().x == -size && driver.frame().y == -size,
              "insufficient clearance for wall climb");

        // 与右墙相交的抛物线先穿过窗沿。支撑位置须保持到窗口消失。
        list.add(ledgeId, {-975, -426, 0, -60}, work, scale);
        launch(-365, -320, 1);
        check(contact() && driver.frame().action == 8 && driver.frame().x < -size &&
                  driver.support() == ledgeId &&
                  std::abs(driver.frame().y + size * 250. / 256 + 284) < .01, "wall stole ledge landing");
        driver.tick(350);
        check(driver.support() == ledgeId && driver.frame().action == 15, "lost landing");
        list = {};
        driver.tick(200);
        check(!driver.support() && flying(driver.frame().action), "lost ledge did not drop");
    }
    driver.command(Command::Small);
    driver.command(Command::Find);
    return standard;
}

struct WindowResults {
    unsigned flightTicks = 0;
    unsigned flightSamples = 0;
    unsigned losses = 0;
    unsigned floorSamples = 0;
};

// The same script drives the hidden HWND + DLL and the portable static core.
// Only the desktop rectangles are simulated. All poses and contact decisions
// must arrive through the core, with the production WindowWatch scheduler.
template<class Driver>
WindowResults windows(Driver& driver, WindowSnapshot& list) {
    WindowResults result;
    const auto perched = [&](double x, double top) {
        const auto f = driver.frame();
        return driver.support() == ledgeId && std::abs(f.x - x) < .01 &&
               std::abs(f.y + f.size * 250 / 256 - top) < .01;
    };
    const auto normal = [&] {
        list = {};
        list.add(ledgeId, ledge, work, scale);
        list.add(7, occluder, work, scale);
    };
    const auto land = [&] {
        normal();
        const auto before = driver.reads();
        driver.drop();
        check(driver.reads() == before + 1 && flying(driver.frame().action),
              "mouse-up must refresh before launch");
        for (unsigned i = 0; !driver.support() && i < 200; ++i) {
            driver.tick(16);
            ++result.flightTicks;
        }
        result.flightSamples += driver.reads() - before - 1;
        check(perched(dropX, -360), "window landing, Z order or contact line");
        driver.tick(400);
        check(perched(dropX, -360), "lost stationary ledge");
    };
    const auto lose = [&](const char* reason) {
        const auto y = driver.frame().y;
        driver.tick(200);
        const auto f = driver.frame();
        check(!driver.support() && flying(f.action) && f.next_ms && f.y == y &&
                  driver.delay() == f.next_ms, reason);
        driver.tick(300);
        check(driver.frame().y > y, "window loss did not advance the fall");
        ++result.losses;
    };
    const auto floor = [&] {
        for (int i = 0; flying(driver.frame().action) && i < 300; ++i) driver.tick(16);
        check(!driver.support() && driver.frame().action == 8 && driver.frame().y == -96,
              "floor after ledge loss");
        const auto before = driver.reads();
        for (int i = 0; i < 12; ++i) driver.tick(250);
        result.floorSamples += driver.reads() - before;
    };

    land();
    driver.scene(L"window-landing.png", list);
    driver.command(Command::Sit);
    const auto pose = driver.frame().action;
    driver.command(Command::Pause);
    check(!driver.frame().next_ms && driver.delay() && driver.delay() <= 200,
          "quiet window must keep support detection");
    list = {};
    list.add(ledgeId, {-1170, -585, -135, -117}, work, scale);
    driver.tick(200);
    check(perched(-540, -390) && driver.frame().action == pose && driver.frame().paused,
          "moving a window interrupted the paused pose");
    driver.scene(L"window-moved.png", list);
    driver.perform(shows[1]);
    normal();
    driver.tick(250);
    check(perched(dropX, -360) && driver.frame().action == 22 && driver.frame().paused,
          "paused manual wash did not follow the window");
    list = {};
    list.add(ledgeId, {-1170, -585, -135, -117}, work, scale);
    driver.tick(1250);
    check(perched(-540, -390) && !driver.frame().next_ms && driver.frame().paused,
          "manual wash changed the paused window");
    driver.command(Command::Open);
    normal();
    driver.tick(200);
    check(perched(dropX, -360) && !driver.frame().next_ms, "chat lost support or restarted activity");
    driver.command(Command::Close);
    driver.command(Command::Resume);
    driver.command(Command::Walk);
    driver.tick(250);
    check(driver.frame().action == 3 && std::abs(driver.frame().x - dropX) > 10 &&
              driver.support() == ledgeId, "manual window walk");
    const double x = driver.frame().x;
    driver.command(Command::Run);
    driver.tick(125);
    check(driver.frame().action == 18 && std::abs(std::abs(driver.frame().x - x) - 25) < 1 &&
              driver.support() == ledgeId, "manual window run");
    driver.command(Command::Stand);

    list = {};
    list.add(ledgeId, {-1290, -540, -1251, -72}, work, scale);
    lose("shrunken window retained support");
    floor();

    land();
    driver.command(Command::Flutter);
    driver.tick(250);
    check(perched(dropX, -360) && driver.frame().action == 25, "performance left the window");
    list = {};
    list.add(7, occluder, work, scale);
    list.add(ledgeId, ledge, work, scale);
    lose("higher Z order did not hide the ledge");
    driver.scene(L"window-occluded.png", list);
    floor();

    land();
    driver.command(Command::Pause);
    list = {}; // Minimized, cloaked, closed or unavailable.
    lose("missing window left a paused pet suspended");
    floor();
    check(!driver.delay() && driver.frame().paused, "quiet ground must not schedule a wakeup");
    driver.command(Command::Resume);

    // The previous snapshot is empty. With the feet 5.75 points below a
    // newly exposed ledge, only a pre-release refresh can catch it in time.
    normal();
    const auto before = driver.reads();
    driver.drop(dropX, -448);
    check(driver.reads() == before + 1 && perched(dropX, -360), "gentle placement on a new ledge");
    list = {};
    driver.command(Command::Find);
    check(!driver.support() && driver.frame().y == -96, "recovery retained window support");
    check(result.flightSamples && result.flightSamples * 3 < result.flightTicks,
          "flight enumeration was missing or too frequent");
    check(!result.floorSamples, "floor animation performed a desktop scan");
    return result;
}

} // namespace pv::test
