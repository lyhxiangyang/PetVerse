#pragma once

#include "../src/desktop.hpp"
#include "../src/sprite.hpp"
#include <bitset>
#include <ostream>
#include <set>

namespace pv {
// Expectations specific to the shipped character. No production code knows
// these ranges. Some actions share cells, including two transition cells.
constexpr unsigned starts[]{0, 4, 8, 18, 25, 30, 34, 42, 47, 55, 63, 71, 79, 87, 95,
                            103, 111, 119, 127, 135, 141, 147, 159, 171, 183, 195, 207};
constexpr unsigned legacyActions = 32, priorActions = 43, actionCount = 86, firstTransition = 207, transitionTiles = 8;
constexpr unsigned physicalTiles = 256, tileCount = 262, actionTiles = tileCount - transitionTiles + 4;
inline unsigned actionIndex(unsigned tag) { return tag - 1; }
inline bool transitionCell(unsigned tile) { return tile >= firstTransition && tile < firstTransition + transitionTiles; }
inline bool transition(const Frame& frame) { return frame.has(PV_FLAG_TRANSITION); }
inline unsigned expectedPhysical(unsigned logical) {
    unsigned index = logical;
    if (logical == 46) return 0;
    for (auto reused : {46U, 146U, 158U, 170U, 182U, 194U}) {
        if (logical == reused) return 94;
        if (logical > reused) --index;
    }
    return index;
}
} // namespace pv

namespace pv::test {

inline void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

inline void checkFrame(const Frame& f) {
    check(f.action && f.action <= actionCount && f.action == f.clip + 1 && f.facing_left <= 1 &&
          f.stamp && !f.reserved && f.tile < tileCount &&
          f.physical == expectedPhysical(f.tile) &&
          (transition(f) ? transitionCell(f.tile) :
           !transitionCell(f.tile) || (f.action == 33 && f.tile >= 213) ||
           ((f.action == 65 || f.action == 68) && f.tile >= 211)),
          "action/tile mismatch");
    if (transition(f)) {
        check(!f.reduced && f.next_ms && !f.zoneSet, "transition metadata");
        return;
    }
    if (f.action <= 26) {
        check((f.action == 21 && f.reduced && f.tile == 140) ||
              (f.tile >= starts[f.action - 1] && f.tile < starts[f.action]), "action/tile range");
        return;
    }
    if (f.action > priorActions) {
        // 44..86 in the bundled star manifest. Include reduced cells and
        // check the event even where the new reaction borrows older art.
        struct Binding {
            unsigned event;
            std::initializer_list<unsigned> cells;
        };
        static const Binding bindings[]{
            {PV_EVT_AIR_RISE, {221, 226}}, {PV_EVT_DRAG_UNHOOK, {186, 34, 25}},
            {PV_EVT_DRAG_LIFT, {32, 25}}, {PV_EVT_PLACE_SIDE, {220, 25}},
            {PV_EVT_PLACE_TOP, {25, 186}}, {PV_EVT_THROW_LEVEL, {221, 187}},
            {PV_EVT_THROW_DOWN, {30, 32}}, {PV_EVT_AIR_APEX, {33, 34, 36}},
            {PV_EVT_AIR_CEILING, {230, 30}}, {PV_EVT_AIR_WALL_UP, {186, 187}},
            {PV_EVT_AIR_WALL_DOWN, {32, 229}}, {PV_EVT_EDGE_HANG_DROP, {186, 32}},
            {PV_EVT_LAND_ENTRY, {42, 45, 0, 46}}, {PV_EVT_LAND_CLIMB, {218, 44, 0, 46}},
            {PV_EVT_LAND_GLIDE, {231, 42, 45, 46}}, {PV_EVT_LAND_THROW, {43, 217, 45, 46}},
            {PV_EVT_LEDGE_BLOCKED, {230, 32}}, {PV_EVT_LEDGE_ADJUST, {217, 45, 0}},
            {PV_EVT_TRAVEL_TURN, {0, 217}}, {PV_EVT_CHAT_OPEN, {112, 114, 95}},
            {PV_EVT_INVITE_TIMEOUT, {100, 95}},
            {PV_EVT_ROAM_FLY_READY, {211, 212, 213, 214, 0, 42, 43, 217}},
            {PV_EVT_ROAM_FLY_UP, {226, 227, 228}}, {PV_EVT_ROAM_FLY_DOWN, {36, 229}},
            {PV_EVT_ROAM_HOP_READY, {211, 212, 213, 214, 0, 42, 43, 44}},
            {PV_EVT_ROAM_HOP_UP, {226, 228}}, {PV_EVT_ROAM_HOP_DOWN, {229, 32}},
            {PV_EVT_LEDGE_HIDE, {232, 233, 234}}, {PV_EVT_LEDGE_REVEAL, {235, 232}},
            {PV_EVT_LEDGE_BALANCE, {236, 237}}, {PV_EVT_LEDGE_FISH, {241, 242, 243, 244, 245, 246}},
            {PV_EVT_LEDGE_NAP, {247, 248, 249}}, {PV_EVT_CORNER_NEST, {238, 239, 240}},
            {PV_EVT_CROSS_POINT, {250, 251}}, {PV_EVT_CROSS_READY, {252, 253}},
            {PV_EVT_CROSS_AIR, {254, 255, 256}}, {PV_EVT_CROSS_LAND, {257, 258}},
            {PV_EVT_CHAIN_PAIR, {113, 259, 100, 95}}, {PV_EVT_CHAIN_REPEAT, {150, 260, 152, 136, 95}},
            {PV_EVT_REUNION_CALM, {136, 100, 160, 162, 164, 167, 169, 95}},
            {PV_EVT_REUNION_PLAY, {137, 139, 138, 184, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194}},
            {PV_EVT_BUBBLE_LIFT, {261, 60, 59, 224, 95}},
            {PV_EVT_BUBBLE_POP, {204, 203, 195, 95}},
        };
        static_assert(std::size(bindings) == actionCount - priorActions);
        const auto& binding = bindings[f.action - priorActions - 1];
        check(f.event == binding.event && !f.zoneSet &&
              std::find(binding.cells.begin(), binding.cells.end(), f.tile) != binding.cells.end(),
              "wrong new reaction or logical cell");
        return;
    }
    constexpr unsigned events[]{PV_EVT_DRAG_CATCH, PV_EVT_DRAG_WAIT, PV_EVT_THROW_UP,
                                PV_EVT_LAND_HARD, PV_EVT_LAND_SOFT, PV_EVT_LEDGE_LOST,
                                PV_EVT_LAND_PLACE_LEDGE, PV_EVT_LAND_CATCH_LEDGE,
                                PV_EVT_RIDE_LEFT, PV_EVT_RIDE_RIGHT, PV_EVT_RIDE_UP, PV_EVT_RIDE_DOWN,
                                PV_EVT_RIDE_STOP, PV_EVT_DRAG_SWING, PV_EVT_ECHO_FIRST,
                                PV_EVT_ECHO_SECOND, PV_EVT_ECHO_THIRD};
    constexpr unsigned frames[][4]{{32, 30, 28, 28}, {186, 187, 188, 187}, {34, 36, 34, 36},
                                   {43, 44, 45, 46}, {44, 45, 45, 46}, {190, 192, 190, 192},
                                   {213, 214, 0, 46}, {219, 42, 45, 46},
                                   {215, 216, 215, 216}, {215, 216, 215, 216},
                                   {42, 43, 42, 43}, {45, 217, 45, 217}, {218, 44, 0, 0},
                                   {220, 25, 221, 25}, {222, 225, 222, 225},
                                   {223, 225, 223, 225}, {224, 225, 224, 225}};
    static_assert(std::size(events) == priorActions - 26 && std::size(frames) == std::size(events));
    const auto& cells = frames[f.action - 27];
    check(f.event == events[f.action - 27] && !f.zoneSet &&
          std::find(std::begin(cells), std::end(cells), f.tile) != std::end(cells),
          "reaction frame or semantics");
}

// 事件已切换行为，首张可见的动作原画可能在过渡之后才到达。
// 沿现有时钟走到那一格，不能把过渡当作原画或跳过整段动作。
template<class Driver>
void original(Driver& driver, unsigned action) {
    for (unsigned n = 0; n < 32 && transition(driver.frame()); ++n) {
        const auto wake = driver.delay();
        check(driver.frame().action == action && wake && wake <= driver.frame().next_ms,
              "transition lost action or deadline");
        driver.tick(wake);
    }
    checkFrame(driver.frame());
    check(driver.frame().action == action && !transition(driver.frame()), "missing original pose");
}

struct Touch {
    double u, v;
    unsigned action;
    Point local(int side, bool left) const {
        const auto x = static_cast<int>(u * side);
        return {left ? side - 1 - x : x, static_cast<int>(v * side)};
    }
};

constexpr Touch front[]{
    {.5, .25, 4}, {.5, .45, 26}, {.5, .65, 24},
    {.26, .59, 25}, {.73, .59, 25}, {.35, .85, 2}
};
constexpr Touch loaf[]{
    {.5, .65, 26}, {.20, .80, 25}, {.76, .71, 25},
    {.36, .89, 2}, {.50, .89, 2}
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

struct Show {
    unsigned index, action;
    const wchar_t* label;
    const wchar_t* image;
    unsigned still;
};

constexpr Show shows[]{
    {0, 20, L"击掌", L"highfive.png", 140},
    {1, 22, L"洗脸", L"wash.png", 153},
    {2, 23, L"伸懒腰", L"yawn.png", 165},
    {3, 24, L"打滚", L"roll.png", 177},
    {4, 25, L"扇翅膀", L"flutter.png", 189},
    {5, 26, L"星星喷嚏", L"sneeze.png", 201},
};

// Follow actual native deadlines. The high-five invitation needs a real
// committed gesture before the second half of the sheet can become visible.
template<class Driver>
unsigned performances(Driver& driver) {
    driver.command(Command::Sit);
    original(driver, 15);
    const auto home = driver.frame();
    unsigned seen = 0;
    for (const auto& show : shows) {
        driver.perform(show);
        const auto code = show.action;
        const bool highFive = show.index == 0;
        for (unsigned offset = 0; offset < 12; ++offset) {
            const auto f = driver.frame();
            check(f.action == (highFive && offset >= 6 ? 21u : code) && f.tile == 135 + seen && f.x == home.x && f.y == home.y,
                  "performance skipped a tile or moved the pet");
            check(f.next_ms && driver.delay() == f.next_ms, "performance clock");
            if (offset == (highFive ? 7U : 6U)) driver.showImage(show);
            if (highFive && offset == 5) {
                driver.tick(2882);
                check(driver.frame().tile == 140 && driver.frame().has(PV_FLAG_CAN_ACCEPT), "raised paw not held");
                driver.highFive();
            } else {
                driver.tick(driver.delay());
            }
            ++seen;
        }
        check(driver.frame().action != code && (!highFive || driver.frame().action != 21) && driver.frame().x == home.x && driver.frame().y == home.y,
              "performance looped or shifted its landing");
    }

    const auto mood = driver.frame().mood;
    driver.perform(shows[0]);
    driver.tick(3299);
    check(driver.frame().tile == 140, "early high-five timeout");
    driver.tick(1);
    check(driver.frame().tile == 139, "unanswered high-five did not withdraw");
    driver.tick(416);
    check(driver.frame().tile == 135, "unanswered high-five skipped the return");
    driver.tick(1);
    check(driver.frame().action == 64 && driver.frame().event == PV_EVT_INVITE_TIMEOUT &&
          driver.frame().mood == mood, "high-five timeout or penalty");
    driver.tick(450);
    check(driver.frame().action == 15 && driver.frame().mood == mood, "timeout did not settle");

    driver.command(Command::Pause);
    for (const bool reduced : {false, true}) {
        if (reduced) driver.command(Command::Reduce);
        for (const auto& show : shows) {
            driver.perform(show);
            const auto code = show.action;
            const auto f = driver.frame();
            check(f.paused && f.action == code && f.tile == (reduced ? show.still : starts[code - 1]) &&
                      driver.delay(), "manual performance while paused");
            driver.tick(500);
            check(driver.frame().action == code && driver.frame().paused &&
                      (reduced ? driver.frame().tile == show.still : driver.frame().tile != f.tile),
                  "reduced or paused pose");
            if (reduced && !show.index) {
                check(driver.frame().has(PV_FLAG_CAN_ACCEPT), "reduced invitation not actionable");
                driver.highFive();
                check(driver.frame().physical == f.physical && driver.frame().clip != f.clip &&
                          !driver.frame().has(PV_FLAG_INVITING | PV_FLAG_CAN_ACCEPT),
                      "shared still retained stale invitation flags");
            }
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
    check(start.action == 29 && start.event == PV_EVT_THROW_UP && start.x == -600 && start.y == -start.size, "release position or DPI");
    Arc result;
    while (driver.frame().has(PV_FLAG_AIRBORNE) && result.duration < 3000) {
        const auto before = driver.frame();
        driver.tick(2);
        result.duration += 2;
        const auto f = driver.frame();
        check(f.x > before.x && f.x <= -f.size, "toss froze, reversed or crossed a wall");
        if (f.event == PV_EVT_AIR_APEX && !result.spread) {
            result.spread = result.duration;
            result.apex = {f.x + 1000, f.y + 720};
            check(start.y - f.y > .9 * body && start.y - f.y <= 2.5 * body &&
                      f.x - start.x > 1.4 * body, "upward velocity lost");
        } else if (f.action == 7) {
            check(f.y >= before.y, "wings opened before the apex");
            result.descent = (f.y - before.y) * 500;
        }
    }
    const auto end = driver.frame();
    result.landing = {end.x + 1000, end.y + 720};
    check(result.spread && result.duration - result.spread > 500 && std::abs(result.descent / body - 2.2) < .01,
          "missing slow glide after apex");
    check(end.action == 58 && end.event == PV_EVT_LAND_GLIDE && end.y == start.y && end.x - start.x > 3.1 * body, "short toss or missed landing");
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
            check(driver.frame().action == (vertical < 0 ? 29u : 49u), "no launch after flick");
        };
        const auto contact = [&] {
            bool glided = false;
            for (int i = 0; driver.frame().has(PV_FLAG_AIRBORNE) && i < 300; ++i) {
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
            check(std::abs(slow.apex.x - 524.05356) < 1 && std::abs(slow.apex.y - 542.08) < 1 &&
                      std::abs(slow.landing.x - 670.97453) < 1 && std::abs(paths[1].landing.x - 707.415) < 1 &&
                      std::abs(paths[3].landing.x - 785.426) < 1, "incorrect DPI or softened diagonal velocity");
        }
        // 150% 屏幕上的整数像素轨迹，约 (240, -115.56) 及 (1800, -300) 点/秒。
        for (const auto shortFlick : {false, true}) {
            driver.command(Command::Find);
            driver.command(Command::Sit);
            if (shortFlick) driver.toss(-600, -size, 54, -9, 20);
            else driver.toss(-600, -size, 27, -13, 75);
            driver.tick(48);
            check(driver.frame().has(PV_FLAG_AIRBORNE) && driver.frame().x > -600 && driver.frame().y < -size - 1,
                  "lost shallow upward angle");
        }
        for (const auto sign : {-1, 1}) {
            const int edge = sign > 0 ? -size : -1000;
            launch(edge - sign * 100, -320, sign);
            const Time catchMs = size == 96 ? 253 : 242;
            driver.tick(catchMs - 1);
            check(driver.frame().has(PV_FLAG_AIRBORNE) && driver.frame().action == 44 &&
                  (edge - driver.frame().x) * sign > 0, "early wall catch");
            driver.tick(1);
            check(driver.frame().action == 53 && driver.frame().has(PV_FLAG_EDGE) && driver.frame().x == edge &&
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
            check(driver.frame().action == 57 && driver.frame().event == PV_EVT_LAND_CLIMB &&
                  driver.frame().y == -size, "climb did not land");
            launch(edge - sign * 250, -320, sign);
            driver.tick(size == 96 ? 779 : 718);
            check(driver.frame().action == 7 && (edge - driver.frame().x) * sign > 0, "early glide catch");
            driver.tick(1);
            check(driver.frame().action == 54 && driver.frame().has(PV_FLAG_EDGE) &&
                  driver.frame().x == edge, "late glide catch");
        }
        launch(-300, -400, 1);
        check(contact() && driver.frame().action == 54 && driver.frame().has(PV_FLAG_EDGE) &&
                  driver.frame().x == -size &&
                  driver.frame().facing_left, "gliding pet missed wall");
        driver.tick(170);
        check(driver.frame().action == 13 && driver.frame().facing_left, "wall cue swallowed climb");
        if (size == 96) driver.image(L"wall-catch.png");

        launch(-size - 24, -size - 8, 1, 0);
        check(!contact() && driver.frame().action == 59 && driver.frame().x == -size && driver.frame().y == -size,
              "insufficient clearance for wall climb");

        // 与右墙相交的抛物线先穿过窗沿。支撑位置须保持到窗口消失。
        list.add(ledgeId, {-975, -426, 0, -60}, work, scale);
        launch(-365, -320, 1);
        check(contact() && driver.frame().event == PV_EVT_LAND_CATCH_LEDGE &&
                  driver.frame().action == 34 && driver.frame().x < -size &&
                  driver.support() == ledgeId &&
                  std::abs(driver.frame().y + size * 250. / 256 + 284) < .01, "wall stole ledge landing");
        driver.tick(350);
        check(driver.support() == ledgeId && driver.frame().action == 15, "lost landing");
        list = {};
        driver.tick(200);
        check(!driver.support() && driver.frame().has(PV_FLAG_AIRBORNE), "lost ledge did not drop");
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
        check(driver.reads() == before + 1 && driver.frame().has(PV_FLAG_AIRBORNE),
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
        check(!driver.support() && f.has(PV_FLAG_AIRBORNE) && f.next_ms && f.y == y &&
                  driver.delay() == f.next_ms, reason);
        driver.tick(300);
        check(driver.frame().y > y, "window loss did not advance the fall");
        ++result.losses;
    };
    const auto floor = [&] {
        for (int i = 0; driver.frame().has(PV_FLAG_AIRBORNE) && i < 300; ++i) driver.tick(16);
        check(!driver.support() && driver.frame().action == 58 && driver.frame().y == -96,
              "floor after ledge loss");
        const auto before = driver.reads();
        for (int i = 0; i < 12; ++i) driver.tick(250);
        result.floorSamples += driver.reads() - before;
    };

    land();
    driver.scene(L"window-landing.png", list);
    driver.command(Command::Large);
    check(driver.frame().size == 104 && perched(dropX - 4, -360), "larger feet missed window");
    driver.command(Command::Small);
    check(driver.frame().size == 96 && perched(dropX, -360), "smaller feet missed window");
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
    check(perched(dropX, -360) && driver.frame().event == PV_EVT_CHAT_OPEN &&
          driver.frame().paused, "chat lost support or opening feedback");
    driver.tick(540);
    check(perched(dropX, -360) && !driver.frame().next_ms && driver.frame().paused,
          "chat restarted activity after opening");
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
    driver.perform(shows[4]);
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
    list = {}; // Reliably empty after minimize, cloaking or close.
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
