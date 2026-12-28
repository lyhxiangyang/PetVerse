#include "pet_core.h"
#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifdef __cplusplus
#define CHECK_LAYOUT static_assert
#else
#define CHECK_LAYOUT _Static_assert
#endif
CHECK_LAYOUT(sizeof(PvFrame) == 56, "PvFrame ABI v1");
CHECK_LAYOUT(offsetof(PvFrame, action) == 24, "action offset");
CHECK_LAYOUT(offsetof(PvFrame, reduced) == 52, "reduced offset");
CHECK_LAYOUT(sizeof(PvWindow) == 40, "PvWindow layout");
CHECK_LAYOUT(offsetof(PvWindow, left) == 8, "window ID width");
CHECK_LAYOUT(offsetof(PvWindow, bottom) == 32, "bottom offset");

CHECK_LAYOUT(sizeof(PvFrameEx) == 72, "extended frame");
CHECK_LAYOUT(offsetof(PvFrameEx, base) == 0, "v1 frame prefix");
CHECK_LAYOUT(offsetof(PvFrameEx, physical) == 56, "physical tile");
CHECK_LAYOUT(offsetof(PvFrameEx, clip) == 60, "clip key");
CHECK_LAYOUT(offsetof(PvFrameEx, flags) == 64, "semantic flags");
CHECK_LAYOUT(offsetof(PvFrameEx, zone_set) == 68, "zone set");
CHECK_LAYOUT(sizeof(PvPackInfo) == 104, "pack info");
CHECK_LAYOUT(offsetof(PvPackInfo, baseline) == 16, "baseline");
CHECK_LAYOUT(offsetof(PvPackInfo, atlas_sha256) == 40, "atlas");
CHECK_LAYOUT(offsetof(PvPackInfo, portrait_sha256) == 72, "portrait");

CHECK_LAYOUT(sizeof(PvLifeSnapshot) == 48, "life snapshot v1");
CHECK_LAYOUT(offsetof(PvLifeSnapshot, activity) == 8, "activity");
CHECK_LAYOUT(offsetof(PvLifeSnapshot, mood) == 16, "mood");
CHECK_LAYOUT(offsetof(PvLifeSnapshot, play_habit) == 28, "play habit");
CHECK_LAYOUT(offsetof(PvLifeSnapshot, flags) == 36, "life flags");
CHECK_LAYOUT(offsetof(PvLifeSnapshot, reward_left_ms) == 44, "reward cooldown");
CHECK_LAYOUT(PV_BUBBLE_CLOUD == 1 && PV_BUBBLE_EARS == 2 && PV_BUBBLE_NIGHT == 3 &&
             PV_BUBBLE_NOTE == 4 && PV_BUBBLE_BURST == 5 && PV_BUBBLE_MIST == 6,
             "bubble style numbers");

static unsigned char seen[215];

static void test_atlas_helpers(void) {
    uint32_t next = 0;
    for (uint32_t tile = 0; tile < 215; ++tile) {
        switch (tile) {
            case 46: assert(pv_physical_tile(tile) == 0); break;
            case 146: case 158: case 170: case 182: case 194:
                assert(pv_physical_tile(tile) == 94);
                break;
            default: assert(pv_physical_tile(tile) == next); ++next;
        }
        if (tile < 95 || tile > 118)
            assert(pv_touch_event(tile, 0, .5, .44) == 1);
    }
    assert(next == 209);
    assert(pv_physical_tile(215) == UINT32_MAX);
    assert(pv_physical_tile(UINT32_MAX) == UINT32_MAX);

    for (uint32_t tile = 95; tile <= 118; ++tile) {
        const int loaf = tile >= 103 && tile <= 110;
        const double spots[][3] = {
            {.50, loaf ? .54 : .22, 1}, {.50, loaf ? .73 : .44, 28},
            {.50, loaf ? .89 : .74, loaf ? 31. : 29.}, {.18, loaf ? .81 : .59, 30},
            {.78, loaf ? .72 : .58, 30}, {.36, loaf ? .92 : .89, 31},
            {.64, loaf ? .92 : .89, 31}, {.81, .90, 1}, {.76, .90, 1}
        };
        for (size_t i = 0; i < sizeof spots / sizeof spots[0]; ++i) {
            double u = spots[i][0], v = spots[i][1];
            assert(pv_touch_event(tile, 0, u, v) == (uint32_t)spots[i][2]);
            assert(pv_touch_event(tile, 1, 1 - u, v) == (uint32_t)spots[i][2]);
        }
    }
    for (uint32_t tile = 103; tile <= 110; ++tile)
        for (int y = 0; y < 100; ++y)
            for (int x = 0; x < 100; ++x)
                assert(pv_touch_event(tile, 0, .01 * x, .01 * y) != 29);
    for (uint32_t tile = 207; tile <= 214; ++tile)
        for (uint32_t side = 0; side < 2; ++side)
            for (int y = 0; y < 100; ++y)
                for (int x = 0; x < 100; ++x)
                    assert(pv_touch_event(tile, side, .01 * x, .01 * y) == 1);
    assert(pv_touch_event(95, 1, NAN, .55) == 1);
    assert(pv_touch_event(103, 0, .50, INFINITY) == 1);
    assert(pv_touch_event(111, 0, 1., .60) == 1);
    assert(pv_touch_event(140, 1, .36, .90) == 1);
}

static PvFrame read_frame(void *s, uint32_t ms) {
    PvFrame f;
    static const uint32_t start[] = {0, 0, 4, 8, 18, 25, 30, 34, 42, 47, 55, 63, 71, 79, 87,
                                     95, 103, 111, 119, 127, 135, 135, 147, 159, 171,
                                     183, 195, 207};
    assert(pv_step(s, ms, &f) == 0);
    assert(f.action >= 1 && f.action <= 26 && f.action != 20);
    if (f.tile >= 207) {
        assert(f.tile < 215 && !f.reduced && f.next_ms && f.next_ms <= 42);
        assert(f.action == 1 || f.action == 3 || f.action == 4 ||
               (f.action >= 8 && f.action <= 11) || (f.action >= 15 && f.action <= 19) || f.action >= 22);
    } else {
        assert(f.tile >= start[f.action] && f.tile < start[f.action + 1]);
    }
    assert(f.mood <= 100 && f.facing_left <= 1 && isfinite(f.x) && isfinite(f.y));
    if (f.adopted) {
        PvFrameEx displayed;
        assert(!pv_step_ex(s, 0, &displayed));
        assert(!memcmp(&f, &displayed.base, sizeof f));
        assert(displayed.physical == pv_physical_tile(f.tile));
        assert(!!(displayed.flags & PV_FLAG_TRANSITION) == (f.tile >= 207));
        seen[f.tile] = 1;
    }
    return f;
}

static void sample(void *s, uint32_t action, int count, uint32_t interval) {
    for (int i = 0; i < count; ++i)
        assert(read_frame(s, i ? interval : 0).action == action);
}

/* Sample both layouts across every millisecond of the same descent. */
static void check_wall(void *s, PvFrame grip, uint32_t duration, uint32_t steps) {
    const double floor_y = 720 - grip.size;
    const double stride = (floor_y - grip.y) / steps;
    assert(stride > 0 && stride <= grip.size * 5 / 12 && duration <= 334 * steps);
    PvFrame f = grip;
    double quick_start = 0, quick_end = 0, last_start = 0, regrip = 0;
    for (uint32_t t = 0; t < duration; ++t) {
        assert(f.action == 13 && f.x == grip.x && f.facing_left == grip.facing_left);
        assert(f.y < floor_y && f.next_ms > 0);
        if (t < 200) assert(f.y == grip.y && f.tile == 79 && f.next_ms == 200 - t);
        if (t == 200) assert(f.tile == 80 && f.y == grip.y && f.next_ms == 16);
        if (t == 250) assert(f.tile == 80 && f.y > grip.y);
        if (t == 420) {
            assert(f.tile == 83 && f.next_ms == 55);
            quick_start = f.y;
        }
        if (t == 910) quick_end = f.y;
        if (t == 1170) regrip = f.y;
        if (t >= 1170 && t < 1345)
            assert(f.tile == 79 && f.y == regrip && f.next_ms == 1345 - t);
        if (t == duration - 400) last_start = f.y;
        if ((f.tile - 79) % 4) assert(f.next_ms <= 16);
        if (t == duration - 1) assert(f.next_ms == 1);
        const double previous = f.y;
        f = read_frame(s, 1);
        assert(f.y >= previous);
    }
    assert((quick_end - quick_start) / 490 >= 1.35 * (floor_y - last_start) / 400);
    assert(f.action == 8 && f.x == grip.x && f.y == floor_y);
}

static void test_wall_interrupts(void) {
    void *s = pv_open(":memory:");
    assert(s && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    pv_event(s, 8); /* 104 points */
    for (int right = 0; right < 2; ++right) {
        const double edge = right ? 896 : 0;
        const double sign = right ? 1 : -1;
        pv_drag(s, edge - sign * 100, 400);
        pv_release_2d(s, sign * 640, -640);
        assert(read_frame(s, 241).action == 6);
        check_wall(s, read_frame(s, 1), 2270, 7);
        pv_drag(s, edge, 224);
        pv_release_2d(s, 0, 0);
        check_wall(s, read_frame(s, 2000), 3020, 10);
    }
    for (int phase = 0; phase < 3; ++phase) {
        const uint32_t age = phase == 0 ? 100 : phase == 1 ? 530 : 1200;
        for (int event = 0; event < 3; ++event) {
            pv_drag(s, 0, 224);
            pv_release_2d(s, 0, 0);
            PvFrameEx displayed;
            assert(!pv_step_ex(s, 2000 + age, &displayed));
            const PvFrame before = displayed.base;
            assert(before.action == 13 && displayed.flags == PV_FLAG_EDGE);
            assert(!pv_probe_touch(s, &displayed, .43, .42));
            assert(pv_perform(s, 0) == PV_PACK_REJECTED);
            if (!event) {
                pv_drag(s, before.x, before.y);
                const PvFrame held = read_frame(s, 0);
                assert(held.action == 5 && held.y == before.y && held.x == before.x);
                assert(read_frame(s, 3000).action == 5);
                continue;
            }
            pv_event(s, event == 1 ? 5 : 9);
            const PvFrame drop = read_frame(s, 0);
            assert(drop.action == 6 && drop.y == before.y && drop.x == before.x);
            const PvFrame rest = read_frame(s, 4500);
            assert(rest.action == 15 && rest.y == 616 && rest.x == before.x);
            pv_event(s, event == 1 ? 6 : 10);
        }
    }
    pv_close(s);
}

/* Exercise the linked core on a negative-origin desktop. No host-side physics
 * or test-only hooks. Every real tile must cross the C boundary. */
static void test_motion(void *s) {
    PvFrame f;
    pv_event(s, 4);
    assert(read_frame(s, 167).tile == 0);
    sample(s, 1, 4, 250);
    pv_event(s, 3);
    assert(read_frame(s, 167).tile == 95);
    sample(s, 15, 8, 250);
    pv_event(s, 13); /* Start the gate away from the next autonomous decision. */
    pv_event(s, 14);
    assert(read_frame(s, 199).action == 15);
    assert(read_frame(s, 1).action == 17);
    sample(s, 17, 8, 125);
    pv_event(s, 15);
    assert(read_frame(s, 125).action == 15);
    pv_event(s, 16);
    read_frame(s, 32);
    sample(s, 18, 8, 42);
    pv_event(s, 2);
    read_frame(s, 42);
    sample(s, 3, 10, 42);
    pv_event(s, 1);
    sample(s, 4, 17, 42);
    const uint32_t mood = read_frame(s, 0).mood;
    pv_drag(s, -500, 0);
    sample(s, 5, 5, 42);
    pv_release_2d(s, 0, 0);
    sample(s, 6, 4, 42);
    assert(read_frame(s, 41).action == 7);
    sample(s, 7, 8, 42);
    for (int i = 0; i < 400; ++i) {
        f = read_frame(s, 10);
        assert(f.x == -500);
        if (f.action == 8) break;
    }
    sample(s, 8, 9, 42);

    pv_drag(s, -500, 624);
    pv_release_2d(s, 640, -640);
    pv_release_2d(s, -640, 640); /* A second up event cannot redirect a throw. */
    f = read_frame(s, 0);
    uint32_t apex = 0, landing = 0;
    for (uint32_t t = 1; t <= 1500; ++t) {
        const PvFrame prev = f;
        f = read_frame(s, 1);
        assert(f.x >= prev.x && f.x <= -100 && !f.facing_left);
        if (f.action == 8) {
            assert(fabs(f.x + 229.025473) < .001 && f.y == 624);
            landing = t;
            break;
        }
        if (f.action == 6) {
            assert(!apex && f.y < prev.y);
        } else if (!apex) {
            assert(f.action == 7 && fabs(f.y - 542.08) < .001 && fabs(f.x + 375.946441) < .001);
            apex = t;
        } else {
            const double speed = (f.y - prev.y) * 1000 / 80;
            assert(f.action == 7 && speed >= 0 && speed <= 2.4);
            if (t > apex + 200) assert(fabs(speed - 2.2) < 1e-8);
        }
    }
    assert(apex == 320 && landing >= apex + 560 && landing <= apex + 570);
    for (uint32_t right = 0; right < 2; ++right) {
        const double edge = right ? -96 : -1000;
        const double sign = right ? 1 : -1;
        pv_drag(s, edge - sign * 100, 400);
        pv_release_2d(s, sign * 640, -640);
        assert(read_frame(s, 252).action == 6);
        f = read_frame(s, 1);
        assert(f.action == 13 && f.x == edge && f.facing_left == right);
        check_wall(s, f, 2530, 8);
    }

    pv_drag(s, -995, -25);
    pv_release(s, 0);
    assert(read_frame(s, 0).action == 6);
    pv_drag(s, -995, -25);
    pv_release_2d(s, 0, 0);
    sample(s, 14, 8, 167);
    f = read_frame(s, 2830);
    assert(f.action == 14 && f.y == -30 && f.x == -995);
    assert(read_frame(s, 1).action == 6);

    for (uint32_t right = 0; right < 2; ++right) {
        const double edge = right ? -96 : -1000;
        pv_drag(s, edge + (right ? -5 : 5), 224);
        pv_release_2d(s, 20, 10);
        sample(s, 12, 8, 250);
        f = read_frame(s, 250);
        assert(f.action == 13 && f.facing_left == right && f.x == edge && f.y == 224);
        check_wall(s, f, 3020, 10);
    }

    /* Every adoption has a different seed, but the bounded gap guarantees
     * coverage of all nine stationary activities. Follow advertised wakeups. */
    pv_event(s, 13);
    f = read_frame(s, 0);
    for (uint32_t t = 0; t < 240000;) {
        assert(f.next_ms && f.next_ms <= 250);
        t += f.next_ms;
        f = read_frame(s, f.next_ms);
        assert(f.y == 624 && f.action != 3 && f.action != 18 && f.action != 21);
    }
    /* 旧侧坐回复也使用正坐，回复不算单击。 */
    char reply[512];
    assert(pv_reply(s, 0, reply, sizeof reply));
    assert(pv_reply(s, 0, reply, sizeof reply));
    sample(s, 15, 4, 250);
    assert(read_frame(s, 0).mood == mood);
    /* The activity mix can differ during one placement. Keep the same
     * adoption and observe beyond the eligible absence bound. */
    for (int block = 0; block < 3; ++block) {
        pv_drag(s, -500, 624);
        pv_release_2d(s, 0, 0);
        f = read_frame(s, 350);
        for (uint32_t t = 0; t < 240000;) {
            assert(f.next_ms && f.next_ms <= 250);
            t += f.next_ms;
            f = read_frame(s, f.next_ms);
            assert(f.x == -500 && f.y == 624);
        }
    }
    for (size_t i = 147; i < 215; ++i) assert(seen[i]);
}

/* 按两种尺寸、两个朝向检查 4 拍与落点。静止时同一时刻重读不能推进。 */
static PvFrame transition_strip(void *s, uint32_t action, uint32_t first, uint32_t last) {
    static const uint32_t beats[] = {42, 42, 41, 42};
    const PvFrame origin = read_frame(s, 0);
    PvFrame f = origin;
    for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t tile = first < last ? first + i : first - i;
        assert(f.action == action && f.tile == tile && f.next_ms == beats[i]);
        assert(f.x == origin.x && f.y == origin.y && f.facing_left == origin.facing_left);
        assert(read_frame(s, 0).tile == tile);
        f = read_frame(s, beats[i] - 1);
        assert(f.tile == tile && f.next_ms == 1);
        f = read_frame(s, 1);
    }
    return f;
}

static void test_transitions(uint32_t size, uint32_t left) {
    const double floor_y = 720 - size;
    const PvWindow perch = {35, 100, 360, 900, 600};
    void *s = pv_open(":memory:");
    assert(s && !pv_adopt(s, "星月"));
    pv_bounds(s, 0, 0, 1000, 720);
    pv_event(s, size == 96 ? 7 : 8);
    pv_drag(s, left ? 1000 - size : 0, 200);
    pv_release_2d(s, 0, 0);
    assert(read_frame(s, 0).facing_left == left);
    pv_windows(s, &perch, 1);
    pv_drag(s, 420, perch.top - size * 250.0 / 256);
    pv_release(s, 0);
    assert(pv_support(s) == perch.id && read_frame(s, 0).tile == 42);
    assert(read_frame(s, 183).tile == 214);
    PvFrame f = transition_strip(s, 8, 214, 211);
    assert(f.action == 15 && f.tile == 95 && f.facing_left == left);
    pv_event(s, 4);
    assert(transition_strip(s, 1, 211, 214).tile == 0);
    pv_event(s, 3);
    f = transition_strip(s, 15, 214, 211);
    assert(f.tile == 95);
    for (uint32_t age = 0; f.action != 16;) {
        assert(f.next_ms && age < 60000 && !f.reduced);
        age += f.next_ms;
        f = read_frame(s, f.next_ms);
    }
    assert(transition_strip(s, 16, 207, 210).tile == 103);
    pv_event(s, 3);
    assert(transition_strip(s, 15, 210, 207).tile == 95);

    /* 过渡按下沿用抚摸，不能把刚刚站起的身体判成分区点击。 */
    pv_event(s, 4);
    f = read_frame(s, 100);
    assert(f.tile == 213);
    pv_event(s, 3);
    assert(read_frame(s, 0).tile == f.tile && read_frame(s, 25).tile == 212);
    const uint32_t click = pv_touch_event(f.tile, left, .5, .44);
    assert(click == 1);
    pv_event(s, click);
    assert(read_frame(s, 0).action == 4 && read_frame(s, 699).tile == 24);
    assert(read_frame(s, 1).tile == 214);
    pv_windows(s, NULL, 0);
    assert(!pv_support(s) && read_frame(s, 0).tile == 30);
    pv_drag(s, 420, floor_y);
    assert(read_frame(s, 0).tile == 25);
    pv_release(s, 0);
    assert(read_frame(s, 350).tile == 95);

    /* 折返前后按建议间隔推进，穿过 212 才换朝向。 */
    const double speed = size * 5.0 / 6 * 2.5;
    const double x = left ? .6 * speed : 1000 - size - .6 * speed;
    pv_drag(s, x, floor_y);
    pv_release(s, 0);
    assert(read_frame(s, 350).tile == 95);
    pv_event(s, 16);
    f = read_frame(s, 0);
    uint32_t turns = 0;
    for (uint32_t age = 0; age < 1000;) {
        const PvFrame prev = f;
        assert(prev.action == 18 && prev.next_ms && prev.next_ms <= 16);
        age += prev.next_ms;
        f = read_frame(s, prev.next_ms);
        const double dx = speed * (.6 - fabs(.6 - age * .001));
        assert(age <= 1000 && fabs(f.x - (left ? x - dx : x + dx)) < 1e-8);
        if (prev.facing_left != f.facing_left) {
            assert(prev.tile == 212 && f.tile == 212);
            ++turns;
        }
        if (prev.tile < 207 && f.tile >= 207)
            assert(prev.tile != 121 && prev.tile != 125 && prev.tile != 126);
    }
    assert(turns == 1 && f.tile == 214 && f.action == 15);
    pv_event(s, 9);
    pv_event(s, 5);
    f = read_frame(s, 0);
    assert(f.tile == 95 && !f.next_ms && !pv_pointer_delay(s));
    pv_event(s, 10);
    pv_event(s, 6);
    assert(read_frame(s, 0).tile == 95);
    pv_close(s);
}

static void test_inertia(void) {
    static const double speeds[] = {320, 480, 640, 800, 1100, 1600, 2400, 3500};
    void *s = pv_open(":memory:");
    assert(s && !pv_adopt(s, "星月"));
    pv_bounds(s, 0, 0, 1500, 720);
    for (int high = 0; high <= 1; ++high) {
        double prev_rise = 0, prev_range = 0;
        const double y = high ? 250 : 624;
        for (size_t i = 0; i < sizeof speeds / sizeof speeds[0]; ++i) {
            pv_drag(s, 500, y);
            pv_release_2d(s, speeds[i], -speeds[i]);
            PvFrame f = read_frame(s, 0);
            double rise = 0;
            for (int t = 0; t < 5000 && f.action != 8; ++t) {
                const double x = f.x;
                f = read_frame(s, 1);
                assert(f.x >= x && f.x <= 1404);
                if (y - f.y > rise) rise = y - f.y;
            }
            assert(f.action == 8 && f.y == 624);
            assert(rise > prev_rise && f.x - 500 > prev_range);
            prev_rise = rise;
            prev_range = f.x - 500;
        }
    }
    pv_close(s);
}

/* On a wide synthetic desktop, measure the actual glide right through the
 * last millisecond. Neither last-quarter progress nor contact depends on fps. */
static void test_glide_tail(void) {
    void *s = pv_open(":memory:");
    assert(s && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 3000, 720);
    for (uint32_t large = 0; large <= 1; ++large) {
        pv_event(s, 7 + large);
        const uint32_t end = large ? 2760u : 3011u;
        for (int sign = -1; sign <= 1; sign += 2) {
            pv_drag(s, 1200, 250);
            pv_release_2d(s, sign * 640., -640.);
            double x = 1200, tail = 0, quarter = 0;
            for (uint32_t t = 1; t <= end; ++t) {
                const PvFrame f = read_frame(s, 1);
                assert((f.x - x) * sign > 0);
                assert(t == end ? f.action == 8 : (f.action == 6 || f.action == 7));
                x = f.x;
                if (t == end - 400) tail = x;
                if (t == 3 * end / 4) quarter = x;
            }
            const double ratio = (x - quarter) / (x - 1200.);
            assert(fabs(fabs(x - tail) - (large ? 38.63 : 35.72)) < .01);
            assert(ratio > .12 && ratio < .26);
            pv_drag(s, 1200, 250);
            pv_release_2d(s, sign * 640., -640.);
            assert(read_frame(s, end).x == x);
        }
    }
    pv_close(s);
}

static void test_touches(void) {
    static const uint32_t actions[] = {26, 24, 25, 2};
    void *s = pv_open(":memory:");
    assert(s && !pv_adopt(s, "星月"));
    pv_bounds(s, 0, 0, 1000, 720);
    pv_event(s, 13);
    const PvFrame start = read_frame(s, 0);
    for (uint32_t kind = 28; kind <= 31; ++kind) {
        pv_event(s, kind);
        PvFrame f = read_frame(s, 0);
        assert(f.action == actions[kind - 28]);
        assert(f.mood == start.mood + 5 && f.x == start.x && f.y == start.y);
    }
    for (uint32_t tile = 4; tile <= 7; ++tile) {
        const PvFrame f = read_frame(s, tile == 4 ? 0 : 100);
        assert(f.action == 2 && f.tile == tile && f.next_ms == 100);
    }
    assert(read_frame(s, 100).action == 15);
    pv_event(s, 5);
    pv_event(s, 9);
    assert(read_frame(s, 4600).mood == start.mood + 5);
    pv_event(s, 31);
    assert(read_frame(s, 0).tile == 6 && read_frame(s, 399).tile == 6);
    const PvFrame end = read_frame(s, 1);
    assert(end.mood == start.mood + 10 && !end.next_ms && end.action == 15);
    pv_close(s);
}

static void test_inert_pointer(void *s) {
    pv_event(s, 13);
    const PvFrame initial = read_frame(s, 0);
    for (uint32_t i = 0; i < 48; ++i) {
        pv_pointer(s, initial.x + (i % 2 ? 152 : -42), initial.y + i, 1);
        pv_pointer(s, NAN, INFINITY, i % 4);
        assert(!pv_pointer_delay(s));
        PvFrame f = read_frame(s, 50);
        assert(f.action == 15 && f.tile == 95 + (i + 1) / 5 % 8);
        assert(f.x == initial.x && f.y == initial.y && f.mood == initial.mood);
    }
}

static void test_windows(void *s) {
    const uint64_t id = UINT64_C(0xf000000000000001);
    PvWindow windows[] = {
        {1, -900, 600, -100, 850},
        {id, -1024, 320, -140, 700},
    };
    pv_windows(s, windows, 2);
    pv_drag(s, -520, 30);
    pv_release_2d(s, 0, 0);
    windows[1].left += 50;
    windows[1].top += 20;
    assert(!pv_support(s));
    PvFrame f = read_frame(s, 2000);
    assert(pv_support(s) == id && f.y == 320 - 250 * f.size / 256);
    pv_windows(s, windows, 2);
    f = read_frame(s, 0);
    assert(pv_support(s) == id && f.x == -470 && f.y == 340 - 250 * f.size / 256);
    pv_windows(s, windows, 1);
    assert(!pv_support(s) && read_frame(s, 0).action == 6);
    f = read_frame(s, 2000);
    assert(pv_support(s) == 1 && f.y == 600 - 250 * f.size / 256);
    pv_windows(s, NULL, 0);
    assert(!pv_support(s) && read_frame(s, 1000).y == 624);
}

static void test_snapshot_limits(void) {
    PvWindow many[257] = {{0, 0, 0, 0, 0}};
    const PvWindow perch = {77, 100, 320, 880, 660};
    const double y = 320 - 96 * 250.0 / 256;
    void *s = pv_open(":memory:");
    assert(s);
    pv_windows(s, &perch, 1); /* submitted before adoption */
    assert(!pv_support(s));
    pv_bounds(s, 0, 0, 1000, 720);
    assert(!pv_adopt(s, ""));
    pv_drag(s, 280, y + 8);
    pv_release_2d(s, 0, 0);
    assert(pv_support(s) == 77 && read_frame(s, 0).y == y);
    pv_windows(s, &perch, 0);
    assert(!pv_support(s));

    /* Invalid entries consume slots. The 257th entry must never be used. */
    many[0] = perch;
    many[0].id = 0;
    many[1] = perch;
    many[1].top = NAN;
    many[2] = perch;
    many[2].left = many[2].right;
    many[3] = perch;
    many[3].bottom = INFINITY;
    many[256] = perch;
    pv_windows(s, many, 257);
    pv_drag(s, 280, 30);
    pv_release_2d(s, 0, 0);
    assert(read_frame(s, 4000).y == 624 && !pv_support(s));
    many[255] = perch;
    pv_windows(s, many, UINT32_MAX);
    pv_drag(s, 280, 30);
    pv_release_2d(s, 0, 0);
    assert(read_frame(s, 4000).y == y && pv_support(s) == 77);
    pv_windows(s, NULL, UINT32_MAX);
    assert(!pv_support(s));
    pv_close(s);
}

static void test_hover_and_manual_overrides(void *s) {
    pv_drag(s, -350, 624);
    pv_release_2d(s, 0, 0);
    const PvFrame start = read_frame(s, 350);
    pv_event(s, 14);
    assert(read_frame(s, 450).tile == 113);
    pv_event(s, 15);
    pv_event(s, 14);
    assert(read_frame(s, 250).tile == 115); /* no restart */
    pv_event(s, 16);
    PvFrame f = read_frame(s, 400);
    assert(f.action == 18 && fabs(f.x - start.x) == 80 && f.mood == start.mood);
    pv_event(s, 2);
    const double x = f.x;
    f = read_frame(s, 500);
    assert(f.action == 3 && fabs(f.x - x) == 40);
    pv_event(s, 3);
    pv_event(s, 15);
    pv_event(s, 14);
    assert(read_frame(s, 0).action == 15); /* within cooldown */
    pv_event(s, 15);
    f = read_frame(s, 6000);
    pv_event(s, 14);
    assert(read_frame(s, 200).action == 17);
    pv_event(s, 11);
    assert(!read_frame(s, 0).next_ms);
    pv_event(s, 12);
    pv_event(s, 15);
    assert(read_frame(s, 280000).x == f.x); /* manual requests preserved quiet time */
    assert(read_frame(s, 0).mood == start.mood);
}

static void test_perform(void) {
    void *s = pv_open(":memory:");
    assert(s && !pv_adopt(s, "星月"));
    pv_bounds(s, -1000, -30, 0, 720);
    pv_event(s, 13);
    const PvFrame start = read_frame(s, 0);
    for (uint32_t code = 17; code <= 20; ++code) {
        pv_event(s, code);
        assert(read_frame(s, 0).action == 15);
    }
    pv_event(s, 14);
    PvFrame f = read_frame(s, 0);
    assert(f.action == 15 && f.next_ms == 200);
    assert(read_frame(s, 199).next_ms == 1);
    assert(read_frame(s, 1).action == 17);
    f = read_frame(s, 1000);
    assert(f.action == 21 && f.tile == 135);
    pv_event(s, 15); /* Button-down leave must preserve the raised paw. */
    for (uint32_t tile = 135; tile < 140; ++tile) {
        assert(f.tile == tile && f.next_ms && f.next_ms <= 84);
        f = read_frame(s, f.next_ms);
    }
    assert(f.tile == 140 && f.mood == start.mood);
    pv_event(s, 1);
    f = read_frame(s, 0);
    for (uint32_t tile = 141; tile <= 146; ++tile) {
        assert(f.action == 21 && f.tile == tile && f.mood == start.mood + 5);
        assert(f.next_ms && f.next_ms <= 84);
        pv_event(s, 1); /* A duplicate must neither restart nor reward. */
        f = read_frame(s, f.next_ms);
    }
    assert(f.action == 15 && f.mood == start.mood + 5);

    pv_event(s, 21); /* The menu bypasses the automatic invitation cooldown. */
    assert(read_frame(s, 416).tile == 139);
    assert(read_frame(s, 1).tile == 140);
    f = read_frame(s, 2882);
    assert(f.tile == 140 && f.next_ms == 1);
    f = read_frame(s, f.next_ms);
    for (uint32_t tile = 139; tile >= 135; --tile) {
        assert(f.action == 21 && f.tile == tile && f.next_ms && f.next_ms <= 84);
        f = read_frame(s, f.next_ms);
    }
    assert(f.action == 15 && f.mood == start.mood + 5);

    for (uint32_t code = 22; code <= 26; ++code) {
        pv_event(s, code);
        pv_event(s, 14);
        pv_event(s, 15);
        f = read_frame(s, 0);
        uint32_t elapsed = 0;
        for (uint32_t beat = 0; beat < 12; ++beat) {
            assert(f.action == code && f.tile == 147 + (code - 22) * 12 + beat);
            assert(f.next_ms && f.next_ms <= 125 && !pv_pointer_delay(s));
            assert(f.x == start.x && f.y == start.y && f.facing_left == start.facing_left);
            elapsed += f.next_ms;
            f = read_frame(s, f.next_ms);
        }
        assert(f.action == 15 && elapsed == (code <= 24 ? 1500u : 1000u));
    }

    pv_event(s, 5);
    pv_event(s, 9);
    for (uint32_t code = 21; code <= 26; ++code) {
        static const uint32_t still[] = {140, 153, 165, 177, 189, 201};
        pv_event(s, code);
        f = read_frame(s, 0);
        uint32_t elapsed = 0;
        while (f.action == code) {
            assert(f.tile == still[code - 21] && f.next_ms && f.next_ms <= 250);
            assert(f.reduced && f.paused && !pv_pointer_delay(s));
            elapsed += f.next_ms;
            assert(elapsed <= 2800);
            f = read_frame(s, f.next_ms);
        }
        assert(elapsed == (code == 21 ? 2800u : (code <= 24 ? 1500u : 1000u)));
        assert(f.action == 15 && !f.next_ms && f.mood == start.mood + 5);
    }
    pv_close(s);
}

/* The runtime loader reads exactly the bytes supplied by the caller. Exercise
 * both geometry grids, with production handles and a synthetic database. */
static PvPack *load_manifest(const char *path, PvPackInfo *info) {
    FILE *file = NULL;
#ifdef _MSC_VER
    assert(fopen_s(&file, path, "rb") == 0);
#else
    file = fopen(path, "rb");
#endif
    assert(file);
    static uint8_t bytes[PV_PACK_MAX_JSON];
    const size_t n = fread(bytes, 1, sizeof bytes, file);
    assert(n && !ferror(file) && fgetc(file) == EOF);
    assert(fclose(file) == 0);
    PvPack *pack = NULL;
    char error[PV_PACK_ERROR_CAPACITY];
    assert(pv_pack_create(bytes, (uint32_t)n, &pack, info, error, sizeof error) == PV_PACK_OK);
    assert(pack && !error[0] && info->schema == PV_PACK_SCHEMA);
    memset(bytes, 0, n);
    return pack;
}

static PvFrameEx step_ex(void *s, uint32_t elapsed) {
    PvFrameEx f;
    assert(pv_step_ex(s, elapsed, &f) == PV_PACK_OK);
    PvFrame base;
    assert(!pv_step(s, 0, &base));
    assert(!memcmp(&base, &f.base, sizeof base));
    return f;
}

static void test_pack_errors(void) {
    PvPackInfo info, zero;
    memset(&zero, 0, sizeof zero);
    memset(&info, 0xff, sizeof info);
    PvPack *pack = NULL;
    char err[PV_PACK_ERROR_CAPACITY];
    const uint8_t bad[] = "{\"schema\":3,\"sch\\u0065ma\":3}";
    assert(pv_pack_api_version() == PV_PACK_API_VERSION);
    assert(pv_pack_create(bad, sizeof bad - 1, &pack, &info, err, sizeof err) == PV_PACK_INVALID_JSON);
    assert(!pack && err[0] && !memcmp(&info, &zero, sizeof info));
    assert(pv_pack_create(bad, sizeof bad, &pack, &info, err, 1) < 0 && !err[0]);
    assert(pv_pack_create(NULL, 1, &pack, &info, NULL, 0) == PV_PACK_INVALID_ARG);
    assert(pv_pack_create(bad, 1, NULL, &info, NULL, 0) == PV_PACK_INVALID_ARG);
    assert(pv_pack_create(bad, 1, &pack, NULL, NULL, 0) == PV_PACK_INVALID_ARG);
    assert(!pv_open_pack(":memory:", NULL));
    assert(!pv_pack_welcome_bubble(NULL));
    assert(!pv_pack_uses_tile(NULL, 0));
    assert(!pv_pack_text(NULL, PV_TEXT_ID, 0, err, sizeof err));
    assert(pv_step_ex(NULL, 0, NULL) < 0 && pv_perform(NULL, 0) < 0);
    assert(!pv_probe_touch(NULL, NULL, 0, 0) && pv_commit_touch(NULL, 0) < 0);
    pv_cancel_touch(NULL, 0);
    pv_pack_close(NULL);

    /* Unused map entries do not require opaque padding. The three set bits
     * come from frames, reduced and path, respectively, after remapping. */
    const uint8_t sparse[] =
        "{\"schema\":3,\"id\":\"sparse\",\"version\":\"1.0.0\","
        "\"displayName\":\"A\",\"defaultName\":\"B\","
        "\"cell\":32,\"columns\":3,\"rows\":2,\"baseline\":28,"
        "\"sha256\":{\"atlas.png\":\"0000000000000000000000000000000000000000000000000000000000000000\","
        "\"portrait.png\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"},"
        "\"cellMap\":[5,0,2,4,5],"
        "\"actions\":[{\"id\":\"rest\",\"frames\":[0,4],\"fps\":2,\"reduced\":2}],"
        "\"events\":{\"pose.sit\":\"rest\"},"
        "\"transitions\":{\"path\":[3],\"poses\":{\"front\":0}}}";
    assert(!pv_pack_create(sparse, sizeof sparse - 1, &pack, &info, NULL, 0));
    assert(pack && info.physical_count == 6 && info.logical_count == 5);
    for (uint32_t i = 0; i <= 6; ++i)
        assert(pv_pack_uses_tile(pack, i) == (uint32_t)(i == 2 || i == 4 || i == 5));
    assert(!pv_pack_uses_tile(pack, UINT32_MAX));
    void *s = pv_open_pack(":memory:", pack);
    assert(s);
    pv_pack_close(pack);
    assert(!pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    pv_event(s, 13);
    assert(step_ex(s, 0).physical == 5);
    pv_event(s, 9);
    assert(step_ex(s, 0).physical == 2);
    pv_close(s);
}

static void test_program(void *s, uint32_t flash) {
    const uint32_t tiles[][4] = {{4, 1, 5, 0}, {6, 1, 8, 6}};
    const uint32_t ms[][4] = {{60, 120, 140, 80}, {70, 130, 90, 110}};
    const uint32_t clip = flash ? 3u : 1u;
    for (uint32_t i = 0; i < 4; ++i) {
        PvFrameEx f = step_ex(s, i ? 1 : 0);
        assert(f.clip == clip && f.base.action == PV_PACK_ACTION_BASE + clip);
        assert(f.physical == tiles[flash][i] && f.base.next_ms == ms[flash][i]);
        /* Alternate old and new steps. Both use the same clock. */
        PvFrame v1;
        assert(!pv_step(s, ms[flash][i] - 1, &v1));
        f = step_ex(s, 0);
        assert(f.clip == clip && f.base.next_ms == 1 && v1.tile == tiles[flash][i]);
    }
    const PvFrameEx end = step_ex(s, 1);
    assert(end.clip == 0 && end.physical == 0 && (end.flags & PV_FLAG_IDLE));
}

static void test_grid(const char *path, uint32_t extended) {
    PvPackInfo info;
    PvPack *pack = load_manifest(path, &info);
    assert(info.cell == 128 && info.baseline == 112 && info.columns == 3 && info.rows == 2 + extended);
    assert(info.menu_count == 1 + extended && info.zone_count == 1);
    assert(info.clip_count == 3 + 2 * extended && info.logical_count == info.physical_count);
    for (uint32_t i = 0; i < info.physical_count; ++i) assert(pv_pack_uses_tile(pack, i) == 1);
    assert(!pv_pack_uses_tile(pack, info.physical_count));
    char text[PV_PACK_TEXT_CAPACITY];
    assert(pv_pack_text(pack, PV_TEXT_ID, 0, text, sizeof text) && !strcmp(text, "test.grid"));
    assert(pv_pack_text(pack, PV_TEXT_DISPLAY_NAME, 0, text, sizeof text) && !strcmp(text, "校验"));
    assert(pv_pack_text(pack, PV_TEXT_WELCOME, 0, text, sizeof text) && !strcmp(text, "测试"));
    assert(pv_pack_welcome_bubble(pack) == PV_BUBBLE_CLOUD);
    assert(pv_pack_text(pack, PV_TEXT_DEFAULT_NAME, 0, text, sizeof text) && !strcmp(text, "校验"));
    assert(!pv_pack_text(pack, PV_TEXT_ID, 1, text, sizeof text));
    assert(!pv_pack_text(pack, PV_TEXT_MENU_LABEL, 0, text, 6) && !text[0]);
    assert(pv_pack_text(pack, PV_TEXT_MENU_LABEL, extended, text, 7) == 6);
    assert(!strcmp(text, extended ? "变色" : "闪烁"));
    assert(!pv_pack_text(pack, PV_TEXT_MENU_LABEL, info.menu_count, text, sizeof text));
    assert(pv_pack_text(pack, PV_TEXT_CLIP_ID, extended ? 3 : 1, text, sizeof text));
    assert(!strcmp(text, extended ? "flash" : "blink"));

    void *s = pv_open_pack(":memory:", pack);
    void *other = pv_open_pack(":memory:", pack);
    assert(s && other && !pv_open_pack(NULL, pack));
    pv_pack_close(pack);
    const PvWindow window = {99, 100, 360, 900, 600};
    pv_windows(s, &window, 1);
    PvFrameEx f = step_ex(s, 100);
    assert(!f.base.adopted && !f.flags && !f.zone_set && f.physical == PV_PACK_NONE && f.clip == PV_PACK_NONE);
    assert(!pv_probe_touch(s, &f, .43, .42) && pv_perform(s, 0) < 0);
    pv_bounds(s, 0, 0, 1000, 720);
    assert(!pv_adopt(s, " ") && pv_adopt(s, "again") < 0);
    assert(pv_name(s, text, sizeof text) == 6 && !strcmp(text, "校验"));
    pv_drag(s, 400, 284); /* pre-adoption snapshot, baseline and +8 pt placement */
    f = step_ex(s, 0);
    assert((f.flags & PV_FLAG_HELD) && f.physical == (extended ? 7u : 0u));
    assert(!pv_probe_touch(s, &f, .43, .42) && pv_perform(s, 0) < 0);
    pv_release_2d(s, 0, 0);
    assert(step_ex(s, 350).base.y == 276 && pv_support(s) == 99);
    pv_event(s, 8);
    assert(step_ex(s, 0).base.y == 269 && pv_support(s) == 99);
    pv_event(s, 7);
    assert(step_ex(s, 0).base.y == 276 && pv_support(s) == 99);
    pv_event(s, 13);
    f = step_ex(s, 0);
    const uint32_t mood = f.base.mood;
    assert(f.zone_set && (f.flags & PV_FLAG_TAPPABLE) && (f.flags & PV_FLAG_CAN_PERFORM));
    assert(!(f.flags & (PV_FLAG_CAN_WALK | PV_FLAG_CAN_RUN)));
    pv_event(s, 2);
    pv_event(s, 16);
    pv_event(s, 21);
    assert(pv_perform(s, info.menu_count) < 0 && step_ex(s, 0).base.x == f.base.x);
    for (uint32_t i = 0; i < info.menu_count; ++i) {
        assert(pv_perform(s, i) == PV_PACK_OK);
        test_program(s, i);
    }
    pv_event(s, 11);
    assert(pv_perform(s, 0) < 0 && !pv_reply(s, 0, text, 3));
    assert((step_ex(s, 0).flags & PV_FLAG_IDLE) && pv_reply(s, 0, text, sizeof text));
    assert(!strcmp(text, extended ? "校验扩展" : "校验基础"));
    test_program(s, extended);
    /* Both old grids omit the style fields and two reply categories. */
    uint32_t bubble = 0;
    assert(pv_reply_ex(s, 0, text, sizeof text, &bubble) && bubble == PV_BUBBLE_CLOUD);
    assert(!strcmp(text, extended ? "校验扩展" : "校验基础"));
    test_program(s, extended);
    assert(pv_reply_ex(s, 1, text, sizeof text, &bubble) && bubble == PV_BUBBLE_EARS);
    assert(pv_reply_ex(s, 2, text, sizeof text, &bubble) && bubble == PV_BUBBLE_BURST);
    pv_event(s, 12);
    f = step_ex(s, 0);
    assert(f.base.mood == mood && f.base.facing_left);
    assert(!pv_adopt(other, ""));
    assert(!pv_probe_touch(s, &f, 1., 0.) && !pv_probe_touch(s, &f, NAN, 0.));
    assert(!pv_probe_touch(s, &f, 0., INFINITY));
    PvFrameEx stale = f;
    ++stale.physical;
    assert(!pv_probe_touch(s, &stale, .43, .42));
    const uint64_t face = pv_probe_touch(s, &f, .43, .42);
    const uint64_t ignored = pv_probe_touch(s, &f, .43, .42);
    assert(face && ignored && ignored != face && !pv_probe_touch(s, &f, .43, .42));
    assert(pv_commit_touch(other, face) < 0);
    pv_cancel_touch(s, ignored);
    assert(pv_commit_touch(s, ignored) < 0);
    pv_event(s, 15);
    assert(step_ex(s, 250).physical == 2 && !pv_probe_touch(s, &f, .43, .42));
    assert(!pv_commit_touch(s, face) && pv_commit_touch(s, face) < 0);
    test_program(s, extended);
    f = step_ex(s, 0);
    assert(f.base.mood == mood + 5);
    const uint64_t region = pv_probe_touch(s, &f, .68, .72);
    assert(region && pv_commit_touch(s, region) == (extended ? 0 : PV_TOUCH_PAT_EFFECT));
    if (extended) test_program(s, 1);
    else {
        assert(step_ex(s, 0).physical == 3);
        assert(step_ex(s, 699).flags & PV_FLAG_PAT);
        assert(step_ex(s, 1).flags & PV_FLAG_IDLE);
    }
    f = step_ex(s, 0);
    assert(f.base.mood == mood + 5);
    const uint64_t old = pv_probe_touch(s, &f, .43, .42);
    pv_drag(s, 300, 40);
    assert(old && pv_commit_touch(s, old) < 0);
    pv_release(s, 0);
    assert(step_ex(s, 0).flags & PV_FLAG_AIRBORNE);
    f = step_ex(s, 2000);
    assert(pv_support(s) == 99 && f.base.y == 276);
    const uint64_t lost = pv_probe_touch(s, &f, .43, .42);
    pv_windows(s, NULL, 0);
    assert(lost && (step_ex(s, 0).flags & PV_FLAG_AIRBORNE) && pv_commit_touch(s, lost) < 0);
    pv_event(s, 13);
    pv_event(s, 9);
    assert(!pv_perform(s, extended));
    assert(step_ex(s, 399).physical == (extended ? 8u : 5u));
    assert(!step_ex(s, 1).base.next_ms);
    pv_close(other);
    pv_close(s);
}

static void test_real_press(void) {
    PvPackInfo info;
    PvPack *pack = load_manifest("assets/starmoon/manifest.json", &info);
    assert(info.cell == 256 && info.baseline == 250 && info.columns == 11 && info.rows == 19);
    assert(info.physical_count == 209 && info.logical_count == 215);
    for (uint32_t i = 0; i < info.physical_count; ++i) assert(pv_pack_uses_tile(pack, i));
    void *s = pv_open_pack(":memory:", pack);
    pv_pack_close(pack);
    assert(s && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    pv_event(s, 13);
    const PvFrameEx initial = step_ex(s, 0);
    assert(initial.flags & PV_FLAG_HOVER_ELIGIBLE);
    pv_event(s, 14);
    PvFrameEx f = step_ex(s, 199);
    assert(f.physical == initial.physical && f.base.next_ms == 1 && (f.flags & PV_FLAG_HOVER_PENDING));
    pv_event(s, 15);
    f = step_ex(s, 1);
    assert(!(f.flags & PV_FLAG_HOVER_PENDING) && (f.flags & PV_FLAG_IDLE));
    pv_event(s, 14);
    assert(step_ex(s, 199).flags & PV_FLAG_HOVER_PENDING);
    f = step_ex(s, 1);
    assert((f.flags & PV_FLAG_HOVER_GREETING) && f.zone_set);
    f = step_ex(s, 1000);
    assert((f.flags & PV_FLAG_INVITING) && !(f.flags & PV_FLAG_CAN_ACCEPT) && !f.zone_set);
    f = step_ex(s, 416);
    const uint64_t early = pv_probe_touch(s, &f, .5, .5);
    assert(early && (step_ex(s, 1).flags & PV_FLAG_CAN_ACCEPT));
    assert(pv_commit_touch(s, early) == PV_TOUCH_PAT_EFFECT);
    assert(step_ex(s, 0).flags & PV_FLAG_PAT);
    assert(!pv_perform(s, 0));
    f = step_ex(s, 3299);
    assert((f.flags & PV_FLAG_CAN_ACCEPT) && f.base.next_ms == 1);
    const uint64_t last = pv_probe_touch(s, &f, .5, .5);
    pv_event(s, 15);
    assert(last && !pv_commit_touch(s, last));
    f = step_ex(s, 0);
    assert(f.base.tile == 141 && !(f.flags & (PV_FLAG_TAPPABLE | PV_FLAG_CAN_ACCEPT | PV_FLAG_INVITING)));
    assert(!pv_probe_touch(s, &f, .5, .5));
    assert(step_ex(s, 500).flags & PV_FLAG_IDLE);
    pv_event(s, 9);
    assert(!pv_perform(s, 0));
    f = step_ex(s, 0);
    assert(f.flags & PV_FLAG_CAN_ACCEPT);
    const uint64_t reduced = pv_probe_touch(s, &f, .5, .5);
    assert(reduced && !pv_commit_touch(s, reduced));
    const PvFrameEx hit = step_ex(s, 0);
    assert(hit.physical == f.physical && hit.clip != f.clip && !(hit.flags & PV_FLAG_CAN_ACCEPT));
    pv_event(s, 10);
    pv_event(s, 13);
    pv_event(s, 4);
    f = step_ex(s, 50);
    assert(f.flags & PV_FLAG_TRANSITION);
    assert(!f.zone_set && pv_physical_tile(f.base.tile) == f.physical);
    const uint64_t join = pv_probe_touch(s, &f, .43, .42);
    assert(join && step_ex(s, 200).flags & PV_FLAG_STANDING);
    assert(pv_commit_touch(s, join) == PV_TOUCH_PAT_EFFECT);
    pv_close(s);
}

static PvLifeSnapshot status_of(void *s) {
    PvLifeSnapshot life;
    assert(!pv_life_snapshot(s, &life));
    assert(life.days >= 1 && life.phase >= 1 && life.phase <= 3);
    assert(life.activity <= 100 && life.curiosity <= 100);
    assert(life.energy <= 100 && life.mood == step_ex(s, 0).base.mood);
    assert(life.calm_habit + life.play_habit <= 20 && life.mind <= PV_MIND_RESTING);
    assert(life.flags < 16 && life.quiet_left_ms <= 300350 && life.reward_left_ms <= 5000);
    return life;
}

/* Compare the embedded v1 path with the real external pack. Failures
 * between valid calls must leave a running gesture and its cursor intact. */
static void test_bubbles(void) {
    static const uint32_t styles[3][4] = {{1, 6, 5, 3}, {2, 6, 4, 2}, {5, 4, 5, 3}};
    PvPackInfo info;
    PvPack *pack = load_manifest("assets/starmoon/manifest.json", &info);
    char version[32], text[512], expected[512];
    assert(pv_pack_text(pack, PV_TEXT_VERSION, 0, version, sizeof version));
    const int legacy = !strcmp(version, "0.6.0");
    assert(pv_pack_welcome_bubble(pack) == PV_BUBBLE_CLOUD);
    void *s = pv_open_pack(":memory:", pack);
    void *control = pv_open(":memory:");
    pv_pack_close(pack);
    uint32_t bubble = UINT32_MAX;
    assert(s && control);
    assert(!pv_reply_ex(NULL, 0, text, sizeof text, &bubble) && bubble == UINT32_MAX);
    assert(!pv_reply_ex(s, 0, text, sizeof text, &bubble) && bubble == UINT32_MAX);
    assert(!pv_adopt(s, "测试") && !pv_adopt(control, "测试"));
    pv_bounds(s, 0, 0, 1000, 720);
    pv_bounds(control, 0, 0, 1000, 720);
    pv_event(s, 13);
    pv_event(control, 13);
    pv_event(s, 11);
    pv_event(control, 11);
    assert(!pv_life_sync(s, INT64_C(1704067200000), 0, PV_HOST_HIDDEN));
    assert(!pv_reply_ex(s, 0, text, sizeof text, &bubble) && bubble == UINT32_MAX);
    assert(!pv_life_sync(s, INT64_C(1704067200000), 0, 0));
    const PvFrameEx initial = step_ex(s, 0);
    assert(!pv_reply_ex(s, 0, text, sizeof text, NULL));
    assert(!pv_reply_ex(s, 0, NULL, sizeof text, &bubble) && bubble == UINT32_MAX);
    assert(!pv_reply_ex(s, 0, text, 0, &bubble) && bubble == UINT32_MAX);
    assert(!pv_reply_ex(s, UINT32_MAX, text, sizeof text, &bubble) && bubble == UINT32_MAX);
    const PvFrameEx unchanged = step_ex(s, 0);
    assert(!memcmp(&initial, &unchanged, sizeof initial));
    for (uint32_t round = 0; round < 8; ++round) {
        for (uint32_t cat = 0; cat < 3; ++cat) {
            const uint32_t n = pv_reply(control, cat, expected, sizeof expected);
            assert(n && n == strlen(expected) && n < sizeof text);
            const PvFrameEx before = step_ex(s, 0);
            bubble = UINT32_MAX;
            assert(!pv_reply_ex(s, cat, text, n, &bubble) && bubble == UINT32_MAX);
            const PvFrameEx after = step_ex(s, 0);
            assert(!memcmp(&before, &after, sizeof before));
            if (round >= 4 && !(round % 2)) {
                assert(pv_reply(s, cat, text, n + 1) == n);
            } else {
                assert(pv_reply_ex(s, cat, text, n + 1, &bubble) == n);
                assert(bubble == styles[cat][legacy ? 0 : round % 4]);
            }
            assert(!memcmp(text, expected, n + 1));
            const PvFrameEx ref = step_ex(control, 137);
            const PvFrameEx actual = step_ex(s, 137);
            assert(!memcmp(&actual, &ref, sizeof ref));
        }
    }
    const PvLifeSnapshot life = status_of(s);
    assert(life.mood == 65 && !life.calm_habit && !life.play_habit && !life.reward_left_ms);
    pv_close(control);
    pv_close(s);
}

static void test_life(void) {
    const int64_t start = INT64_C(1704067200000);
    const int64_t day = INT64_C(86400000);
    const int64_t wake = start + INT64_C(14400000);
    PvLifeSnapshot life, zero;
    void *s = pv_open(":memory:");
    assert(s && pv_life_api_version() == PV_LIFE_API_VERSION);
    memset(&zero, 0, sizeof zero);
    memset(&life, 0xff, sizeof life);
    assert(pv_life_snapshot(NULL, &life) == PV_PACK_INVALID_ARG);
    assert(!memcmp(&life, &zero, sizeof life));
    memset(&life, 0xff, sizeof life);
    assert(pv_life_snapshot(s, &life) == PV_PACK_REJECTED);
    assert(!memcmp(&life, &zero, sizeof life));
    assert(pv_life_snapshot(s, NULL) == PV_PACK_INVALID_ARG);
    assert(pv_life_sync(NULL, start, 0, 0) == PV_PACK_INVALID_ARG);
    assert(pv_life_sync(s, 999, 0, 0) == PV_PACK_INVALID_ARG);
    assert(pv_life_sync(s, INT64_C(253402300800000), 0, 0) == PV_PACK_INVALID_ARG);
    assert(pv_life_sync(s, start, -721, 0) == PV_PACK_INVALID_ARG);
    assert(pv_life_sync(s, start, 841, 0) == PV_PACK_INVALID_ARG);
    assert(pv_life_sync(s, start, 0, 32) == PV_PACK_INVALID_ARG);
    assert(pv_life_sync(s, start, 0, PV_HOST_EXIT | PV_HOST_ASLEEP) == PV_PACK_INVALID_ARG);
    assert(pv_life_sync(s, start, 0, PV_HOST_EXIT | PV_HOST_LOCKED) == PV_PACK_INVALID_ARG);
    assert(!pv_life_sync(s, start, 480, 0));
    assert(!pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1400, 800);
    pv_event(s, 13);
    life = status_of(s);
    assert(life.days == 1 && life.phase == 1 && life.mood == 65 && life.energy == 75);
    const PvFrameEx before = step_ex(s, 0);
    const uint64_t ticket = pv_probe_touch(s, &before, .5, .3);
    assert(ticket && !pv_life_sync(s, start, 480, PV_HOST_ASLEEP));
    assert(!pv_life_sync(s, wake, 480, PV_HOST_ASLEEP | PV_HOST_HIDDEN));
    assert(pv_commit_touch(s, ticket) == PV_PACK_REJECTED);
    assert(status_of(s).flags == PV_LIFE_SILENT);
    const PvFrameEx frozen = step_ex(s, UINT32_MAX);
    assert(!frozen.base.next_ms && !frozen.flags && frozen.base.x == before.base.x);
    assert(!pv_life_sync(s, wake, 480, 0) && !pv_life_sync(s, wake, 480, 0));
    life = status_of(s);
    assert(life.flags == PV_LIFE_REUNION_PENDING && life.mood == 65 && life.energy == 100);
    assert(step_ex(s, 749).base.next_ms == 1);
    assert(status_of(s).flags == PV_LIFE_REUNION_PENDING);
    assert(step_ex(s, 1).base.x == before.base.x);
    assert(status_of(s).flags == PV_LIFE_REUNION_ACTIVE);
    pv_event(s, 1);
    life = status_of(s);
    assert(!life.flags && life.calm_habit == 1 && life.mood == 70 && life.reward_left_ms == 5000);
    for (int i = 0; i < 20; ++i) pv_event(s, 1);
    assert(step_ex(s, 4999).base.mood == 70);
    pv_event(s, 1);
    assert(status_of(s).reward_left_ms == 1);
    step_ex(s, 1);
    pv_event(s, 1);
    assert(status_of(s).mood == 75);
    assert(!pv_life_sync(s, wake, 0, PV_HOST_FULLSCREEN));
    assert(!pv_life_sync(s, wake + day, -720, PV_HOST_HIDDEN));
    assert(!pv_life_sync(s, wake + 2 * day, 840, 0));
    life = status_of(s);
    assert(!life.flags && life.days == 3 && life.reward_left_ms == 5000);
    const uint32_t days[] = {90, 91, 365, 366, 1};
    const uint32_t phases[] = {1, 2, 2, 3, 3};
    for (size_t i = 0; i < sizeof days / sizeof days[0]; ++i) {
        assert(!pv_life_sync(s, start + (days[i] - 1) * day, -720, 0));
        life = status_of(s);
        assert(life.days == (i == 4 ? 366 : days[i]) && life.phase == phases[i]);
    }
    assert(!pv_life_sync(s, start, 0, PV_HOST_EXIT));
    assert(!pv_life_sync(s, start + day, 0, PV_HOST_EXIT));
    assert(pv_life_sync(s, start, 0, 0) == PV_PACK_REJECTED);
    pv_close(s);
}

/* Reuse the same C ABI for both native notification orders. Holding the
 * lock after system wake must not extend the measured sleep interval. */
static void test_unlock(void) {
    const int64_t start = INT64_C(1704067200000);
    const int64_t wake = start + INT64_C(14400000);
    for (int test = 0; test < 8; ++test) {
        void *s = pv_open(":memory:");
        assert(s && !pv_life_sync(s, start, 0, 0) && !pv_adopt(s, ""));
        pv_bounds(s, 0, 0, 1400, 800);
        pv_event(s, 13);
        const uint32_t asleep = test == 4 ? 0u : PV_HOST_ASLEEP;
        assert(!pv_life_sync(s, start, 0, asleep | PV_HOST_LOCKED));
        if (test == 1) assert(!pv_life_sync(s, start + 1000, 0, PV_HOST_ASLEEP));
        assert(!step_ex(s, UINT32_MAX).base.next_ms);
        const uint32_t mask = test == 1 ? 0u : PV_HOST_LOCKED;
        assert(!pv_life_sync(s, wake, 0, mask));
        if (mask) {
            assert(status_of(s).flags == PV_LIFE_SILENT);
            assert(!step_ex(s, UINT32_MAX).base.next_ms);
        }
        if (test == 3) assert(!pv_life_sync(s, wake + 29000, 0, PV_HOST_LOCKED));
        if (test == 5) assert(!pv_life_sync(s, wake, 0, PV_HOST_LOCKED | PV_HOST_FULLSCREEN));
        if (test == 6) assert(!pv_life_sync(s, wake, 0, PV_HOST_LOCKED | PV_HOST_HIDDEN));
        if (test == 7) assert(!pv_life_sync(s, wake + 5000, 0, PV_HOST_LOCKED));
        const int64_t unlock = wake + (test == 3 ? 30001 : test == 2 ? 30000 : 3000);
        assert(!pv_life_sync(s, unlock, 0, 0) && !pv_life_sync(s, unlock, 0, 0));
        assert(status_of(s).energy == (test == 4 ? 75u : 100u));
        if (test < 3) {
            assert(status_of(s).flags == PV_LIFE_REUNION_PENDING);
            assert(step_ex(s, 749).base.next_ms == 1);
            step_ex(s, 1);
            assert(status_of(s).flags == PV_LIFE_REUNION_ACTIVE);
            const PvFrameEx playing = step_ex(s, 100);
            pv_event(s, 14);
            const PvFrameEx crossed = step_ex(s, 50);
            assert(crossed.clip == playing.clip && (crossed.flags & PV_FLAG_HOVER_PENDING));
            pv_event(s, 15);
            assert(status_of(s).flags == PV_LIFE_REUNION_ACTIVE);
            pv_event(s, 14);
            step_ex(s, 199);
            assert(status_of(s).flags == PV_LIFE_REUNION_ACTIVE);
            assert(step_ex(s, 1).flags & PV_FLAG_HOVER_GREETING);
        } else {
            assert(!status_of(s).flags);
            step_ex(s, 750);
        }
        assert(!status_of(s).flags && status_of(s).mood == 65);
        pv_close(s);
    }
}

#include "proactive_test.h"

int main(void) {
    char buf[512];
    char tiny[7] = "xxxxxx";
    void *s;
    PvFrame f;
    assert(pv_version() == 1);
    test_atlas_helpers();
    test_bubbles();
    test_life();
    test_unlock();
    test_proactive();
    test_pack_errors();
    test_grid("assets/tests/fixtures/grid-a.json", 0);
    test_grid("assets/tests/fixtures/grid-b.json", 1);
    test_real_press();
    assert(!pv_open(NULL) && !pv_open("") && !pv_open("\xff"));
    assert(pv_step(NULL, 0, &f) != 0);
    pv_release_2d(NULL, 100, -100);
    pv_windows(NULL, NULL, 0);
    pv_pointer(NULL, 30, 40, 1);
    assert(!pv_pointer_delay(NULL));
    assert(!pv_support(NULL));
    pv_close(NULL);
    s = pv_open(":memory:");
    assert(s && pv_step(s, 0, NULL) != 0);
    assert(!read_frame(s, 0).adopted);
    assert(!pv_pointer_delay(s));
    assert(pv_rename(s, "小龙") != 0);
    assert(pv_adopt(s, NULL) != 0 && pv_adopt(s, "\xff") != 0);
    pv_bounds(s, -1000, -30, 0, 720);
    assert(!pv_adopt(s, "　 "));
    assert(pv_adopt(s, "重复") != 0);
    assert(!pv_name(s, NULL, 512) && !pv_name(s, tiny, 0));
    assert(!pv_name(s, tiny, 6) && tiny[0] == 0 && tiny[6] == 0);
    assert(pv_name(s, tiny, 7) == 6 && !strcmp(tiny, "星月"));
    assert(!pv_rename(s, "  小月  "));
    assert(pv_rename(s, "  ") != 0 && pv_rename(s, "星\n月") != 0);
    assert(pv_name(s, buf, sizeof buf) == 6 && !strcmp(buf, "小月"));
    f = read_frame(s, 1000);
    assert(f.adopted && f.size == 96 && f.y == 624 && f.action == 15);
    pv_event(s, 5);
    pv_event(s, 3);
    f = read_frame(s, 0);
    assert(f.paused && !f.next_ms && f.action == 15);
    pv_event(s, 2);
    assert(read_frame(s, 16).action == 3);
    pv_event(s, 1);
    assert(read_frame(s, 0).action == 4);
    pv_drag(s, -500, 0);
    assert(read_frame(s, 0).action == 5);
    pv_release(s, 1000);
    assert(read_frame(s, 16).action == 6);
    f = read_frame(s, 300);
    assert(f.action == 7 && f.x > -500 && f.x <= -420);
    pv_drag(s, -700, 616);
    pv_release(s, 0);
    f = read_frame(s, 110);
    assert(f.action == 8 && f.y == 624 && f.x == -700);
    pv_event(s, 1);
    assert(read_frame(s, 0).action == 4);
    pv_event(s, 8);
    pv_event(s, 9);
    pv_drag(s, -500, 616);
    pv_release(s, 0);
    assert(read_frame(s, 0).tile == 46);
    f = read_frame(s, UINT32_MAX);
    assert(f.reduced && f.size == 104 && f.y == 616 && !f.next_ms);
    pv_event(s, 11);
    assert(!pv_reply(s, 3, buf, sizeof buf));
    assert(!pv_reply(s, 0, tiny, sizeof tiny));
    for (uint32_t category = 0; category < 3; ++category) {
        char lines[4][512];
        for (int i = 0; i < 4; ++i) {
            uint32_t n = pv_reply(s, category, lines[i], sizeof lines[i]);
            assert(n && n == strlen(lines[i]));
            if (i == 1 || i == 3 || (category == 2 && i == 0)) {
                f = read_frame(s, 0);
                assert(f.action == 15 && f.tile == 95 && !f.next_ms);
            }
            for (int j = 0; j < i; ++j) assert(strcmp(lines[i], lines[j]));
        }
        if (!category) assert(strstr(lines[0], "小月"));
    }
    pv_event(s, 12);
    pv_event(s, 13);
    pv_event(s, 6);
    pv_event(s, 7);
    pv_event(s, 10);
    f = read_frame(s, 0);
    assert(f.y == 624 && !f.paused && !f.reduced && f.next_ms == 250);
    test_motion(s);
    test_inert_pointer(s);
    test_windows(s);
    test_hover_and_manual_overrides(s);
    pv_close(s);
    test_snapshot_limits();
    test_perform();
    test_touches();
    test_inertia();
    test_glide_tail();
    test_wall_interrupts();
    for (uint32_t side = 0; side < 2; ++side) {
        test_transitions(96, side);
        test_transitions(104, side);
    }
    for (size_t i = 0; i < sizeof seen; ++i) assert(seen[i]);
    puts("C ABI v1 + pack API v1 + life API v1 + proactive API v1 OK (39 functions, 6 bubbles, 25 legacy codes, 215 logical tiles, 209 physical tiles)");
    return 0;
}
