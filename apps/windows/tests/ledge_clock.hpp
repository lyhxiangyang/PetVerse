#pragma once
#include "../src/ledge.hpp"
#include "../src/sprite.hpp"

namespace pv::test {

inline void ledgeClock() {
    const auto check = [](bool pass) {
        if (!pass) throw std::runtime_error("cross clock, menu ticket or geometry limit");
    };
    const JumpOffer offer{42, 95, 200, PV_LEDGE_DIR_RIGHT};
    const auto right = id(Command::JumpRight);
    check(offer.accepts(42, 95, right, 12199) && !offer.accepts(42, 95, right, 12200) &&
          !offer.accepts(42, 95, right, 199) && !offer.accepts(41, 95, right, 200) &&
          !offer.accepts(42, 96, right, 200) && !offer.accepts(42, 95, id(Command::JumpLeft), 200) &&
          !offer.accepts(42, 95, id(Command::Echo), 200));
    struct Engine {
        Frame live{};
        Time time = 0;
        unsigned steps = 0;
        std::uint64_t support() const { return 0; }
        Frame step(Time delta) {
            time += delta;
            ++steps;
            return live;
        }
    };
    for (const auto dt : {0u, 1u, 16u, 79u, 80u, 150u, 151u}) {
        for (const auto contact : {0u, 16u, 79u, 200u}) {
            Engine engine;
            engine.live.adopted = 1;
            engine.live.flags = PV_FLAG_AIRBORNE | PV_FLAG_CROSS_AIR;
            WindowWatch watch;
            watch.sampled(0);
            unsigned scans = 0;
            bool order = true;
            const auto sample = [&](Sample reason) {
                order = order && !engine.steps && !engine.time &&
                        reason == (dt > 150 ? Sample::CrossLate : Sample::Cross);
                ++scans;
            };
            watch.advance(engine, engine.live, dt, dt, sample, contact);
            check(order && engine.steps == 1 && engine.time == dt &&
                  scans == static_cast<unsigned>(dt >= 80 || (contact && dt >= contact)));
        }
    }
    Engine still;
    still.live.adopted = 1;
    WindowWatch watch;
    unsigned reads = 0;
    for (unsigned i = 0; i < 10; ++i) {
        watch.advance(still, still.live, i * 60000, 60000, [&](Sample) { ++reads; });
        check(!watch.delay(i * 60000, 0, false, false) && !reads);
    }
    const Area box{-1000, -720, 0, 0};
    WindowSnapshot many;
    for (unsigned i = 1; i <= 255; ++i) many.add(i, box, box, {96});
    check(many.count() == 255 && many.reliable());
    many.add(256, box, box, {96});
    check(!many.reliable());
    WindowSnapshot zero, invalid;
    zero.add(0, box, box, {96});
    invalid.add(1, {-5, -4, -5, -1}, box, {96});
    check(!invalid.reliable() && !zero.reliable());
}

inline void rejectDuplicateBeats() {
    constexpr int side = 16;
    PvPackInfo info{};
    info.cell = side;
    info.columns = 4;
    info.rows = 1;
    info.physical_count = 4;
    std::array<Pixel, side * side * 4> data{};
    for (int x = 1; x <= 3; ++x) {
        const Pixel p{21, 82, 92, 255};
        data[x] = data[side + x] = data[3 * side - 1 - x] = data[3 * side + x + 2] = p;
    }
    Atlas atlas;
    atlas.decode(data.data(), side * 4, info, [](unsigned) { return true; });
    checkLedgePair(atlas, 0, 3);
    for (const auto other : {0u, 1u, 2u}) {
        bool rejected = false;
        try { checkLedgePair(atlas, 0, other); }
        catch (const std::runtime_error&) { rejected = true; }
        if (!rejected) throw std::runtime_error("alias, duplicate pixels or mirror accepted as second beat");
    }
}

} // namespace pv::test
