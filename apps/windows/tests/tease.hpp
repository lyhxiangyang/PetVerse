#pragma once

#include "transitions.hpp"
#include <set>

namespace pv::test {

struct Tease {
    double farDx = 0, runDx = 0;
    unsigned floor = 0, ledge = 0;
};

inline void writePlayReport(std::ostream& out, unsigned checked, const std::set<unsigned>& seen,
                            const Tease& play) {
    out << R"("tiles":)" << checked << R"(,"physical_tiles":)" << physicalTiles
        << R"(,"transition_tiles":)" << transitionTiles << R"(,"transition_seen":[)";
    for (const auto tile : seen) {
        if (tile != actionTiles) out << ',';
        out << tile;
    }
    out << R"(],"tease_far_dx_pt":)" << play.farDx << R"(,"tease_run_dx_pt":)" << play.runDx
        << R"(,"tease_miss_floor":)" << play.floor << R"(,"tease_miss_ledge":)" << play.ledge;
}

// 每组使用新的内存会话。绝对诱饵坐标从起始帧算一次，后续运动不能
// 拖着诱饵走。104 点在 150% 下连同窗角的 1/3 点偏移一起换算。
template<class Driver>
Tease tease(Driver& driver, WindowSnapshot& list, Timeline& log) {
    Tease result;
    const auto& f = driver.frame();
    for (const int size : {96, 104}) {
        const Scale dpi{size == 96 ? 96U : 144U};
        const Area screen{0, 0, dpi.pixels(1000), dpi.pixels(720)};
        const double k = size / 96., foot = size * 250. / 256;
        PvFrame home{};
        const auto window = [&](unsigned id, double l, double t, double r, double b) {
            list.add(id, {dpi.pixels(l), dpi.pixels(t), dpi.pixels(r), dpi.pixels(b)}, screen, dpi);
        };
        const auto place = [&](bool perched = false, int x = 400) {
            driver.reset(screen, dpi);
            driver.command(size == 96 ? Command::Small : Command::Large);
            driver.drop(x, perched ? static_cast<int>(std::lround(302 - foot)) : 720 - size);
            driver.tick(350);
            home = f;
            check(f.size == size && f.action == 15 && std::abs(f.x - x) < .01 &&
                      f.y == (perched ? 300 - foot : 720 - size) &&
                      driver.support() == (perched ? 81U : 0U) && driver.pointerWake() == 180,
                  "play fixture did not settle");
        };
        const auto point = [&](double dx, double dy) {
            return Point{dpi.pixels(home.x + size / 2 + dx * k),
                         dpi.pixels(home.y + size / 2 + dy * k)};
        };
        const auto aim = [&](double dx, double dy) { sampleAt(driver, point(dx, dy)); };
        const auto record = [&](const char* name, int ms) {
            checkFrame(f);
            check(f.x >= 0 && f.x + size <= 1000 && f.y >= 0 && f.y + size <= 720 &&
                      f.mood == home.mood && driver.delay() && driver.delay() <= f.next_ms,
                  "play escaped bounds, scored or missed a deadline");
            log.append(name, ms, snapshot(driver));
        };
        const auto advance = [&](int ms) {
            check(driver.delay() && driver.delay() <= 250, "lost play clock");
            const auto dt = std::min(static_cast<int>(driver.delay()), ms);
            driver.tick(static_cast<Time>(dt));
            return dt;
        };
        list = {};
        for (const bool close : {false, true}) {
            place();
            const auto name = close ? "watch-near" : "stalk";
            aim(close ? -120 : 256, close ? 8 : -12);
            check(driver.pointerWake() == 60, "slow first nearby observation");
            record(name, -60);
            aim(close ? -108 : 256, close ? 8 : -36);
            std::bitset<4> seen;
            for (int t = 0; t < 720; t += advance(720 - t)) {
                record(name, t);
                check(f.action == 15 && f.x == home.x && f.y == home.y, "one stroke moved the pet");
                if (t < 167) {
                    const auto index = static_cast<unsigned>(t * 24 / 1000);
                    check(f.tile == 231 + index && f.facing_left == unsigned(close), "stalk sequence");
                    seen.set(index);
                }
            }
            check(seen.all() && !transition(f.tile) && driver.pointerWake() == 180,
                  "stalk did not relax after the pointer stopped");
        }

        // 跑、拨、扑都按主时钟逐次推进。留住外部静止的指针，
        // 观察途中必须继续采样，停下来后不能被自身位移再次触发。
        for (const unsigned action : {2U, 18U, 20U}) {
            place();
            const bool leap = action == 20, run = action == 18;
            const auto name = leap ? "tease-far" : run ? "tease-run" : "tease-swat";
            if (leap) for (const int y : {-12, -36, -60}) aim(256, y);
            else if (run) for (const int x : {152, 168, 152}) aim(x, 8);
            else for (const int x : {120, 108, 96}) aim(x, 8);
            const auto reads = driver.reads(), samples = driver.samples();
            const int end = leap ? 667 : run ? 334 : 400;
            std::bitset<16> tiles;
            double x = home.x;
            for (int t = 0; t < 1200;) {
                record(name, t);
                check(f.x >= x && f.y <= home.y && (leap || f.y == home.y), "incorrect play direction");
                if (t < end) {
                    check(f.action == action && !f.facing_left && driver.pointerWake(), "lost play input");
                    tiles.set(f.tile - starts[action - 1]);
                    if (leap && t <= 125) check(f.x == home.x && f.y == home.y, "moving wind-up");
                    if (leap && t == 375) check(f.y < home.y - 40 * k, "flat leap");
                } else {
                    check(f.action == 15 && f.y == home.y && (t == end || f.x == x),
                          "stationary lure restarted play");
                }
                if (t == (leap ? 667 : 400)) {
                    const double dx = std::abs(f.x - home.x);
                    check(leap ? dx >= 128 * k : run ? dx >= 48 * k : dx == 0, "short play travel");
                    if (size == 96 && leap) result.farDx = dx;
                    if (size == 96 && run) result.runDx = dx;
                }
                if (t == end) check(driver.samples() >= samples + (leap ? 8U : 4U), "starved play samples");
                x = f.x;
                t += advance((t < end ? end : t < 400 ? 400 : 1200) - t);
            }
            check(tiles.count() == starts[action] - starts[action - 1] && driver.reads() == reads,
                  "incomplete ground action or unnecessary window scan");
        }

        // 外圈横穿、急扫、远处和跨屏都不得确认先前的候选。
        place();
        for (const int x : {304, 286, 268, 250, -144, 140, -148, 355, 800}) {
            aim(x, -20);
            check(f.action == 15 && f.x == home.x && f.y == home.y, "passing pointer triggered play");
        }
        check(driver.pointerWake() == 180, "cross-display sample did not reset the clock");

        // 还在蓄力时离屏，不能带着上一点继续跃起。
        place();
        for (const int y : {-12, -36, -60}) aim(256, y);
        check(f.action == 20 && f.tile == 135, "missing wind-up before cancellation");
        sampleAt(driver, {-1, 300});
        check(f.action == 15 && driver.pointerWake() == 180, "lost cursor kept a pending leap");
        driver.tick(740);
        check(f.x == home.x && f.y == home.y && f.mood == home.mood, "cancelled leap moved or scored");

        place();
        for (const int x : {152, 168, 152}) aim(x, 8);
        check(f.action == 18, "missing run before cancellation");
        sampleAt(driver, {-1, 300});
        const auto stoppedX = f.x;
        check(f.action == 15 && stoppedX > home.x && stoppedX < home.x + 30 * k,
              "lost cursor did not stop a run in progress");
        driver.tick(500);
        check(f.x == stoppedX && f.mood == home.mood, "cancelled run moved or scored");

        // 近处反复低晃，第三次才短扑。每一轮都从新落点算绝对目标，
        // 动作中照常按时采样，不在落下时重启观察时钟。
        for (const int distance : {-110, -96, 96, 110}) {
            place();
            for (const unsigned action : {2U, 2U, 20U, 2U, 2U}) {
                home = f;
                for (int i = 0; i < 10 && f.action == 15; ++i)
                    aim(distance, i == 0 ? 14 : i % 2 ? 22 : 10);
                check(f.action == action, "wrong order of repeated low swats and short hop");
                const int end = action == 2 ? 400 : 667;
                for (int t = 0; t < end; t += advance(end - t))
                    check(f.action == action && f.mood == home.mood, "interrupted or rewarded low play");
                const double dx = action == 2 ? 0 : std::copysign(14.4 * k, distance);
                check(f.action == 15 && f.y == home.y && std::abs(f.x - home.x - dx) < .01,
                      "low hop turned into a regular chase");
            }
        }

        // 常用的 1.50、1.55 身位上挑与原 1.9 身位分界两侧。固定指针
        // 与新落点应相隔约 0.78 身位，避免跨过分界时突然多跳一段。
        double previousDx = 0;
        for (const int distance : {120, 124, 150, 152, 154}) {
            place();
            for (const int y : {-12, -36, -58}) aim(distance, y);
            const auto name = distance == 120 ? "near-150" : "near-155";
            check(f.action == 20 && f.tile == 135, "near lift did not trigger a normal chase");
            for (int t = 0; t < 667; t += advance(667 - t)) {
                if (distance <= 124) record(name, t);
                check(f.action == 20 && f.y >= 0 && f.y <= home.y, "near lift left the play surface");
                if (t == 375) check(home.y - f.y > 36 * k && home.y - f.y <= 132 * k, "near lift height");
            }
            if (distance <= 124) record(name, 667);
            const auto dx = f.x - home.x;
            check(f.action == 15 && f.y == home.y && dx > previousDx &&
                      std::abs(dx - (distance - .78 * 80) * k) < .7, "near lift reach discontinuity");
            previousDx = dx;
        }

        // 腾空时换侧，下一拍迟到 30 ms。第三个新点应在坐稳后 83 ms
        // 触发回扑，若飞行中重置了观察时限，这里就只会看到两点。
        place();
        for (const int y : {-12, -36, -60}) aim(256, y);
        for (int t = 0; t < 540; t += advance(540 - t)) record("air-turn", t);
        check(driver.pointerWake() == 60, "lost airborne observation phase");
        aim(-62, -12);
        record("air-turn", 600);
        check(f.action == 20 && f.y < home.y, "first reverse sample was not airborne");
        const auto right = f.x;
        driver.target(point(-62, -36));
        driver.tick(90);
        record("air-turn", 690);
        check(f.action == 15 && driver.pointerWake() == 60, "missed landing observation");
        aim(-62, -60);
        record("air-turn", 750);
        check(f.action == 20 && f.tile == 135 && f.facing_left, "missed airborne change of direction");
        for (int t = 0; t < 667; t += advance(667 - t)) record("air-return", t);
        record("air-return", 667);
        check(f.action == 15 && f.x < right - 128 * k && f.y == home.y, "did not chase back");

        // 模拟窗口消息积压。每 100 ms 只有一个新点，持续横摆先低后高。
        // 按屏幕绝对曲线移动，末点不动时必须停下，不可把漏掉的点补发。
        place();
        unsigned runs = 0, leaps = 0, turns = 0;
        std::optional<unsigned> facing;
        for (int t = 100; t <= 18000; t += 100) {
            const double phase = 6.283185307179586 * t / 4800;
            driver.target(point(224 * std::sin(phase), t < 9000 ? 2 : -64 + 25.6 * std::sin(4 * phase)));
            const auto previous = f;
            const auto count = driver.samples();
            driver.tick(100);
            check(driver.samples() <= count + 1 && f.mood == home.mood &&
                      f.x >= 0 && f.x + size <= 1000, "late tick replayed or rewarded a sample");
            if ((f.action == 18 || f.action == 20) &&
                (previous.action != f.action || previous.facing_left != f.facing_left)) {
                if (f.action == 18) ++runs;
                else ++leaps;
                if (facing && *facing != f.facing_left) ++turns;
                facing = f.facing_left;
            }
        }
        check(runs >= 2 && leaps >= 2 && turns >= 3, "low frame rate lost the continuous chase");
        for (int i = 0; i < 10; ++i) driver.tick(100);
        const auto stopped = f;
        for (int i = 0; i < 10; ++i) {
            driver.tick(100);
            check(f.x == stopped.x && f.y == home.y && f.action != 18 && f.action != 20 &&
                      f.action != 2 && f.mood == home.mood, "restarted after the last sample");
        }

        for (const int sign : {-1, 1}) {
            place(false, sign < 0 ? 80 : 1000 - size - 80);
            for (const int y : {-12, -36, -58}) aim(sign * 120, y);
            check(f.action == 20, "no chase near screen edge");
            for (int t = 0; t < 667; t += advance(667 - t)) {
                check(f.x >= 0 && f.x + size <= 1000 && f.y >= 0 && f.y + size <= 720,
                      "left the screen during chase");
            }
            check(f.action == 15 && f.x >= 0 && f.x + size <= 1000 && f.y == home.y &&
                      (f.x - home.x) * sign > 20, "screen edge landing");
            const auto center = 400 + size / 2;
            const auto edge = center + sign * size * 5. / 12;
            const auto outward = [&](bool down) {
                for (const int y : {12, 36, 60}) aim(sign * 256, down ? y + 24 : -y);
            };
            // 同一落脚宽度若来自更靠前的遮挡窗，不能把遮挡边误认为出口。
            list = {};
            window(80, sign > 0 ? edge : 20, 140, sign > 0 ? 980 : edge, 400);
            window(81, 120, 300, 900, 480);
            place(true);
            outward(false);
            check(f.action == 2 && driver.support() == 81, "jump through an occluding window");
            driver.tick(400);
            check(f.x == home.x && f.y == home.y && driver.support() == 81, "left the blocked ledge");

            const auto corner = [&] {
                window(81, sign > 0 ? 120 : edge, 300, sign > 0 ? edge : 840, 480);
            };
            // 消息积压跨过下一次接触时刻。若未在推进前刷新，便会穿过
            // 刚刚移入的同高或更高窗沿。落稳后仍须随 83 号窗平移。
            list = {};
            corner();
            place(true);
            outward(false);
            driver.tick(375);
            check(!driver.support() && f.action == 20, "expected a detached airborne chase");
            const int top = sign > 0 ? 230 : 300;
            list = {};
            window(83, 36, top, 964, 680);
            corner();
            driver.tick(260);
            check(driver.support() == 83 && f.action == 8 && f.y == top - foot,
                  "late tick crossed an incoming window");
            const double contact = f.x;
            list = {};
            window(83, 56, top + 18, 984, 698);
            driver.tick(400);
            check(driver.support() == 83 && f.action == 15 && std::abs(f.x - contact - 20) < .01 &&
                      f.y == top + 18 - foot, "lost the moving landing window");

            for (const bool lower : {false, true}) {
                list = {};
                corner();
                const auto catchWindow = [&] { window(82, 36, 540, 964, 680); };
                if (lower && sign > 0) catchWindow();
                place(true);
                outward(lower);
                const auto name = lower ? (sign > 0 ? "ledge-right" : "ledge-left") :
                                          (sign > 0 ? "floor-right" : "floor-left");
                const auto reads = driver.reads(), samples = driver.samples();
                const auto landing = lower ? 540 - foot : 720 - size;
                const auto support = lower ? 82U : 0U;
                std::bitset<4> miss;
                bool descending = false, glided = false, landed = false;
                int t = 0;
                for (; t < 4000; t += advance(4000 - t)) {
                    record(name, t);
                    check(f.y <= landing && f.tile != 150, "passed the landing or sat in mid-air");
                    if (t < 542) {
                        check(f.action == 20 && f.facing_left == unsigned(sign < 0) &&
                                  driver.support() == (t < 125 ? 81U : 0U), "outward chase did not detach");
                        if (t >= 334) {
                            check(f.tile == (t < 404 ? 143U : t < 473 ? 144U : 145U),
                                  "withdrew paws before missing the window");
                        }
                        if (t >= 375 && !descending) {
                            descending = true;
                            check(driver.reads() >= reads + 3 && driver.samples() >= samples + 5,
                                  "no window or pointer samples on the arc");
                            if (lower && sign < 0) catchWindow(); // 起跳后才出现的下层窗
                        }
                    } else if (t < 709) {
                        const auto index = static_cast<unsigned>((t - 542) * 24 / 1000);
                        check(!driver.support() && f.action == 6 && f.tile == 235 + index &&
                                  !driver.pointerWake(), "miss transition interrupted");
                        miss.set(index);
                    } else if (f.action == 7) {
                        check(!driver.support() && !landed, "glide kept the old support");
                        glided = true;
                    } else {
                        check(glided && driver.support() == support && f.y == landing &&
                                  (f.x - home.x) * sign > 128 * k, "missed lower window or floor");
                        if (f.action == 15) break;
                        check(f.action == 8, "landing skipped directly to rest");
                        landed = true;
                    }
                }
                check(t < 4000 && descending && miss.all() && landed && f.action == 15 &&
                          driver.reads() >= reads + 12, "incomplete miss flight");
                if (lower) ++result.ledge;
                else ++result.floor;
            }
            list = {};
        }
    }
    return result;
}

} // namespace pv::test
