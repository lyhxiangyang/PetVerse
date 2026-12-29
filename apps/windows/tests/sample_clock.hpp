#pragma once
#include "../src/desktop.hpp"
#include <stdexcept>
#include <vector>

namespace pv::test {
inline void sampleClock() {
    const auto check = [](bool ok) {
        if (!ok) throw std::runtime_error("wrong roam sample order or age");
    };
    struct Session {
        Frame f;
        Time now = 0;
        unsigned steps = 0;
        std::uint64_t support() const { return 0; }
        Frame step(Time dt) {
            ++steps;
            now += dt;
            return f;
        }
    };
    for (const Time dt : {0u, 16u, 79u, 80u, 150u, 151u, 200u}) {
        WindowWatch watch;
        Session engine{};
        engine.f.adopted = 1;
        engine.f.flags = PV_FLAG_SCENE_DUE;
        std::vector<Sample> received;
        bool validSamples = true;
        const auto refresh = [&](Sample request) {
            // A throwing Passive callback makes the rest of the inlined
            // passive sampling path unreachable. Check each turn on return.
            if (request == Sample::Passive) validSamples = false;
            if (request == Sample::Ground) {
                validSamples = validSamples && engine.now == 350 && engine.steps == 1;
                engine.f.flags = PV_FLAG_AIRBORNE | PV_FLAG_ROAM_AIR;
            } else if (request == Sample::Late) engine.f.flags = PV_FLAG_AIRBORNE;
            received.push_back(request);
        };
        const auto advance = [&](const Frame& before, Time now, Time delta) {
            const auto after = watch.advance(engine, before, now, delta, refresh);
            check(validSamples);
            return after;
        };
        auto f = advance(Frame{}, 350, 350);
        check(engine.steps == 2 && engine.now == 350 && f.has(PV_FLAG_ROAM_AIR) &&
              received == std::vector<Sample>{Sample::Ground});
        f = advance(f, 350 + dt, dt);
        check(engine.steps == 3 && engine.now == 350 + dt &&
              received.size() == (dt >= 80 ? 2u : 1u));
        if (dt > 150) {
            check(!f.has(PV_FLAG_ROAM_AIR) && received.back() == Sample::Late);
        } else {
            if (dt >= 80) check(received.back() == Sample::Air);
            const auto age = dt;
            if (age < 80) {
                f = advance(f, 429, 79 - age);
                check(received.size() == 1);
            }
            // The clock starts before delivery, not after the subsequent step.
            const auto count = received.size();
            advance(f, engine.now + 1, 1);
            check(received.size() == count + 1 && received.back() == Sample::Air);
        }
    }
}
} // namespace pv::test
