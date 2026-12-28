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

static unsigned char seen[239];

static void test_atlas_helpers(void) {
    uint32_t next = 0;
    for (uint32_t tile = 0; tile < 239; ++tile) {
        switch (tile) {
            case 46: assert(pv_physical_tile(tile) == 0); break;
            case 150: case 162: case 174: case 186: case 198: case 210:
                assert(pv_physical_tile(tile) == 94);
                break;
            default: assert(pv_physical_tile(tile) == next); ++next;
        }
        if (tile < 95 || tile > 118)
            assert(pv_touch_event(tile, 0, .5, .44) == 1);
    }
    assert(next == 232);
    assert(pv_physical_tile(239) == UINT32_MAX);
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
    for (uint32_t tile = 223; tile <= 238; ++tile)
        for (uint32_t side = 0; side < 2; ++side)
            for (int y = 0; y < 100; ++y)
                for (int x = 0; x < 100; ++x)
                    assert(pv_touch_event(tile, side, .01 * x, .01 * y) == 1);
    assert(pv_touch_event(95, 1, NAN, .55) == 1);
    assert(pv_touch_event(103, 0, .50, INFINITY) == 1);
    assert(pv_touch_event(111, 0, 1., .60) == 1);
    assert(pv_touch_event(156, 1, .36, .90) == 1);
}

static PvFrame read_frame(void *s, uint32_t ms) {
    PvFrame f;
    static const uint32_t start[] = {0, 0, 4, 8, 18, 25, 30, 34, 42, 47, 55, 63, 71, 79, 87,
                                     95, 103, 111, 119, 127, 135, 151, 163, 175, 187,
                                     199, 211, 223};
    assert(pv_step(s, ms, &f) == 0);
    assert(f.action >= 1 && f.action <= 26);
    if (f.tile >= 223) {
        assert(f.tile < 239 && !f.reduced && f.next_ms && f.next_ms <= 42);
        if (f.tile >= 235) assert(f.action == 6);
        else if (f.tile >= 231) assert(f.action == 15 || f.action == 16);
        else assert(f.action == 1 || f.action == 3 || f.action == 4 ||
               (f.action >= 8 && f.action <= 11) || (f.action >= 15 && f.action <= 19) || f.action >= 22);
    } else {
        assert(f.tile >= start[f.action] && f.tile < start[f.action + 1]);
    }
    assert(f.mood <= 100 && f.facing_left <= 1 && isfinite(f.x) && isfinite(f.y));
    if (f.adopted) seen[f.tile] = 1;
    return f;
}

static void sample(void *s, uint32_t action, int count, uint32_t interval) {
    for (int i = 0; i < count; ++i)
        assert(read_frame(s, i ? interval : 0).action == action);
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
    pv_event(s, 14);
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
            assert(fabs(f.x + 211.457803) < .001 && f.y == 624);
            landing = t;
            break;
        }
        if (f.action == 6) {
            assert(!apex && f.y < prev.y);
        } else if (!apex) {
            assert(f.action == 7 && fabs(f.y - 542.08) < .001 && fabs(f.x + 368.928) < .001);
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
        assert(read_frame(s, 244).action == 6);
        f = read_frame(s, 1);
        assert(f.action == 13 && f.x == edge && f.facing_left == right);
        assert(read_frame(s, 83).y == f.y && read_frame(s, 200).y > f.y);
        f = read_frame(s, 2384);
        assert(f.action == 8 && f.y == 624 && f.x == edge);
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
        sample(s, 13, 8, 84);
        f = read_frame(s, 2745);
        assert(f.action == 13 && f.facing_left == right && f.x == edge && f.y < 624);
        f = read_frame(s, 1);
        assert(f.action == 8 && f.x == edge && f.y == 624);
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
    for (size_t i = 163; i < 231; ++i) assert(seen[i]);
    /* 旧侧坐回复也使用正坐，回复不算单击。 */
    char reply[512];
    assert(pv_reply(s, 0, reply, sizeof reply));
    assert(pv_reply(s, 0, reply, sizeof reply));
    sample(s, 15, 4, 250);
    assert(read_frame(s, 0).mood == mood);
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
    assert(read_frame(s, 183).tile == 230);
    PvFrame f = transition_strip(s, 8, 230, 227);
    assert(f.action == 15 && f.tile == 95 && f.facing_left == left);
    pv_event(s, 4);
    assert(transition_strip(s, 1, 227, 230).tile == 0);
    pv_event(s, 3);
    f = transition_strip(s, 15, 230, 227);
    assert(f.tile == 95);
    for (uint32_t age = 0; f.action != 16;) {
        assert(f.next_ms && age < 60000 && !f.reduced);
        age += f.next_ms;
        f = read_frame(s, f.next_ms);
    }
    assert(transition_strip(s, 16, 223, 226).tile == 103);
    pv_event(s, 3);
    assert(transition_strip(s, 15, 226, 223).tile == 95);

    /* 过渡按下沿用抚摸，不能把刚刚站起的身体判成分区点击。 */
    pv_event(s, 4);
    f = read_frame(s, 100);
    assert(f.tile == 229);
    pv_event(s, 3);
    assert(read_frame(s, 0).tile == f.tile && read_frame(s, 25).tile == 228);
    const uint32_t click = pv_touch_event(f.tile, left, .5, .44);
    assert(click == 1);
    pv_event(s, click);
    assert(read_frame(s, 0).action == 4 && read_frame(s, 699).tile == 24);
    assert(read_frame(s, 1).tile == 230);
    pv_windows(s, NULL, 0);
    assert(!pv_support(s) && read_frame(s, 0).tile == 30);
    pv_drag(s, 420, floor_y);
    assert(read_frame(s, 0).tile == 25);
    pv_release(s, 0);
    assert(read_frame(s, 350).tile == 95);

    /* 折返前后按建议间隔推进，穿过 228 才换朝向。 */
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
            assert(prev.tile == 228 && f.tile == 228);
            ++turns;
        }
        if (prev.tile < 223 && f.tile >= 223)
            assert(prev.tile != 121 && prev.tile != 125 && prev.tile != 126);
    }
    assert(turns == 1 && f.tile == 230 && f.action == 15);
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
    pv_bounds(s, 0, 0, 1200, 720);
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
                assert(f.x >= x && f.x <= 900);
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

static void test_chase(void *s) {
    static const int points[][3] = {
        {0, -264, -32}, {180, -192, -32}, {60, -166, -32},
        {60, -144, -32}, {60, -124, -32},
    };
    pv_event(s, 13);
    const PvFrame start = read_frame(s, 0);
    assert(start.action == 15 && pv_pointer_delay(s) == 180);
    PvFrame f = start;
    for (int i = 0; i < 5; ++i) {
        assert(read_frame(s, (uint32_t)points[i][0]).action == 15);
        pv_pointer(s, start.x + 48 + points[i][1], start.y + 48 + points[i][2], 1);
        f = read_frame(s, 0);
        if (i < 4) assert(f.action == 15 && pv_pointer_delay(s) == 60u);
    }
    assert(f.action == 20 && f.tile == 135 && f.facing_left == 1);
    assert(f.x == start.x && f.y == start.y && pv_pointer_delay(s) == 60);
    double min_x = f.x;
    for (uint32_t ms = 0; ms < 667;) {
        assert(f.action == 20 && f.next_ms > 0 && f.next_ms <= 42);
        assert(f.tile == 135 + ms * 24 / 1000 && f.mood == start.mood);
        assert(f.x <= min_x);
        min_x = f.x;
        ms += f.next_ms;
        f = read_frame(s, f.next_ms);
    }
    assert(fabs(start.x - min_x - 61.6) < 1e-8);
    assert(f.action == 15 && f.x == min_x && f.y == start.y && pv_pointer_delay(s) == 60);
    /* 连续近处轻晃，无离远报文。低位原地伸爪，朝向按最新目标决定。 */
    const int low[] = {120, 108, 96};
    for (int i = 0; i < 3; ++i) {
        assert(read_frame(s, 60).action == 15);
        pv_pointer(s, min_x + 48 + low[i], start.y + 48 + 8, 1);
    }
    for (uint32_t tile = 4; tile < 8; ++tile) {
        f = read_frame(s, tile == 4 ? 0 : 100);
        assert(f.action == 2 && f.tile == tile && f.facing_left == 0 && pv_pointer_delay(s) == 60);
        assert(f.x == min_x && f.y == start.y && f.mood == start.mood);
    }
    assert(read_frame(s, 100).action == 15 && pv_pointer_delay(s) == 60);
    const int wave[] = {-12, -36, -58};
    for (int i = 0; i < 3; ++i) {
        assert(read_frame(s, 60).action == 15);
        pv_pointer(s, min_x + 48 - 120, start.y + 48 + wave[i], 1);
    }
    assert(read_frame(s, 0).action == 20);
    assert(fabs(min_x - read_frame(s, 667).x - 57.6) < 1e-8);
}

/* The same point samples and blank windows as the native reports. */
static PvFrame bait(void *s, PvFrame anchor, int sign, uint32_t dt, int dx, int dy) {
    const double k = anchor.size / 96.;
    read_frame(s, dt);
    pv_pointer(s, anchor.x + (48 + sign * dx) * k, anchor.y + (48 + dy) * k, 1);
    return read_frame(s, 0);
}

static void test_tease(uint32_t size, int sign) {
    void *s = pv_open(":memory:");
    pv_bounds(s, 0, 0, 1000, 720);
    assert(s && pv_adopt(s, "") == 0);
    pv_event(s, size == 96 ? 7 : 8);
    const double k = size / 96.;
    const double cx = 400 + size / 2.;
    const double foot = size * 250. / 256.;
    const PvWindow w[] = {
        {81, sign > 0 ? 120. : cx - 40*k, 300, sign > 0 ? cx + 40*k : 840., 480},
        {82, 36, 540, 964, 680},
    };
    for (int trial = 0; trial < 5; ++trial) {
        pv_windows(s, w, trial < 3 ? 0 : 1);
        pv_drag(s, 400, trial < 3 ? 720 - size : 302 - foot);
        pv_release(s, 0);
        const PvFrame a = read_frame(s, 350);
        assert(a.action == 15 && a.size == size && a.x == 400);
        assert(pv_support(s) == (trial < 3 ? 0u : 81u));
        if (trial == 1) {
            bait(s, a, sign, 0, 152, 8);
            bait(s, a, sign, 60, 168, 8);
            assert(bait(s, a, sign, 60, 152, 8).action == 18);
            const PvFrame f = read_frame(s, 400);
            assert(f.action == 15 && f.y == a.y && sign*(f.x - a.x) >= 48*k);
            continue;
        }
        bait(s, a, sign, 0, 256, -12);
        PvFrame f = bait(s, a, sign, 60, 256, -36);
        assert(f.tile == 231 && pv_pointer_delay(s) == 60);
        if (trial == 0) {
            for (uint32_t i = 1; i < 4; ++i) {
                f = read_frame(s, i == 3 ? 41 : 42);
                assert(f.tile == 231 + i && f.x == a.x && f.y == a.y);
            }
            continue;
        }
        f = bait(s, a, sign, 60, 256, -60);
        assert(f.action == 20 && f.tile == 135 && pv_pointer_delay(s) == 60);
        f = read_frame(s, 375);
        assert(!pv_support(s) && f.action == 20 && a.y - f.y > 80*k);
        if (trial == 2) {
            f = read_frame(s, 292);
            assert(f.action == 15 && fabs(sign*(f.x - a.x) - 193.6*k) < 1e-8);
        } else {
            if (trial == 4) pv_windows(s, w, 2);
            for (uint32_t i = 0; i < 4; ++i) {
                f = read_frame(s, !i ? 167 : (i == 3 ? 41 : 42));
                assert(f.action == 6 && f.tile == 235 + i && !pv_support(s));
            }
            assert(read_frame(s, 42).action == 7);
            f = read_frame(s, 3000);
            assert(f.action == 15 && sign*(f.x - a.x) > 128*k);
            assert(f.y == (trial == 4 ? 540 - foot : 720 - size));
            assert(pv_support(s) == (trial == 4 ? 82u : 0u));
        }
        assert(f.mood == a.mood);
    }
    pv_close(s);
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
    assert(read_frame(s, 250).tile == 113);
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
    assert(read_frame(s, 0).action == 17);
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
    assert(read_frame(s, 0).action == 17);
    PvFrame f = read_frame(s, 1000);
    assert(f.action == 15 && f.next_ms == 200);
    f = read_frame(s, f.next_ms);
    assert(f.action == 21 && f.tile == 151);
    pv_event(s, 15); /* Button-down leave must preserve the raised paw. */
    for (uint32_t tile = 151; tile < 156; ++tile) {
        assert(f.tile == tile && f.next_ms && f.next_ms <= 84);
        f = read_frame(s, f.next_ms);
    }
    assert(f.tile == 156 && f.mood == start.mood);
    pv_event(s, 1);
    f = read_frame(s, 0);
    for (uint32_t tile = 157; tile <= 162; ++tile) {
        assert(f.action == 21 && f.tile == tile && f.mood == start.mood + 5);
        assert(f.next_ms && f.next_ms <= 84);
        pv_event(s, 1); /* A duplicate must neither restart nor reward. */
        f = read_frame(s, f.next_ms);
    }
    assert(f.action == 15 && f.mood == start.mood + 5);

    pv_event(s, 21); /* The menu bypasses the automatic invitation cooldown. */
    assert(read_frame(s, 416).tile == 155);
    assert(read_frame(s, 1).tile == 156);
    f = read_frame(s, 2882);
    assert(f.tile == 156 && f.next_ms == 1);
    f = read_frame(s, f.next_ms);
    for (uint32_t tile = 155; tile >= 151; --tile) {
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
            assert(f.action == code && f.tile == 163 + (code - 22) * 12 + beat);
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
        static const uint32_t still[] = {156, 169, 181, 193, 205, 217};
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

int main(void) {
    char buf[512];
    char tiny[7] = "xxxxxx";
    void *s;
    PvFrame f;
    assert(pv_version() == 1);
    test_atlas_helpers();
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
    test_chase(s);
    test_windows(s);
    test_hover_and_manual_overrides(s);
    pv_close(s);
    test_snapshot_limits();
    test_perform();
    test_touches();
    test_inertia();
    for (uint32_t side = 0; side < 2; ++side) {
        test_transitions(96, side);
        test_transitions(104, side);
        test_tease(96, side ? 1 : -1);
        test_tease(104, side ? 1 : -1);
    }
    for (size_t i = 0; i < sizeof seen; ++i) assert(seen[i]);
    puts("C ABI v1 OK (17 functions, 26 actions, 223 + 16 logical tiles, 232 physical tiles, 12 replies)");
    return 0;
}
