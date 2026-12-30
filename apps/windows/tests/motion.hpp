#pragma once

#include "transitions.hpp"

namespace pv::test {

// A fixed cadence counts real starts, independent of clip length or fps.
// Compare the complete 20-minute stream from two copies of the same fixture.
struct Autonomy {
    unsigned shows = 0;
    std::vector<std::array<unsigned, 7>> samples;
};

template<class Driver>
Autonomy autonomy(Driver& driver) {
    Autonomy result;
    driver.command(Command::Find);
    driver.drop(-450, -static_cast<int>(driver.frame().size));
    driver.tick(350);
    const auto home = driver.frame();
    check(home.has(PV_FLAG_IDLE) && home.x == -450, "manual placement");
    std::vector<unsigned> choices;
    std::set<unsigned> seen;
    Time previous = 0;
    unsigned playTurn = 0;
    constexpr unsigned playActions[]{10, 19, 24, 25};
    unsigned last = home.action;
    bool travelled = false;
    for (Time elapsed = 125; elapsed <= 1200000; elapsed += 125) {
        driver.tick(125);
        const auto& f = driver.frame();
        check(f.next_ms && f.mood == home.mood && f.y == home.y, "autonomy clock or reward");
        const auto life = driver.life();
        check(life.days == 1 && life.mood == f.mood && !life.calm_habit && !life.play_habit &&
              !life.reward_left_ms && life.quiet_left_ms == (elapsed < 300000 ? 300000 - elapsed : 0),
              "autonomy reward or placement protection");
        result.samples.push_back({f.action, f.tile, f.facing_left, f.next_ms, life.mind, life.energy,
                                  static_cast<unsigned>((f.x + 1000) * 1000)});
        const bool travel = f.action == 3 || f.action == 18 || f.event == PV_EVT_TRAVEL_TURN;
        if (elapsed < 300000) check(!travel && f.x == home.x, "walked before five minutes");
        travelled |= travel;
        if (last == f.action) continue;
        last = f.action;
        if (travel || f.has(PV_FLAG_IDLE)) continue;
        check(choices.empty() ? elapsed > 0 : elapsed - previous >= 14000, "unexpected autonomy interval");
        previous = elapsed;
        seen.insert(last);
        // v4 discounts the last two intents and forbids a third equal
        // choice. Four play variants share one weight and a persisted turn.
        const bool play = std::find(std::begin(playActions), std::end(playActions), last)
                          != std::end(playActions);
        if (play) {
            // Fixture seed -42, unsigned modulo 4, plus intent index 1.
            check(last == playActions[(3 + playTurn) % 4], "play rotation skipped a variant");
            ++playTurn;
        }
        const auto intent = play ? 10u : last;
        if (choices.size() > 1)
            check(intent != choices.back() || intent != choices[choices.size() - 2],
                  "three consecutive shows of one intent");
        choices.push_back(intent);
    }
    check(seen == std::set<unsigned>{9, 10, 11, 19, 22, 23, 24, 25, 26} &&
          choices.size() >= 15 && travelled, "autonomous action coverage or post-placement movement");
    result.shows = static_cast<unsigned>(choices.size());
    return result;
}

struct Glides {
    std::array<double, 4> tail{}, quarter{};
};

// A long fall must continue to move all the way to contact. Use the same
// 150% input geometry as the ground flicks, with ample space on both sides.
template<class Driver>
Glides glides(Driver& driver) {
    Glides result;
    unsigned index = 0;
    driver.area({0, 0, 4500, 1080});
    for (const int size : {96, 104}) {
        driver.command(size == 96 ? Command::Small : Command::Large);
        const auto launch = [&](int sign) {
            driver.command(Command::Find);
            driver.command(Command::Sit);
            driver.toss(1200, 250, sign * 72, -72, 75);
            check(driver.frame().x == 1200 && driver.frame().y == 250 &&
                  driver.frame().has(PV_FLAG_AIRBORNE), "wide launch");
        };
        const auto duration = size == 96 ? 3011U : 2760U;
        for (int sign : {1, -1}) {
            launch(sign);
            std::vector<double> distances{0};
            for (unsigned t = 1; t <= duration; ++t) {
                driver.tick(1);
                const auto& f = driver.frame();
                const auto dx = (f.x - 1200) * sign;
                check(dx > distances.back() && f.has(PV_FLAG_AIRBORNE) == (t < duration),
                      "glide stopped, reversed or landed off schedule");
                distances.push_back(dx);
            }
            const auto total = distances.back();
            check(driver.frame().action == 58 && driver.frame().y == 720 - size &&
                  std::abs(total - (size == 96 ? 508.83118 : 517.13325)) < .001, "wrong glide endpoint");
            result.tail[index] = total - distances[duration - 400];
            result.quarter[index] = (total - distances[3 * duration / 4]) / total;
            check(std::abs(result.tail[index] - (size == 96 ? 35.72 : 38.63)) < .01 &&
                  result.quarter[index] >= .12 && result.quarter[index] <= .26, "missing glide tail");
            ++index;
            launch(sign);
            for (unsigned t = 0; t < duration;) {
                const auto dt = std::min(167U, duration - t);
                driver.tick(dt);
                t += dt;
                check(std::abs((driver.frame().x - 1200) * sign - distances[t]) < 1e-6,
                      "frame rate changed glide");
            }
        }
        launch(0);
        for (int n = 0; n < 300 && driver.frame().has(PV_FLAG_AIRBORNE); ++n) {
            driver.tick(17);
            check(driver.frame().x == 1200, "pure vertical throw drifted");
        }
        check(driver.frame().action == 58, "vertical throw did not land");
    }
    driver.area(work);
    driver.command(Command::Small);
    driver.command(Command::Find);
    return result;
}

inline void writeReport(std::ostream& out, unsigned checked, const std::set<unsigned>& seen,
                        const Glides& glides, Time gate, Time delay) {
    out << std::setprecision(10)
        << R"("tiles":)" << checked << R"(,"physical_tiles":)" << physicalTiles
        << R"(,"transition_tiles":)" << transitionTiles << R"(,"transition_seen":[)";
    for (const auto tile : seen) {
        if (tile != *seen.begin()) out << ',';
        out << tile;
    }
    out << R"(],"pointer_delay_ms":)" << delay << R"(,"hover_gate_ms":)" << gate;
    const auto values = [&](const auto& points) {
        out << '[';
        for (size_t i = 0; i < points.size(); ++i) {
            if (i) out << ',';
            out << points[i];
        }
        out << ']';
    };
    out << R"(,"glide_tail_pt":)";
    values(glides.tail);
    out << R"(,"glide_last_quarter":)";
    values(glides.quarter);
}

// ABI 2 has no global pointer channel. With no body entry, no additional
// deadline may be introduced beyond the real animation/support schedule.
template<class Driver>
Time localInputOnly(Driver& driver) {
    // Let the 125 ms placement cue finish before checking a stationary
    // edge visit. No pointer message is synthesized during this interval.
    if (driver.frame().event == PV_EVT_PLACE_SIDE) driver.tick(125);
    const auto start = driver.frame();
    Time maximum = 0;
    for (int i = 0; i < 24; ++i) {
        driver.tick(16);
        const auto f = driver.frame();
        check(f.x == start.x && f.y == start.y && f.clip == start.clip &&
              !f.has(PV_FLAG_HOVER_PENDING | PV_FLAG_HOVER_GREETING), "unsolicited hover");
        if (!driver.support() && driver.delay() != f.next_ms)
            maximum = std::max(maximum, driver.delay());
    }
    check(!maximum, "unexpected pointer deadline");
    return maximum;
}
} // namespace pv::test
