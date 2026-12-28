#pragma once

#include "scenes.hpp"

namespace pv::test {

constexpr std::int64_t dayMs = 86400000;
constexpr Time fourHours = 14400000;
constexpr unsigned reunion = PV_LIFE_REUNION_PENDING | PV_LIFE_REUNION_ACTIVE;

struct LifeEvidence {
    std::array<unsigned, 6> days{}, phases{};
    unsigned count = 0, hiddenCount = 0;
    double dx = 0;
    Time silent = 0;
    bool otherScreen = false, maximized = false, fullscreen = false, resumed = false, longName = false;
    bool foregroundResumed = false;

    void report(std::ostream& out, unsigned api) const {
        const auto list = [&](const auto& values) {
            out << '[';
            for (size_t i = 0; i < values.size(); ++i) {
                if (i) out << ',';
                out << values[i];
            }
            out << ']';
        };
        out << R"(,"life":{"api":)" << api << R"(,"bytes":)" << sizeof(PvLifeSnapshot)
            << R"(,"days":)";
        list(days);
        out << R"(,"phases":)";
        list(phases);
        out << R"(,"reunion_count":)" << count << R"(,"reunion_dx":)" << dx
            << R"(,"silent_next_ms":)" << silent << R"(,"hidden_reunion_count":)" << hiddenCount
            << R"(,"other_screen_visible":)" << otherScreen << R"(,"maximized_visible":)" << maximized
            << R"(,"current_fullscreen_hidden":)" << fullscreen << R"(,"resumed":)" << resumed
            << R"(,"foreground_resumed":)" << foregroundResumed
            << R"(,"long_name_fits":)" << longName << '}';
    }
};

// Adopt at midnight UTC (+08:00), then change the host offset. The original
// midnight must still drive every boundary, including the backward jump.
template<class Driver>
void dates(Driver& driver, LifeEvidence& evidence) {
    size_t index = 0;
    for (const int day : {1, 90, 91, 365, 366, 2}) {
        driver.dateAt(day == 1 ? 0 : (day - 1) * dayMs - 8 * 3600000);
        const auto state = driver.life();
        evidence.days[index] = state.days;
        evidence.phases[index++] = state.phase;
        check(!(state.flags & reunion), "calendar refresh replayed an absence");
    }
    check(evidence.days == std::array<unsigned, 6>{1, 90, 91, 365, 366, 366} &&
          evidence.phases == std::array<unsigned, 6>{1, 1, 2, 2, 3, 3}, "calendar growth gates");
}

template<class Driver>
void sleepAndWake(Driver& driver) {
    driver.sleep();
    driver.gap(fourHours);
    driver.wake();
}

template<class Driver>
void oneReunion(Driver& driver, LifeEvidence& evidence) {
    const auto home = driver.frame();
    const auto initial = driver.life();
    driver.sleep();
    evidence.silent = driver.frame().next_ms;
    check(!evidence.silent && !driver.delay() && (driver.life().flags & PV_LIFE_SILENT),
          "sleep timer or missing silent flag");
    driver.gap(fourHours);
    driver.wake();
    const auto awake = driver.life();
    check(awake.energy >= initial.energy && awake.mood == initial.mood &&
          (awake.flags & reunion) == PV_LIFE_REUNION_PENDING, "resume missed pending reunion");
    driver.tick(749);
    driver.wake(); // the second resume notification must not restart 750 ms
    check((driver.life().flags & reunion) == PV_LIFE_REUNION_PENDING, "reunion gate at 749 ms");
    bool playing = false;
    for (unsigned elapsed = 750; elapsed <= 3500; elapsed += 10) {
        driver.tick(elapsed == 750 ? 1 : 10);
        const auto state = driver.life();
        const auto& frame = driver.frame();
        const bool active = (state.flags & PV_LIFE_REUNION_ACTIVE) != 0;
        if (active && !playing) ++evidence.count;
        if (elapsed == 750) check(active, "missing reunion at 750 ms");
        if (elapsed == 1250) driver.wake();
        playing = active;
        evidence.dx = std::max(evidence.dx, std::abs(frame.x - home.x));
        check(frame.y == home.y && state.mood == initial.mood && !state.calm_habit &&
              !state.play_habit && !state.reward_left_ms && !(state.flags & PV_LIFE_REUNION_PENDING),
              "reunion moved, rewarded or queued another show");
    }
    check(!playing && evidence.count == 1 && evidence.dx <= 1e-6, "repeated or moving reunion");
}

template<class Driver>
void quietAndInterrupt(Driver& driver) {
    for (const auto mode : {Command::Pause, Command::Reduce, Command::Open}) {
        driver.command(mode);
        sleepAndWake(driver);
        const auto quiet = driver.life();
        check(!driver.frame().next_ms && !driver.delay() && !(quiet.flags & reunion),
              "quiet mode replayed a reunion");
        driver.tick(10000);
        check(driver.life().energy == quiet.energy && driver.life().mood == quiet.mood,
              "quiet state changed without interaction");
        driver.command(mode == Command::Pause ? Command::Resume :
                       mode == Command::Reduce ? Command::Normal : Command::Close);
        driver.tick(750);
        check(!(driver.life().flags & reunion), "deferred reunion after quiet mode");
    }
    for (const auto mode : {Command::Pause, Command::Reduce, Command::Open, Command::Pat}) {
        driver.command(Command::Sit);
        sleepAndWake(driver);
        driver.tick(750);
        check(driver.life().flags & PV_LIFE_REUNION_ACTIVE, "missing interruptible reunion");
        driver.command(mode);
        check(!(driver.life().flags & reunion), "command did not interrupt reunion");
        if (mode == Command::Pat) {
            check(driver.frame().has(PV_FLAG_PAT) && driver.life().reward_left_ms == 5000,
                  "direct pat lost to reunion");
        } else {
            driver.command(mode == Command::Pause ? Command::Resume :
                           mode == Command::Reduce ? Command::Normal : Command::Close);
        }
        driver.tick(1000);
        check(!(driver.life().flags & reunion), "interrupted reunion resumed");
    }
}

} // namespace pv::test
