#pragma once

#include "scenes.hpp"
#include <iomanip>
#include <ostream>
#include <string_view>

namespace pv::test {

// 每个样本来自一次真正的显示。图板每行保留过渡前、后的动作原画，
// 只合并连续重复的同向画面。时序仍保留中间每次物理和窗沿唤醒。
struct Snapshot {
    Frame frame;
    Time wake;
    std::uint64_t support;
    std::vector<Pixel> pixels;
    unsigned scans;
};

template<class Driver>
Snapshot snapshot(const Driver& driver) {
    return {driver.frame(), driver.delay(), driver.support(), driver.sprite(),
            driver.reads()};
}

struct Timeline {
    struct Sample {
        std::string_view scene;
        std::int64_t ms;
        Snapshot shot;
        int row = 0, column = 0;
    };
    std::vector<Sample> samples;
    int height = 0, width = 0;

    void append(const char* scene, std::int64_t ms, Snapshot shot) {
        samples.push_back({scene, ms, std::move(shot)});
    }

    void layout() {
        for (const int size : {96, 104}) {
            std::bitset<transitionTiles> seen;
            for (const auto& s : samples) {
                const auto& f = s.shot.frame;
                if (f.size == size && transition(f)) seen.set(f.tile - firstTransition);
            }
            check(seen.all(), "incomplete transition timeline at one size");
        }
        // 新旧格的实际接点，包含同一格在折返前后的两个朝向。
        for (std::size_t i = 1; i < samples.size(); ++i) {
            const auto& first = samples[i];
            if (first.shot.frame.size != 96 || !transition(first.shot.frame) ||
                transition(samples[i - 1].shot.frame)) continue;
            int column = 0;
            ++height;
            for (auto j = i - 1; j < samples.size(); ++j) {
                auto& current = samples[j];
                check(current.scene == first.scene, "unfinished transition on board");
                const auto& f = current.shot.frame;
                if (j > i) {
                    const auto& previous = samples[j - 1].shot.frame;
                    if (f.tile == previous.tile && f.facing_left == previous.facing_left) continue;
                }
                current.row = height;
                current.column = ++column;
                if (j > i && !transition(f)) break;
            }
            width = std::max(width, column);
        }
        check(height && width >= 6, "missing transition board");
    }

    void write(std::ostream& out) const {
        out << "size,scene,ms,action,tile,facing_left,next_ms,wake_ms,x,y,support,row,column,"
               "physical,flags,window_reads\n"
            << std::setprecision(12);
        for (const auto& s : samples) {
            const auto& f = s.shot.frame;
            out << f.size << ',' << s.scene << ',' << s.ms << ',' << f.action << ',' << f.tile << ','
                << f.facing_left << ',' << f.next_ms << ',' << s.shot.wake << ',' << f.x << ','
                << f.y << ',' << s.shot.support << ',' << s.row << ',' << s.column << ','
                << f.physical << ',' << f.flags << ',' << s.shot.scans << '\n';
        }
        out.flush();
        check(out.good(), "transition timeline");
    }
};

// 使用同一组事件驱动隐藏窗口与静态库。坐标为负值工作区内的逻辑点，
// 两档尺寸均测试原有的趴卧、起身和转身。换边轻放使走跑分别朝右、朝左。
template<class Driver>
void transitions(Driver& driver, WindowSnapshot& list, Timeline& log, int size) {
    const auto& f = driver.frame();
    const bool left = size == 104;
    const auto record = [&](const char* scene, Time elapsed) {
        checkFrame(f);
        check(f.size == size, "transition size");
        if (transition(f)) {
            check(f.next_ms <= 42 && driver.delay() && driver.delay() <= f.next_ms,
                  "transition deadline");
        }
        log.append(scene, elapsed, snapshot(driver));
    };
    const auto advance = [&] {
        const auto wake = driver.delay();
        check(wake && (wake <= 250 || (f.event == PV_EVT_INVITE_TIMEOUT && f.tile == 95 && wake == 305)),
              "missing transition wake");
        driver.tick(wake);
        return wake;
    };

    list = {};
    driver.command(size == 96 ? Command::Small : Command::Large);
    driver.command(Command::Find);
    driver.drop(left ? -size : -1000, -400);
    check(f.action == 47 && f.has(PV_FLAG_EDGE) && f.facing_left == unsigned(left), "side contact");
    driver.tick(125);
    check(f.action == 12 && f.facing_left == unsigned(left), "transition orientation");
    // Capture loss on the floor uses the four-frame ordinary landing.
    // A deliberate gentle release gets its own two-frame animation below.
    driver.drop(-580, -size, true);
    Time now = 0;
    std::bitset<4> reset;
    do {
        record("cancel-land", now);
        check(f.action == 8 && f.event == PV_EVT_LAND && f.y == -size && f.x == -580 &&
              f.facing_left == unsigned(left), "capture loss altered the landing");
        if (f.tile < 46) reset.set(f.tile - 42);
        now += advance();
    } while (now < 350);
    record("cancel-land", now);
    check(now == 350 && reset.all() && f.action == 15 && f.tile == 95, "ordinary landing duration");
    driver.drop(-540, -size);
    now = 0;
    std::bitset<2> landing;
    do {
        record("land", now);
        check(f.action == 31 && f.event == PV_EVT_LAND_SOFT && f.y == -size && f.x == -540 && f.facing_left == unsigned(left),
              "landing pose or motion");
        if (f.tile < 46) landing.set(f.tile - 44);
        now += advance();
    } while (now < 350);
    record("land", now);
    check(now == 350 && landing.all() && f.action == 15 && f.tile == 95, "landing did not finish on time");

    // 自主趴下没有专用指令。跟随真实截止时间等到正坐开始变化，保留上一张画面。
    const auto settle = [&](const char* scene) {
        for (Time waited = 0; waited < 40000;) {
            auto previous = snapshot(driver);
            waited += advance();
            if (f.action != 16) continue;
            check(previous.frame.action == 15 && !transition(previous.frame) && f.tile == 207,
                  "missing start of settle");
            const auto at = -static_cast<std::int64_t>(previous.wake);
            log.append(scene, at, std::move(previous));
            return;
        }
        throw std::runtime_error("no autonomous loaf");
    };
    const auto still = [&](const char* scene, unsigned action, unsigned first, unsigned end) {
        Time elapsed = 0;
        const auto home = f;
        do {
            record(scene, elapsed);
            const auto index = elapsed * 24 / 1000;
            const auto tile = first == 207 || first == 211 ? first + index : first - index;
            const Time remaining = ((index + 1) * 1000 + 23) / 24 - elapsed;
            check(f.next_ms == remaining && driver.delay() == remaining,
                  "early or late static transition wake");
            check(f.tile == tile && f.action == action && f.facing_left == home.facing_left &&
                      f.x == home.x && f.y == home.y, "wrong static transition or direction");
            elapsed += advance();
        } while (elapsed < 167);
        record(scene, elapsed);
        check(elapsed == 167 && f.action == action && f.tile == end && f.facing_left == home.facing_left &&
                  f.x == home.x && f.y == home.y, "static transition did not reach its endpoint");
    };
    const auto loafFromSit = [&](const char* scene) {
        settle(scene);
        still(scene, 16, 207, 103);
    };
    loafFromSit("settle");
    check(f.facing_left == unsigned(left), "settle lost orientation");
    record("rise", 0);
    driver.command(Command::Sit);
    still("rise", 15, 210, 95);
    record("stand", 0);
    driver.command(Command::Stand);
    still("stand", 1, 211, 0);
    record("sit", 0);
    driver.command(Command::Sit);
    still("sit", 15, 214, 95);

    // 保留每次实际唤醒。走、跑必须照常移动，完成完整步态，折返前后均有原画。
    const auto trip = [&](bool run) {
        const auto scene = run ? "run" : "walk";
        const auto start = f;
        const unsigned action = run ? 18 : 3;
        const Time duration = run ? 1000 : 1250;
        const double speed = size * 5. / 6 * (run ? 2.5 : 1.);
        const double distanceToEdge = left ? start.x + 1000 : -size - start.x;
        std::bitset<10> gait;
        bool approach = false, depart = false, turnIn = false, turnOut = false;
        record(scene, 0);
        driver.command(run ? Command::Run : Command::Walk);
        check(f.action == action && transition(f), "abrupt trip start");
        Time elapsed = 0;
        for (;;) {
            record(scene, elapsed);
            const double distance = elapsed * speed / 1000;
            const auto dx = std::min(distance, 2 * distanceToEdge - distance);
            check(std::abs(f.x - start.x - (left ? -dx : dx)) < .001 && f.y == start.y,
                  "transition changed travel speed or turnaround point");
            if (elapsed >= duration) break;
            if (f.event == PV_EVT_TRAVEL_TURN) {
                check(f.action == 62 && !transition(f) && f.next_ms <= 16, "wrong turn cue");
                elapsed += advance();
                continue;
            }
            check(f.action == action && f.next_ms <= 16, "trip interrupted");
            const bool outward = f.facing_left == unsigned(left);
            if (!transition(f)) {
                if (!approach)
                    check(outward && elapsed == (run ? 32U : 42U), "late first step");
                gait.set(f.tile - starts[action - 1]);
                approach |= outward;
                depart |= !outward;
            } else if (approach) {
                turnIn |= outward;
                turnOut |= !outward;
            }
            elapsed += advance();
        }
        check(elapsed == duration && gait.count() == (run ? 8U : 10U) && approach &&
                  (!run || (turnIn && turnOut && depart)) && f.action == 15 && transition(f),
              "incomplete gait, turn or return to sit");
        while (transition(f) && elapsed < duration + 250) {
            elapsed += advance();
            record(scene, elapsed);
        }
        check(f.tile == 95 && elapsed == duration + 167, "trip did not settle");
    };
    trip(false);
    driver.drop(left ? -900 : -size - 100, -size);
    driver.tick(350);
    trip(true);

    // 从趴卧抬头，到举爪邀请再到收爪，整段不应回趴或重启问候。
    loafFromSit("loaf-before-hover");
    record("hover", 0);
    driver.enter();
    check(f.action == 16 && f.has(PV_FLAG_HOVER_PENDING) && driver.delay() <= 200, "early hover");
    now = 0;
    std::bitset<8> greeting;
    bool invited = false, raised = false;
    do {
        record("hover", now);
        check(f.action == (now < 200 ? 16U : now < 1200 ? 17U : 20U),
              "hover timing before offering paw");
        if (now == 200) check(transition(f) && f.has(PV_FLAG_HOVER_GREETING), "hover skipped rise");
        if (f.action == 17 && !transition(f)) {
            if (greeting.none()) check(now == 284 && f.tile == 111, "late hover response");
            greeting.set(f.tile - 111);
        }
        if (now == 1200 && f.tile == 135) invited = true;
        if (now == 1617 && f.tile == 140) raised = true;
        now += advance();
    } while (now < 4917);
    record("hover", now);
    check(now == 4917 && f.action == 64 && f.event == PV_EVT_INVITE_TIMEOUT && greeting.all() && invited && raised,
          "incomplete hover, invitation or timeout");
    while (now < 5367) {
        now += advance();
        record("hover", now);
    }
    check(now == 5367 && f.action == 15 && f.tile == 95, "timeout did not return to sit");
    driver.leave();

    // 趴着时点选洗脸和伸懒腰。起身可选用不同中间格，但不能吃掉
    // 首张原画、延后其余 125 毫秒节拍或回到趴卧。
    for (const auto& show : {shows[1], shows[2]}) {
        driver.command(Command::Find);
        driver.drop(-540, -size);
        driver.tick(350);
        const bool wash = show.index == 1;
        loafFromSit(wash ? "loaf-before-wash" : "loaf-before-yawn");
        const auto scene = wash ? "wash" : "yawn";
        const auto action = show.action;
        const auto home = f;
        record(scene, 0);
        driver.perform(show);
        now = 0;
        unsigned originals = 0;
        do {
            record(scene, now);
            check(f.action == action && f.x == home.x && f.y == home.y,
                  "manual performance from loaf lost position or action");
            if (now < 84) {
                check(transition(f), "manual performance skipped rise");
            } else {
                check(now == (originals ? originals * 125 : 84) &&
                          f.tile == starts[action - 1] + originals, "manual rise displaced a show frame");
                ++originals;
            }
            now += advance();
        } while (now < 1500);
        record(scene, now);
        check(now == 1500 && originals == 12 && f.tile == 95 && f.x == home.x && f.y == home.y,
              "manual performance did not finish seated on time");
    }

    // 窗沿检测在过渡中到期时，必须当次中断并下落。
    list.add(ledgeId, ledge, work, scale);
    driver.drop(-540, -360 - size + 6);
    driver.tick(600);
    driver.tick(170);
    check(driver.support() == ledgeId && f.action == 15, "transition ledge setup");
    record("ledge", 0);
    driver.command(Command::Stand);
    record("ledge", 0);
    check(transition(f) && driver.delay() == 30, "transition delayed ledge watch");
    list = {};
    const auto y = f.y;
    now = advance();
    record("ledge", now);
    check(f.has(PV_FLAG_AIRBORNE) && !driver.support() && !transition(f) && f.y == y,
          "lost ledge retained a transition");

    driver.command(Command::Find);
    driver.command(Command::Stand);
    driver.tick(42);
    const auto interrupted = f.tile;
    check(transition(f), "early transition cutoff");
    driver.command(Command::Sit);
    check(f.tile == interrupted && f.action == 15, "interruption restarted a full turn");
    original(driver, 15);
    for (const auto mode : {Command::Pause, Command::Reduce}) {
        driver.command(Command::Stand);
        check(transition(f), "missing transition before quiet mode");
        driver.command(mode);
        check(!driver.delay() && !f.next_ms && !transition(f), "quiet clock kept transition alive");
        driver.command(Command::Sit);
        check(f.tile == 95 && !driver.delay(), "quiet sit transition");
        if (mode == Command::Reduce) {
            driver.drop(-540, -size);
            check(f.tile == 46 && f.action == 31, "reduced landing pose");
            driver.tick(350);
            check(f.tile == 95 && !driver.delay(), "reduced landing timer");
            driver.drop(-580, -size, true);
            check(f.tile == 46 && f.action == 8, "reduced reset pose");
            driver.tick(350);
            check(f.tile == 95 && !driver.delay(), "reduced reset timer");
        }
        driver.tick(46000);
        check(!driver.delay() && f.tile == 95, "idle wake in quiet mode");
        driver.command(mode == Command::Pause ? Command::Resume : Command::Normal);
    }
}

} // namespace pv::test
