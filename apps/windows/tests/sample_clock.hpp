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
        const auto refresh = [&](Sample request) {
            check(request != Sample::Passive);
            if (request == Sample::Ground) {
                check(engine.now == 350 && engine.steps == 1);
                engine.f.flags = PV_FLAG_AIRBORNE | PV_FLAG_ROAM_AIR;
            } else if (request == Sample::Late) engine.f.flags = PV_FLAG_AIRBORNE;
            received.push_back(request);
        };
        auto f = watch.advance(engine, Frame{}, 350, 350, refresh);
        check(engine.steps == 2 && engine.now == 350 && f.has(PV_FLAG_ROAM_AIR) &&
              received == std::vector<Sample>{Sample::Ground});
        f = watch.advance(engine, f, 350 + dt, dt, refresh);
        check(engine.steps == 3 && engine.now == 350 + dt &&
              received.size() == (dt >= 80 ? 2u : 1u));
        if (dt > 150) {
            check(!f.has(PV_FLAG_ROAM_AIR) && received.back() == Sample::Late);
        } else {
            if (dt >= 80) check(received.back() == Sample::Air);
            const auto age = dt;
            if (age < 80) {
                f = watch.advance(engine, f, 429, 79 - age, refresh);
                check(received.size() == 1);
            }
            // The clock starts before delivery, not after the subsequent step.
            const auto count = received.size();
            watch.advance(engine, f, engine.now + 1, 1, refresh);
            check(received.size() == count + 1 && received.back() == Sample::Air);
        }
    }
}
} // namespace pv::test
