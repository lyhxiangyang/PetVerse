#pragma once

#include "../src/desktop.hpp"
#include "../src/sprite.hpp"
#include <bitset>

namespace pv::test {

inline void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

inline void checkFrame(const PvFrame& f) {
    check(f.action >= 1 && f.action <= actionCount && f.tile >= starts[f.action - 1] &&
              f.tile < starts[f.action], "action/tile mismatch");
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

// Move only a deterministic test pointer. Drive actual frame/poll deadlines,
// including idle tile changes in between samples, instead of calling pv_pointer
// directly or jumping to the desired animation.
template<class Driver>
unsigned chase(Driver& driver) {
    driver.command(Command::Sit);
    const auto home = driver.frame();
    check(home.action == 15 && driver.pointerWake() == 180, "idle pointer schedule");
    const auto sample = [&](int dx) {
        driver.target({scale.pixels(home.x + home.size / 2 + dx),
                       scale.pixels(home.y + home.size / 2 - 32)});
        const auto before = driver.samples();
        Time left = driver.pointerWake();
        check(left > 0 && left <= 180, "pointer deadline not armed");
        while (left) {
            const Time wake = driver.delay();
            check(wake && wake <= left, "frame or pointer starved");
            driver.tick(wake);
            left -= wake;
        }
        check(driver.samples() == before + 1, "missed or replayed pointer sample");
    };
    for (int i = 0; i < 5; ++i) sample(-124);
    check(driver.frame().action == 15, "still pointer launched a chase");
    sample(-264);
    check(driver.pointerWake() == 180, "far pointer schedule");
    sample(-192);
    check(driver.pointerWake() == 60, "near pointer schedule");
    sample(-166);
    sample(-144);
    check(driver.frame().action == 15, "premature chase");
    sample(-124);
    check(driver.frame().action == 20 && driver.frame().tile == 135 && driver.frame().facing_left,
          "left chase must start with the crouch");

    const auto count = driver.samples();
    std::bitset<16> tiles;
    Time duration = 0;
    while (driver.frame().action == 20 && duration < 1000) {
        const auto f = driver.frame();
        checkFrame(f);
        check(!driver.pointerWake() && f.next_ms && driver.delay() == f.next_ms, "busy chase schedule");
        if (f.tile == 144 && !tiles.test(9)) {
            check(f.x < home.x - 20 && f.y < home.y - 20, "chase did not jump towards the pointer");
            driver.chaseImage();
        }
        tiles.set(f.tile - 135);
        duration += driver.delay();
        driver.tick(driver.delay());
    }
    check(tiles.all() && duration == 667 && driver.frame().x == home.x && driver.frame().y == home.y &&
              driver.frame().mood == home.mood, "chase did not finish at its starting position");

    driver.command(Command::Sit);
    driver.tick(2500);
    driver.tick(2800);
    check(!driver.pointerWake() && driver.samples() == count, "pointer queried during cooldown");
    driver.tick(33);
    driver.command(Command::Sit);
    sample(600); // Off this monitor. Unavailable input cannot re-arm a chase.
    for (int dx : {144, 122, 100}) sample(dx);
    check(driver.frame().action != 20, "unavailable sample counted as an exit");
    sample(600); // Clear the candidate. A far sample still has to reach the core.
    sample(-420); // Same monitor, beyond 4 body lengths. Send only valid=2.
    for (int dx : {144, 122, 100}) sample(dx);
    check(driver.frame().action == 20 && !driver.frame().facing_left, "return visit did not launch right");
    return static_cast<unsigned>(tiles.count());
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
        driver.tick(2500);
        check(!driver.support() && driver.frame().y == -96, "floor after ledge loss");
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
