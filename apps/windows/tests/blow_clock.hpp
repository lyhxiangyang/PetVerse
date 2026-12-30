#pragma once
#include "../src/blow_input.hpp"

namespace pv::test {

inline void blowClock() {
    const auto expect = [](bool ok, const char* why) { if (!ok) throw std::runtime_error(why); };
    for (const Time base : {0u, 32u, 0x7ffffff0u, 0xfffffff0u}) {
        WindFilter wheel;
        wheel.begin(base);
        expect(!wheel.allow(true, 120, std::nullopt, base), "unknown wheel time");
        expect(!wheel.allow(true, -120, base, base), "same-tick wheel");
        expect(!wheel.allow(true, 120, base - 1, base + 1), "old wheel");
        expect(!wheel.allow(true, 120, base + 3, base + 2), "future wheel");
        expect(!wheel.allow(true, 120, base + 351, base + 352), "delayed early wheel");
        expect(!wheel.allow(true, 120, base + 701, base + 701), "quiet interval not extended");
        expect(wheel.allow(true, -240, base + 1051, base + 1051), "350ms boundary");
        expect(!wheel.allow(false, 120, base + 1060, base + 1060), "not in WAIT_WIND");
        wheel.begin(base + 1061);
        expect(!wheel.allow(true, 120, base + 1093, base + 1093), "inertia across rounds");
        expect(wheel.allow(true, 360, base + 1443, base + 1443), "discrete wind");
        for (int delta : {0,1,-15,119,-121,241}) {
            WindFilter fresh;
            fresh.begin(base);
            expect(!fresh.allow(true, delta, base + 32, base + 32) &&
                   !fresh.allow(true, 120, base + 64, base + 64), "partial wheel momentum");
        }
        WindFilter normal;
        normal.begin(base);
        expect(normal.allow(true, -120, base + 32, base + 32), "first fresh wheel");
        expect(localTime(base, base, base) && !localTime(base - 1, base, base) &&
               localTime(base + 1, base, base + 2) && !localTime(base + 3, base, base + 2) &&
               !localTime(base + 0x80000000u, base, base + 0x80000000u), "wrapped input clock");
    }
    PvBubbleState waiting{};
    waiting.token = 42;
    waiting.round = 2;
    waiting.flags = PV_BUBBLE_CAN_WIND;
    waiting.phase = PV_BUBBLE_WAIT_WIND;
    const BlowStamp stamp{3,42,2,PV_BUBBLE_WAIT_WIND,7};
    expect(stamp.matches(stamp) && stamp.accepts(PV_BUBBLE_WIND, waiting) &&
           stamp.accepts(PV_BUBBLE_RESET, waiting) && !stamp.accepts(PV_BUBBLE_CLOSE, waiting) &&
           !stamp.accepts(PV_BUBBLE_RELEASE, waiting), "phase authority");
    auto stale = stamp;
    --stale.epoch;
    expect(!stamp.owns(stale), "another identity");
    stale = stamp;
    --stale.token;
    expect(!stamp.owns(stale) && !stale.accepts(PV_BUBBLE_WIND, waiting), "another panel");
    stale = stamp;
    --stale.round;
    expect(stamp.owns(stale) && !stamp.matches(stale) && !stale.accepts(PV_BUBBLE_WIND, waiting),
           "another round retained command");
    stale = stamp;
    --stale.sequence;
    expect(!stamp.matches(stale), "duplicate activation");
    stale = stamp;
    stale.phase = PV_BUBBLE_IDLE;
    expect(!stamp.matches(stale) && !stale.accepts(PV_BUBBLE_WIND, waiting), "stale phase");
    BlowPress press{BlowSource::Space, BlowKey::Blow, stamp, 0};
    expect(!press.mayStart(BlowSource::Space, BlowKey::Blow, waiting), "wind wait unlocked key");
    auto retry = waiting;
    retry.phase = PV_BUBBLE_IDLE;
    retry.flags = PV_BUBBLE_HOLD_EXPIRED | PV_BUBBLE_CAN_BLOW;
    expect(press.mayStart(BlowSource::Space, BlowKey::Blow, retry) &&
           !press.mayStart(BlowSource::Space, BlowKey::Wind, retry) &&
           !press.mayStart(BlowSource::Enter, BlowKey::Blow, retry) &&
           !press.mayStart(BlowSource::Pointer, BlowKey::Blow, retry), "lost key release recovery");
    press.source = BlowSource::Pointer;
    expect(!press.mayStart(BlowSource::Pointer, BlowKey::Blow, retry), "capture without release");
    const Area work{-1850,-925,-23,-11};
    for (unsigned dpi : {96u, 120u, 144u, 192u}) for (int size : {96,104}) {
        const Scale scale{dpi};
        const int side = scale.pixels(size), h = scale.pixels(204), gap = scale.pixels(8);
        for (int x : {work.left,-1000,work.right-side}) for (int y : {work.top,-512,work.bottom-side}) {
            const auto layout = BlowLayout::place(work, scale, {x,y}, side);
            expect(layout && layout->width == 304, "unavailable expanded panel");
            const auto p = layout->origin;
            const int w = scale.pixels(layout->width);
            expect(p.x >= work.left && p.x + w <= work.right && p.y >= work.top && p.y + h <= work.bottom &&
                   (p.x+w+gap <= x || x+side+gap <= p.x || p.y+h+gap <= y || y+side+gap <= p.y),
                   "panel overflow or overlap");
        }
        const int w = scale.pixels(248);
        const auto compact = BlowLayout::place({0,0,w,h+side+gap}, scale, {0,0}, side);
        expect(compact && compact->width == 248 && compact->origin.y == side+gap &&
               !BlowLayout::place({0,0,w-1,h+side+gap}, scale, {0,0}, side) &&
               !BlowLayout::place({0,0,w,h+side+gap-1}, scale, {0,0}, side), "tight panel fit");
    }
}

} // namespace pv::test
