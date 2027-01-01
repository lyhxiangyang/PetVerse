#include "pet_core.h"
#ifdef NDEBUG
#error ABI regressions require active assertions
#endif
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
CHECK_LAYOUT(sizeof(PvFrame) == 56, "PvFrame");
CHECK_LAYOUT(offsetof(PvFrame, action) == 24, "action offset");
CHECK_LAYOUT(offsetof(PvFrame, reduced) == 52, "reduced offset");
CHECK_LAYOUT(sizeof(PvWindow) == 40, "PvWindow layout");
CHECK_LAYOUT(offsetof(PvWindow, left) == 8, "window ID width");
CHECK_LAYOUT(offsetof(PvWindow, bottom) == 32, "bottom offset");

CHECK_LAYOUT(sizeof(PvFrameEx) == 88, "extended frame");
CHECK_LAYOUT(offsetof(PvFrameEx, base) == 0, "base frame prefix");
CHECK_LAYOUT(offsetof(PvFrameEx, physical) == 56, "physical tile");
CHECK_LAYOUT(offsetof(PvFrameEx, clip) == 60, "clip key");
CHECK_LAYOUT(offsetof(PvFrameEx, flags) == 64, "semantic flags");
CHECK_LAYOUT(offsetof(PvFrameEx, zone_set) == 68, "zone set");
CHECK_LAYOUT(offsetof(PvFrameEx, event) == 72, "framework event");
CHECK_LAYOUT(offsetof(PvFrameEx, reserved) == 76, "reserved");
CHECK_LAYOUT(offsetof(PvFrameEx, input_stamp) == 80, "input stamp");
CHECK_LAYOUT(sizeof(PvIdentity) == 88, "identity");
CHECK_LAYOUT(offsetof(PvIdentity, epoch) == 0, "binding epoch");
CHECK_LAYOUT(offsetof(PvIdentity, pack_id) == 8, "pack ID");
CHECK_LAYOUT(offsetof(PvIdentity, instance_id) == 45, "instance ID");
CHECK_LAYOUT(offsetof(PvIdentity, reserved) == 82, "identity tail");
CHECK_LAYOUT(sizeof(PvInstanceRow) == 184, "instance row");
CHECK_LAYOUT(offsetof(PvInstanceRow, flags) == 8, "active");
CHECK_LAYOUT(offsetof(PvInstanceRow, pack_id) == 12, "pack");
CHECK_LAYOUT(offsetof(PvInstanceRow, instance_id) == 49, "instance");
CHECK_LAYOUT(offsetof(PvInstanceRow, nickname) == 86, "nickname");
CHECK_LAYOUT(offsetof(PvInstanceRow, reserved) == 183, "row tail");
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

CHECK_LAYOUT(sizeof(PvEchoState) == 24, "echo state v1");
CHECK_LAYOUT(offsetof(PvEchoState, token) == 0, "echo token");
CHECK_LAYOUT(offsetof(PvEchoState, phase) == 8, "echo phase");
CHECK_LAYOUT(offsetof(PvEchoState, input_count) == 12, "echo input");
CHECK_LAYOUT(offsetof(PvEchoState, replay_count) == 16, "echo replay");
CHECK_LAYOUT(offsetof(PvEchoState, flags) == 20, "echo flags");

/* This exhaustive oracle covers all 232 original tiles with the ledge API off.
 * ledge_test.h checks the separately opted-in clips on both actors. */
static unsigned char seen[232];

static PvPack *bundle;
static const int64_t now_ms = INT64_C(1704099600000);

static void *open_session(const char *path, const PvPack *pack, uint32_t mode) {
    void *s = NULL;
    assert(pv_open_pack_ex(path, pack, mode, &s) == PV_PACK_OK && s);
    return s;
}

static void *open_local(void) {
    void *s = open_session(":memory:", bundle, PV_OPEN_LOCAL);
    assert(!pv_life_sync(s, now_ms, 0, 0));
    return s;
}

static PvIdentity identity(void *s) {
    PvIdentity id;
    memset(&id, 0xff, sizeof id);
    assert(!pv_identity(s, &id));
    for (size_t i = 0; i < sizeof id.reserved; ++i) assert(!id.reserved[i]);
    assert(!id.instance_id[36] && !id.pack_id[36]);
    return id;
}

static uint64_t epoch(void *s) {
    return identity(s).epoch;
}

static void command(void *s, uint32_t kind) {
    assert(pv_command(s, epoch(s), kind) == PV_PACK_OK);
}

static int32_t perform(void *s, uint32_t index) {
    return pv_perform(s, epoch(s), index);
}

static uint32_t reply(void *s, uint32_t category, char *buf, uint32_t size) {
    uint32_t style = 0;
    return pv_reply_ex(s, epoch(s), category, buf, size, &style);
}

static PvFrameEx step_ex(void *s, uint32_t elapsed) {
    PvFrameEx f, again;
    assert(!pv_step_v2(s, elapsed, &f) && !pv_step_v2(s, 0, &again));
    assert(!memcmp(&f, &again, sizeof f) && !f.reserved);
    if (f.base.adopted) {
        assert(f.event && f.input_stamp && f.clip != PV_PACK_NONE);
        assert(f.base.action == f.clip + 1 && f.physical != PV_PACK_NONE);
    } else {
        assert(!f.event && !f.input_stamp && !f.base.action && !f.flags && !f.zone_set);
        assert(f.clip == PV_PACK_NONE && f.physical == PV_PACK_NONE);
    }
    return f;
}

static int32_t tap(void *s, double u, double v) {
    const PvFrameEx f = step_ex(s, 0);
    const uint64_t ticket = pv_probe_touch_v2(s, &f, u, v);
    assert(ticket);
    return pv_commit_touch(s, ticket);
}

static void pat(void *s) {
    assert(tap(s, .50, .22) == PV_EFFECT_HEART);
}

/* This oracle is specific to the artwork under test. Neither the host nor
 * the public API needs the layout or preassigned action numbers. */
static uint32_t expected_cell(uint32_t tile) {
    assert(tile < sizeof seen);
    if (tile == 46) return 0;
    uint32_t cell = tile - (tile > 46 ? 1u : 0u);
    for (uint32_t last = 146; last <= 194; last += 12) {
        if (tile == last) return 94;
        if (tile > last) --cell;
    }
    return cell;
}

static PvFrame read_frame(void *s, uint32_t ms) {
    static const uint32_t start[] = {0, 0, 4, 8, 18, 25, 30, 34, 42, 47, 55, 63, 71, 79, 87,
                                     95, 103, 111, 119, 127, 135, 141, 147, 159, 171,
                                     183, 195, 207};
    const PvFrameEx displayed = step_ex(s, ms);
    const PvFrame f = displayed.base;
    assert(f.adopted && f.action >= 1 && f.action <= 70);
    if (displayed.flags & PV_FLAG_TRANSITION) {
        assert(f.tile >= 207 && f.tile < 215 && !f.reduced && f.next_ms && f.next_ms <= 42);
        assert(f.action == 1 || f.action == 3 || f.action == 4 ||
               (f.action >= 8 && f.action <= 11) || (f.action >= 15 && f.action <= 19) ||
               (f.action >= 22 && f.action <= 34) || (f.action >= 56 && f.action <= 59));
        assert(!displayed.zone_set);
    } else if (f.action > 26) {
        static const struct { uint32_t event, count, tiles[8]; } art[] = {
            {PV_EVT_DRAG_CATCH, 3, {32, 30, 28}},
            {PV_EVT_DRAG_WAIT, 3, {186, 187, 188}},
            {PV_EVT_THROW_UP, 2, {34, 36}},
            {PV_EVT_LAND_HARD, 4, {43, 44, 45, 46}},
            {PV_EVT_LAND_SOFT, 3, {44, 45, 46}},
            {PV_EVT_LEDGE_LOST, 2, {190, 192}},
            {PV_EVT_LAND_PLACE_LEDGE, 4, {213, 214, 0, 46}},
            {PV_EVT_LAND_CATCH_LEDGE, 4, {219, 42, 45, 46}},
            {PV_EVT_RIDE_LEFT, 3, {215, 216, 0}},
            {PV_EVT_RIDE_RIGHT, 3, {215, 216, 0}},
            {PV_EVT_RIDE_UP, 3, {42, 43, 0}},
            {PV_EVT_RIDE_DOWN, 3, {217, 45, 0}},
            {PV_EVT_RIDE_STOP, 3, {218, 44, 0}},
            {PV_EVT_DRAG_SWING, 3, {220, 25, 221}},
            {PV_EVT_ECHO_FIRST, 3, {222, 225, 95}},
            {PV_EVT_ECHO_SECOND, 3, {223, 225, 95}},
            {PV_EVT_ECHO_THIRD, 3, {224, 225, 95}},
            {PV_EVT_AIR_RISE, 2, {221, 226}},
            {PV_EVT_DRAG_UNHOOK, 3, {186, 34, 25}},
            {PV_EVT_DRAG_LIFT, 2, {32, 25}},
            {PV_EVT_PLACE_SIDE, 2, {220, 25}},
            {PV_EVT_PLACE_TOP, 2, {25, 186}},
            {PV_EVT_THROW_LEVEL, 2, {221, 187}},
            {PV_EVT_THROW_DOWN, 2, {30, 32}},
            {PV_EVT_AIR_APEX, 3, {33, 34, 36}},
            {PV_EVT_AIR_CEILING, 2, {230, 30}},
            {PV_EVT_AIR_WALL_UP, 2, {186, 187}},
            {PV_EVT_AIR_WALL_DOWN, 2, {32, 229}},
            {PV_EVT_EDGE_HANG_DROP, 2, {186, 32}},
            {PV_EVT_LAND_ENTRY, 4, {42, 45, 0, 46}},
            {PV_EVT_LAND_CLIMB, 4, {218, 44, 0, 46}},
            {PV_EVT_LAND_GLIDE, 4, {231, 42, 45, 46}},
            {PV_EVT_LAND_THROW, 4, {43, 217, 45, 46}},
            {PV_EVT_LEDGE_BLOCKED, 2, {230, 32}},
            {PV_EVT_LEDGE_ADJUST, 3, {217, 45, 0}},
            {PV_EVT_TRAVEL_TURN, 2, {0, 217}},
            {PV_EVT_CHAT_OPEN, 3, {112, 114, 95}},
            {PV_EVT_INVITE_TIMEOUT, 2, {100, 95}},
            {PV_EVT_ROAM_FLY_READY, 8, {211, 212, 213, 214, 0, 42, 43, 217}},
            {PV_EVT_ROAM_FLY_UP, 3, {226, 227, 228}},
            {PV_EVT_ROAM_FLY_DOWN, 2, {36, 229}},
            {PV_EVT_ROAM_HOP_READY, 8, {211, 212, 213, 214, 0, 42, 43, 44}},
            {PV_EVT_ROAM_HOP_UP, 2, {226, 228}},
            {PV_EVT_ROAM_HOP_DOWN, 2, {229, 32}},
        };
        CHECK_LAYOUT(sizeof art / sizeof art[0] == 70 - 26, "Starmoon extension clips");
        const uint32_t k = f.action - 27;
        assert(art[k].event == displayed.event);
        uint32_t i = 0;
        while (i < art[k].count && f.tile != art[k].tiles[i]) ++i;
        assert(i < art[k].count);
    } else if (f.reduced && f.action == 21) {
        assert(f.tile == 140);
    } else {
        assert(f.tile >= start[f.action] && f.tile < start[f.action + 1]);
    }
    assert(f.mood <= 100 && f.facing_left <= 1 && isfinite(f.x) && isfinite(f.y));
    assert(displayed.physical == expected_cell(f.tile));
    /* Placement and both preparation clips reuse transition cells as ordinary art. */
    if (f.action != 33 && f.action != 65 && f.action != 68)
        assert(!!(displayed.flags & PV_FLAG_TRANSITION) == (f.tile >= 207 && f.tile < 215));
    seen[f.tile] = 1;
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
        const int caught = grip.action == 53 && t < 170;
        assert(f.action == (caught ? 53u : 13u) && f.x == grip.x && f.facing_left == grip.facing_left);
        assert(f.y < floor_y && f.next_ms > 0);
        if (caught) {
            assert(f.y == grip.y && f.tile == (t < 80 ? 186u : 187u));
            assert(f.next_ms == (t < 80 ? 80u : 170u) - t);
        } else if (t < 200) assert(f.y == grip.y && f.tile == 79 && f.next_ms == 200 - t);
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
        if (!caught && (f.tile - 79) % 4) assert(f.next_ms <= 16);
        if (t == duration - 1) assert(f.next_ms == 1);
        const double previous = f.y;
        f = read_frame(s, 1);
        assert(f.y >= previous);
    }
    assert((quick_end - quick_start) / 490 >= 1.35 * (floor_y - last_start) / 400);
    assert(f.action == 57 && f.x == grip.x && f.y == floor_y);
}

static void test_wall_interrupts(void) {
    void *s = open_local();
    assert(s && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, PV_CMD_SIZE_104); /* 104 points */
    for (int right = 0; right < 2; ++right) {
        const double edge = right ? 896 : 0;
        const double sign = right ? 1 : -1;
        pv_drag(s, edge - sign * 100, 400);
        pv_release_2d(s, sign * 640, -640);
        assert(read_frame(s, 241).action == 44);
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
            assert(!pv_step_v2(s, 2000 + age, &displayed));
            const PvFrame before = displayed.base;
            assert(before.action == 13 && displayed.flags == PV_FLAG_EDGE);
            assert(!pv_probe_touch_v2(s, &displayed, .43, .42));
            assert(perform(s, 0) == PV_PACK_REJECTED);
            if (!event) {
                pv_drag(s, before.x, before.y);
                const PvFrame held = read_frame(s, 0);
                assert(held.action == 45 && held.y == before.y && held.x == before.x);
                assert(read_frame(s, 3000).action == 5);
                continue;
            }
            command(s, event == 1 ? PV_CMD_PAUSE : PV_CMD_REDUCE);
            const PvFrame drop = read_frame(s, 0);
            assert(drop.action == 6 && drop.y == before.y && drop.x == before.x);
            const PvFrame rest = read_frame(s, 4500);
            assert(rest.action == 15 && rest.y == 616 && rest.x == before.x);
            command(s, event == 1 ? PV_CMD_RESUME : PV_CMD_NORMAL);
        }
    }
    pv_close(s);
}

/* Exercise the linked core on a negative-origin desktop. No host-side physics
 * or test-only hooks. Every real tile must cross the C boundary. */
static void stationary_catalog(void) {
    void *s = open_local();
    assert(!pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    /* Keep one adoption. Four Play rotations are guaranteed by 120
     * opportunities, including the 24-miss guard and tied intents. */
    uint32_t mask = 0;
    for (int i = 0; i < 120; ++i) {
        command(s, PV_CMD_RECOVER);
        PvFrame f = read_frame(s, 3000);
        const uint32_t event = step_ex(s, 0).event;
        assert(event >= PV_EVT_IDLE_LOOK && event <= PV_EVT_IDLE_SURPRISE);
        mask |= 1u << (event - PV_EVT_IDLE_LOOK);
        do {
            assert(f.next_ms && f.next_ms <= 250 && f.y == 624);
            f = read_frame(s, f.next_ms);
        } while (step_ex(s, 0).event == event);
    }
    assert(mask == 0x1ff);
    pv_close(s);
}

static void test_motion(void *s) {
    PvFrame f;
    command(s, PV_CMD_STAND);
    assert(read_frame(s, 167).tile == 0);
    sample(s, 1, 4, 250);
    command(s, PV_CMD_SIT);
    assert(read_frame(s, 167).tile == 95);
    sample(s, 15, 8, 250);
    command(s, PV_CMD_RECOVER); /* Start the gate away from the next autonomous decision. */
    command(s, PV_CMD_ENTER);
    assert(read_frame(s, 199).action == 15);
    assert(read_frame(s, 1).action == 17);
    sample(s, 17, 8, 125);
    command(s, PV_CMD_LEAVE);
    assert(read_frame(s, 125).action == 15);
    command(s, PV_CMD_RUN);
    read_frame(s, 32);
    sample(s, 18, 8, 42);
    command(s, PV_CMD_WALK);
    read_frame(s, 42);
    sample(s, 3, 10, 42);
    pat(s);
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
        if (f.action == 58) break;
    }
    sample(s, 58, 9, 42);

    pv_drag(s, -500, 624);
    pv_release_2d(s, 640, -640);
    pv_release_2d(s, -640, 640); /* A second up event cannot redirect a throw. */
    f = read_frame(s, 0);
    uint32_t apex = 0, landing = 0;
    for (uint32_t t = 1; t <= 1500; ++t) {
        const PvFrame prev = f;
        f = read_frame(s, 1);
        assert(f.x >= prev.x && f.x <= -100 && !f.facing_left);
        if (f.action == 58) {
            assert(fabs(f.x + 229.025473) < .001 && f.y == 624);
            landing = t;
            break;
        }
        if (t < 320) {
            assert(!apex && f.y < prev.y);
            assert(f.action == (t < 64 ? 29u : 44u));
            if (t < 64) assert(f.tile == (t < 32 ? 34u : 36u));
            else if (t < 250) assert(f.tile == (t < 120 ? 221u : 226u));
        } else if (!apex) {
            assert(f.action == 51 && fabs(f.y - 542.08) < .001 && fabs(f.x + 375.946441) < .001);
            apex = t;
        } else {
            const double speed = (f.y - prev.y) * 1000 / 80;
            assert(f.action == (t < apex + 167 ? 51u : 7u) && speed >= 0 && speed <= 2.4);
            if (t > apex + 200) assert(fabs(speed - 2.2) < 1e-8);
        }
    }
    assert(apex == 320 && landing >= apex + 560 && landing <= apex + 570);
    for (uint32_t right = 0; right < 2; ++right) {
        const double edge = right ? -96 : -1000;
        const double sign = right ? 1 : -1;
        pv_drag(s, edge - sign * 100, 400);
        pv_release_2d(s, sign * 640, -640);
        assert(read_frame(s, 252).action == 44);
        f = read_frame(s, 1);
        assert(f.action == 53 && f.x == edge && f.facing_left == right);
        check_wall(s, f, 2530, 8);
    }

    pv_drag(s, -500, -22);
    pv_release_2d(s, 0, -640);
    assert(read_frame(s, 100).tile == 230);
    pv_drag(s, -500, 574);
    pv_release_2d(s, 0, 0);
    assert(read_frame(s, 250).tile == 43);
    pv_drag(s, -995, -25);
    pv_cancel_drag(s);
    assert(read_frame(s, 0).action == 6);
    pv_drag(s, -995, -25);
    pv_release_2d(s, 0, 0);
    assert(read_frame(s, 0).action == 48 && read_frame(s, 60).tile == 186);
    assert(read_frame(s, 65).tile == 87);
    for (uint32_t tile = 88; tile <= 94; ++tile)
        assert(read_frame(s, read_frame(s, 0).next_ms).tile == tile);
    f = read_frame(s, 2832);
    assert(f.action == 14 && f.y == -30 && f.x == -995);
    assert(read_frame(s, 1).action == 55);

    for (uint32_t right = 0; right < 2; ++right) {
        const double edge = right ? -96 : -1000;
        pv_drag(s, edge + (right ? -5 : 5), 224);
        pv_release_2d(s, 20, 10);
        assert(read_frame(s, 0).action == 47 && read_frame(s, 60).tile == 25);
        assert(read_frame(s, 65).tile == 71 && read_frame(s, 125).tile == 72);
        sample(s, 12, 7, 250);
        f = read_frame(s, 250);
        assert(f.action == 13 && f.facing_left == right && f.x == edge && f.y == 224);
        check_wall(s, f, 3020, 10);
    }

    /* Follow advertised wakeups. Six intents cover nine stationary clips. */
    command(s, PV_CMD_RECOVER);
    f = read_frame(s, 0);
    for (uint32_t t = 0; t < 240000;) {
        assert(f.next_ms && f.next_ms <= 250);
        t += f.next_ms;
        f = read_frame(s, f.next_ms);
        assert(f.y == 624 && f.action != 3 && f.action != 18 && f.action != 20 && f.action != 21);
    }
    /* The framework greeting uses a short reaction and never earns a pat reward. */
    char message[512];
    assert(reply(s, 0, message, sizeof message));
    assert(reply(s, 0, message, sizeof message));
    assert(step_ex(s, 0).event == PV_EVT_CHAT_GREET);
    read_frame(s, 1000);
    sample(s, 15, 4, 250);
    assert(read_frame(s, 0).mood == mood);
    /* Keep the original placement trace and its independent reward clock. */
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
    void *s = open_local();
    assert(s && !pv_adopt(s, "星月"));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, size == 96 ? PV_CMD_SIZE_96 : PV_CMD_SIZE_104);
    pv_drag(s, left ? 1000 - size : 0, 200);
    pv_release_2d(s, 0, 0);
    assert(read_frame(s, 0).facing_left == left);
    pv_windows(s, &perch, 1);
    pv_drag(s, 420, perch.top - size * 250.0 / 256);
    pv_release_2d(s, 0, 0);
    assert(pv_support(s) == perch.id && read_frame(s, 0).tile == 213);
    assert(!(step_ex(s, 0).flags & PV_FLAG_TRANSITION));
    assert(read_frame(s, 70).tile == 214 && !(step_ex(s, 0).flags & PV_FLAG_TRANSITION));
    assert(read_frame(s, 55).tile == 0 && read_frame(s, 58).tile == 214);
    assert(step_ex(s, 0).flags & PV_FLAG_TRANSITION);
    PvFrame f = transition_strip(s, 33, 214, 211);
    assert(f.action == 15 && f.tile == 95 && f.facing_left == left);
    command(s, PV_CMD_STAND);
    assert(transition_strip(s, 1, 211, 214).tile == 0);
    command(s, PV_CMD_SIT);
    f = transition_strip(s, 15, 214, 211);
    assert(f.tile == 95);
    for (uint32_t age = 0; f.action != 16;) {
        assert(f.next_ms && age < 60000 && !f.reduced);
        age += f.next_ms;
        f = read_frame(s, f.next_ms);
    }
    assert(transition_strip(s, 16, 207, 210).tile == 103);
    command(s, PV_CMD_SIT);
    assert(transition_strip(s, 15, 210, 207).tile == 95);

    /* 过渡按下沿用抚摸，不能把刚刚站起的身体判成分区点击。 */
    command(s, PV_CMD_STAND);
    f = read_frame(s, 100);
    assert(f.tile == 213);
    command(s, PV_CMD_SIT);
    assert(read_frame(s, 0).tile == f.tile && read_frame(s, 25).tile == 212);
    assert(tap(s, .5, .44) == PV_EFFECT_HEART);
    assert(read_frame(s, 0).action == 4 && read_frame(s, 699).tile == 24);
    assert(read_frame(s, 1).tile == 214);
    pv_windows(s, NULL, 0);
    assert(!pv_support(s) && read_frame(s, 0).tile == 190);
    pv_drag(s, 420, floor_y);
    assert(read_frame(s, 0).action == 27 && read_frame(s, 160).action == 5);
    pv_release_2d(s, 0, 0);
    assert(read_frame(s, 350).tile == 95);

    /* 折返前后按建议间隔推进，穿过 212 才换朝向。 */
    const double speed = size * 5.0 / 6 * 2.5;
    const double x = left ? .6 * speed : 1000 - size - .6 * speed;
    pv_drag(s, x, floor_y);
    pv_release_2d(s, 0, 0);
    assert(read_frame(s, 350).tile == 95);
    command(s, PV_CMD_RUN);
    f = read_frame(s, 0);
    uint32_t turns = 0;
    for (uint32_t age = 0; age < 1000;) {
        const PvFrame prev = f;
        assert((prev.action == 18 || prev.action == 62) && prev.next_ms && prev.next_ms <= 16);
        age += prev.next_ms;
        f = read_frame(s, prev.next_ms);
        const double dx = speed * (.6 - fabs(.6 - age * .001));
        assert(age <= 1000 && fabs(f.x - (left ? x - dx : x + dx)) < 1e-8);
        if (prev.facing_left != f.facing_left) {
            assert(prev.tile == 212 && f.tile == 212);
            ++turns;
        }
        if (prev.tile < 207 && f.tile >= 207 && f.tile < 215)
            assert(prev.tile != 121 && prev.tile != 125 && prev.tile != 126);
    }
    assert(turns == 1 && f.tile == 214 && f.action == 15);
    command(s, PV_CMD_REDUCE);
    command(s, PV_CMD_PAUSE);
    f = read_frame(s, 0);
    assert(f.tile == 95 && !f.next_ms);
    command(s, PV_CMD_NORMAL);
    command(s, PV_CMD_RESUME);
    assert(read_frame(s, 0).tile == 95);
    pv_close(s);
}

static void test_inertia(void) {
    static const double speeds[] = {320, 480, 640, 800, 1100, 1600, 2400, 3500};
    void *s = open_local();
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
            for (int t = 0; t < 5000 && f.action != 58; ++t) {
                const double x = f.x;
                f = read_frame(s, 1);
                assert(f.x >= x && f.x <= 1404);
                if (y - f.y > rise) rise = y - f.y;
            }
            assert(f.action == 58 && f.y == 624);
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
    void *s = open_local();
    assert(s && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 3000, 720);
    for (uint32_t large = 0; large <= 1; ++large) {
        command(s, large ? PV_CMD_SIZE_104 : PV_CMD_SIZE_96);
        const uint32_t end = large ? 2760u : 3011u;
        for (int sign = -1; sign <= 1; sign += 2) {
            pv_drag(s, 1200, 250);
            pv_release_2d(s, sign * 640., -640.);
            double x = 1200, tail = 0, quarter = 0;
            for (uint32_t t = 1; t <= end; ++t) {
                const PvFrame f = read_frame(s, 1);
                assert((f.x - x) * sign > 0);
                assert(t == end ? f.action == 58 : t < 64 ? f.action == 29 : (f.action == 44 || f.action == 51 || f.action == 7));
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
    void *s = open_local();
    assert(s && !pv_adopt(s, "星月"));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, PV_CMD_RECOVER);
    const PvFrame start = read_frame(s, 0);
    static const double points[][2] = {{.50, .44}, {.50, .74}, {.18, .59}, {.36, .89}};
    for (uint32_t i = 0; i < 4; ++i) {
        command(s, PV_CMD_RECOVER);
        const double x = start.facing_left ? 1 - points[i][0] : points[i][0];
        assert(tap(s, x, points[i][1]) == (i ? PV_EFFECT_NONE : PV_EFFECT_SPARK));
        assert(step_ex(s, 0).event == PV_EVT_TOUCH_PART);
        PvFrame f = read_frame(s, 0);
        assert(f.action == actions[i]);
        assert(f.mood == start.mood + 5 && f.x == start.x && f.y == start.y);
    }
    for (uint32_t tile = 4; tile <= 7; ++tile) {
        const PvFrame f = read_frame(s, tile == 4 ? 0 : 100);
        assert(f.action == 2 && f.tile == tile && f.next_ms == 100);
    }
    assert(read_frame(s, 100).action == 15);
    command(s, PV_CMD_PAUSE);
    command(s, PV_CMD_REDUCE);
    assert(read_frame(s, 4600).mood == start.mood + 5);
    assert(tap(s, .36, .89) == PV_EFFECT_NONE);
    assert(read_frame(s, 0).tile == 6 && read_frame(s, 399).tile == 6);
    const PvFrame end = read_frame(s, 1);
    assert(end.mood == start.mood + 10 && !end.next_ms && end.action == 15);
    pv_close(s);
}

static void test_inert_probes(void *s) {
    command(s, PV_CMD_RECOVER);
    const PvFrame initial = read_frame(s, 0);
    for (uint32_t i = 0; i < 48; ++i) {
        const PvFrameEx f0 = step_ex(s, 0);
        assert(!pv_probe_touch_v2(s, &f0, i % 2 ? 1.25 : -.5, .5));
        assert(!pv_probe_touch_v2(s, &f0, NAN, INFINITY));
        assert(!pv_probe_intent(s, &f0, PV_INTENT_ACCEPT));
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
    assert(!pv_support(s) && read_frame(s, 0).action == 32);
    assert(read_frame(s, 40).tile == 192 && read_frame(s, 40).action == 6);
    assert(read_frame(s, 86).tile == 33 && read_frame(s, 1).action == 7);
    f = read_frame(s, 1833);
    assert(pv_support(s) == 1 && f.y == 600 - 250 * f.size / 256);
    pv_windows(s, NULL, 0);
    assert(!pv_support(s) && read_frame(s, 1000).y == 624);
}

static void test_snapshot_limits(void) {
    PvWindow many[257] = {{0, 0, 0, 0, 0}};
    const PvWindow perch = {77, 100, 320, 880, 660};
    const double y = 320 - 96 * 250.0 / 256;
    void *s = open_local();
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
    command(s, PV_CMD_ENTER);
    assert(read_frame(s, 450).tile == 113);
    command(s, PV_CMD_LEAVE);
    command(s, PV_CMD_ENTER);
    assert(read_frame(s, 250).tile == 115); /* no restart */
    command(s, PV_CMD_RUN);
    PvFrame f = read_frame(s, 400);
    assert(f.action == 18 && fabs(f.x - start.x) == 80 && f.mood == start.mood);
    command(s, PV_CMD_WALK);
    const double x = f.x;
    f = read_frame(s, 500);
    assert(f.action == 3 && fabs(f.x - x) == 40);
    command(s, PV_CMD_SIT);
    command(s, PV_CMD_LEAVE);
    command(s, PV_CMD_ENTER);
    assert(read_frame(s, 0).action == 15); /* within cooldown */
    command(s, PV_CMD_LEAVE);
    f = read_frame(s, 6000);
    command(s, PV_CMD_ENTER);
    assert(read_frame(s, 200).action == 17);
    command(s, PV_CMD_OPEN_CHAT);
    assert(read_frame(s, 0).action == 63);
    assert(!read_frame(s, 740).next_ms);
    command(s, PV_CMD_CLOSE_CHAT);
    command(s, PV_CMD_LEAVE);
    assert(read_frame(s, 280000).x == f.x); /* manual requests preserved quiet time */
    assert(read_frame(s, 0).mood == start.mood);
}

static void test_perform(void) {
    void *s = open_local();
    assert(s && !pv_adopt(s, "星月"));
    pv_bounds(s, -1000, -30, 0, 720);
    command(s, PV_CMD_RECOVER);
    const PvFrame start = read_frame(s, 0);
    for (uint32_t code = 17; code <= 31; ++code) {
        assert(pv_command(s, epoch(s), code) == PV_PACK_INVALID_ARG);
        assert(read_frame(s, 0).action == 15);
    }
    command(s, PV_CMD_ENTER);
    PvFrame f = read_frame(s, 0);
    assert(f.action == 15 && f.next_ms == 200);
    assert(read_frame(s, 199).next_ms == 1);
    assert(read_frame(s, 1).action == 17);
    f = read_frame(s, 1000);
    assert(f.action == 20 && f.tile == 135);
    command(s, PV_CMD_LEAVE); /* Button-down leave must preserve the raised paw. */
    for (uint32_t tile = 135; tile < 140; ++tile) {
        assert(f.tile == tile && f.next_ms && f.next_ms <= 84);
        f = read_frame(s, f.next_ms);
    }
    assert(f.tile == 140 && f.mood == start.mood);
    assert(tap(s, .5, .5) == PV_EFFECT_NONE);
    f = read_frame(s, 0);
    for (uint32_t tile = 141; tile <= 146; ++tile) {
        assert(f.action == 21 && f.tile == tile && f.mood == start.mood + 5);
        assert(f.next_ms && f.next_ms <= 84);
        const PvFrameEx hit = step_ex(s, 0);
        assert(!pv_probe_touch_v2(s, &hit, .5, .5)); /* no restart or reward */
        f = read_frame(s, f.next_ms);
    }
    assert(f.action == 15 && f.mood == start.mood + 5);

    assert(!perform(s, 0)); /* The menu bypasses the automatic invitation cooldown. */
    assert(read_frame(s, 416).tile == 139);
    assert(read_frame(s, 1).tile == 140);
    f = read_frame(s, 2882);
    assert(f.tile == 140 && f.next_ms == 1);
    f = read_frame(s, f.next_ms);
    for (uint32_t tile = 139; tile >= 135; --tile) {
        assert(f.action == 20 && f.tile == tile && f.next_ms && f.next_ms <= 84);
        f = read_frame(s, f.next_ms);
    }
    assert(f.action == 64 && f.next_ms == 145 && f.mood == start.mood + 5);
    assert(read_frame(s, 145).tile == 95);
    f = read_frame(s, 305);
    assert(f.action == 15 && f.mood == start.mood + 5);

    static const uint32_t clips[] = {20, 22, 23, 24, 25, 26};
    static const uint32_t duration[] = {2800, 1500, 1500, 1500, 1000, 1000};
    for (uint32_t index = 1; index < 6; ++index) {
        assert(!perform(s, index));
        assert(step_ex(s, 0).event == PV_EVT_MANUAL);
        command(s, PV_CMD_ENTER);
        command(s, PV_CMD_LEAVE);
        f = read_frame(s, 0);
        uint32_t elapsed = 0;
        for (uint32_t beat = 0; beat < 12; ++beat) {
            assert(f.action == clips[index] && f.tile == 147 + (index - 1) * 12 + beat);
            assert(f.next_ms && f.next_ms <= 125);
            assert(f.x == start.x && f.y == start.y && f.facing_left == start.facing_left);
            elapsed += f.next_ms;
            f = read_frame(s, f.next_ms);
        }
        assert(f.action == 15 && elapsed == duration[index]);
    }

    command(s, PV_CMD_PAUSE);
    command(s, PV_CMD_REDUCE);
    for (uint32_t index = 0; index < 6; ++index) {
        static const uint32_t still[] = {140, 153, 165, 177, 189, 201};
        assert(!perform(s, index));
        assert(step_ex(s, 0).event == (index ? PV_EVT_MANUAL : PV_EVT_INVITE_OFFER));
        f = read_frame(s, 0);
        uint32_t elapsed = 0;
        while (f.action == clips[index]) {
            assert(f.tile == still[index] && f.next_ms && f.next_ms <= 250);
            assert(f.reduced && f.paused);
            elapsed += f.next_ms;
            assert(elapsed <= 2800);
            f = read_frame(s, f.next_ms);
        }
        assert(elapsed == duration[index]);
        if (!index) {
            assert(f.action == 64 && f.tile == 95 && f.reduced);
            f = read_frame(s, 450);
        }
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
    assert(pack && !error[0] && info->schema == (strstr(path, "fixtures/") ? 6u : PV_PACK_SCHEMA));
    memset(bytes, 0, n);
    return pack;
}

static uint32_t capability(const PvPack *p, uint32_t event) {
    uint32_t result = UINT32_MAX;
    assert(pv_pack_capability(p, event, &result) == 0 && result <= PV_CAP_SAFE_POSE);
    return result;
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
    void *bad_ctx = &info;
    assert(pv_open_pack_ex(":memory:", NULL, PV_OPEN_LOCAL, &bad_ctx) == PV_PACK_INVALID_ARG && !bad_ctx);
    assert(pv_open_pack_ex(NULL, bundle, PV_OPEN_LOCAL, &bad_ctx) == PV_PACK_INVALID_ARG && !bad_ctx);
    assert(pv_open_pack_ex("", bundle, PV_OPEN_LOCAL, &bad_ctx) == PV_PACK_INVALID_ARG && !bad_ctx);
    assert(pv_open_pack_ex("\xff", bundle, PV_OPEN_LOCAL, &bad_ctx) == PV_PACK_INVALID_ARG && !bad_ctx);
    assert(pv_open_pack_ex(":memory:", bundle, 0, &bad_ctx) == PV_PACK_INVALID_ARG && !bad_ctx);
    assert(pv_open_pack_ex(":memory:", bundle, PV_OPEN_LOCAL, NULL) == PV_PACK_INVALID_ARG);
    const uint8_t old[] = "{\"schema\":3}";
    assert(pv_pack_create(old, sizeof old - 1, &pack, &info, NULL, 0) == PV_PACK_BAD_SCHEMA);
    const uint8_t v4[] = "{\"schema\":4}";
    assert(pv_pack_create(v4, sizeof v4 - 1, &pack, &info, NULL, 0) == PV_PACK_BAD_SCHEMA);
    const uint8_t v5[] = "{\"schema\":5}";
    assert(pv_pack_create(v5, sizeof v5 - 1, &pack, &info, NULL, 0) == PV_PACK_BAD_SCHEMA);
    uint32_t kind = UINT32_MAX;
    assert(pv_pack_capability(bundle, PV_EVT_NONE, &kind) == PV_PACK_INVALID_ARG && !kind);
    assert(pv_pack_capability(bundle, 1129, &kind) == PV_PACK_INVALID_ARG && !kind);
    assert(pv_pack_capability(NULL, PV_EVT_POSE_BASE, &kind) == PV_PACK_INVALID_ARG && !kind);
    assert(pv_pack_capability(bundle, PV_EVT_POSE_BASE, NULL) == PV_PACK_INVALID_ARG);
    assert(capability(bundle, PV_EVT_POSE_BASE) == PV_CAP_DIRECT);
    assert(capability(bundle, PV_EVT_AIR_RISE) == PV_CAP_DIRECT);
    assert(capability(bundle, PV_EVT_INVITE_OFFER) == PV_CAP_DIRECT);
    assert(capability(bundle, PV_EVT_INVITE_HIT) == PV_CAP_DIRECT);
    assert(capability(bundle, PV_EVT_MANUAL) == PV_CAP_DIRECT);
    assert(capability(bundle, PV_EVT_TOUCH_PART) == PV_CAP_DIRECT);
    assert(!pv_pack_text(bundle, PV_TEXT_MENU_LABEL, 0, err, sizeof err));
    assert(pv_pack_text(bundle, PV_TEXT_MENU_LABEL, 1, err, sizeof err));
    assert(!pv_pack_uses_tile(NULL, 0));
    assert(!pv_pack_text(NULL, PV_TEXT_ID, 0, err, sizeof err));
    assert(pv_step_v2(NULL, 0, NULL) < 0 && pv_perform(NULL, 0, 0) < 0);
    assert(!pv_probe_touch_v2(NULL, NULL, 0, 0) && pv_commit_touch(NULL, 0) < 0);
    pv_cancel_touch(NULL, 0);
    pv_pack_close(NULL);

    /* Unused map entries do not require opaque padding. The three set bits
     * come from frames, reduced and path, respectively, after remapping. */
    const uint8_t sparse[] =
        "{\"schema\":6,\"packId\":\"00000000-0000-4000-8000-000000000001\",\"version\":\"1.0.0\","
        "\"displayName\":\"A\",\"defaultName\":\"B\","
        "\"cell\":32,\"columns\":3,\"rows\":2,\"baseline\":28,"
        "\"sha256\":{\"atlas.png\":\"0000000000000000000000000000000000000000000000000000000000000000\","
        "\"portrait.png\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"},"
        "\"cellMap\":[5,0,2,4,5],"
        "\"actions\":[{\"id\":\"rest\",\"frames\":[0,4],\"fps\":2,\"loop\":true,\"reduced\":2}],"
        "\"events\":{\"pose.base\":\"rest\"},"
        "\"transitions\":{\"path\":[3],\"poses\":{\"front\":0}}}";
    assert(!pv_pack_create(sparse, sizeof sparse - 1, &pack, &info, NULL, 0));
    assert(pack && info.physical_count == 6 && info.logical_count == 5);
    for (uint32_t i = 0; i <= 6; ++i)
        assert(pv_pack_uses_tile(pack, i) == (uint32_t)(i == 2 || i == 4 || i == 5));
    assert(!pv_pack_uses_tile(pack, UINT32_MAX));
    assert(capability(pack, PV_EVT_TOUCH_PAT) == PV_CAP_NONE);
    assert(capability(pack, PV_EVT_DRAG_HOLD) == PV_CAP_SAFE_POSE);
    assert(capability(pack, PV_EVT_LAND_HARD) == PV_CAP_SAFE_POSE);
    void *s = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    pv_pack_close(pack);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, PV_CMD_RECOVER);
    const PvFrameEx sparse_frame = step_ex(s, 0);
    assert(sparse_frame.physical == 5 && !(sparse_frame.flags & (PV_FLAG_TAPPABLE | PV_FLAG_CAN_PAT)));
    assert(!pv_probe_touch_v2(s, &sparse_frame, .4, .4));
    assert(!pv_probe_intent(s, &sparse_frame, PV_INTENT_PAT));
    assert(perform(s, 0) == PV_PACK_INVALID_ARG);
    assert(step_ex(s, 0).base.mood == 65);
    command(s, PV_CMD_REDUCE);
    assert(step_ex(s, 0).physical == 2);
    pv_close(s);
}

static void test_program(void *s, uint32_t flash) {
    const uint32_t tiles[][4] = {{4, 1, 5, 0}, {6, 1, 8, 6}};
    const uint32_t ms[][4] = {{60, 120, 140, 80}, {70, 130, 90, 110}};
    const uint32_t clip = flash ? 3u : 1u;
    for (uint32_t i = 0; i < 4; ++i) {
        PvFrameEx f = step_ex(s, i ? 1 : 0);
        assert(f.clip == clip && f.base.action == 1 + clip);
        assert(f.physical == tiles[flash][i] && f.base.next_ms == ms[flash][i]);
        f = step_ex(s, ms[flash][i] - 1);
        assert(f.clip == clip && f.base.next_ms == 1 && f.base.tile == tiles[flash][i]);
    }
    const PvFrameEx end = step_ex(s, 1);
    assert(end.clip == 0 && end.physical == 0 && (end.flags & PV_FLAG_IDLE));
}

/* A report must preserve the first two starts in order. Observe the third
 * unconditionally, on the very same clock, even if both clips already ran. */
static void grid_autonomy(const PvPack *pack, uint32_t extended) {
    void *s = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, PV_CMD_RECOVER);
    const PvFrameEx start = step_ex(s, 0);
    uint32_t coverage[3] = {0}, count = 0, mask = 0, previous = 0;
    for (uint32_t t = 100; t <= 60000 && count < 3; t += 100) {
        const PvFrameEx f = step_ex(s, 100);
        assert(f.base.x == start.base.x && f.base.y == start.base.y && f.base.mood == start.base.mood);
        assert((f.flags & PV_FLAG_IDLE) || f.event == PV_EVT_IDLE_LOOK ||
               (extended && f.event == PV_EVT_IDLE_PLAY));
        if (!(f.flags & PV_FLAG_IDLE) && f.event != previous) {
            assert(f.clip == (f.event == PV_EVT_IDLE_LOOK ? 2u : 3u));
            coverage[count++] = f.clip;
            mask |= 1u << f.clip;
            assert((count <= 2) == (t <= 25000));
        }
        if (t == 25000) assert(count == 2);
        previous = f.event;
    }
    assert(count == 3 && mask == (extended ? 12u : 4u));
    assert(!extended || coverage[0] != coverage[1] || coverage[1] != coverage[2]);
    pv_close(s);
}

static void test_grid(const char *path, uint32_t extended) {
    PvPackInfo info;
    PvPack *pack = load_manifest(path, &info);
    grid_autonomy(pack, extended);
    assert(info.cell == 128 && info.baseline == 112 && info.columns == 3 && info.rows == 2 + extended);
    assert(info.menu_count == 1 + extended && info.zone_count == 1);
    assert(info.clip_count == 4 + 2 * extended && info.logical_count == info.physical_count);
    for (uint32_t i = 0; i < info.physical_count; ++i) assert(pv_pack_uses_tile(pack, i) == 1);
    assert(!pv_pack_uses_tile(pack, info.physical_count));
    char text[PV_PACK_TEXT_CAPACITY];
    assert(pv_pack_text(pack, PV_TEXT_ID, 0, text, sizeof text) == 36 && text[14] == '4');
    assert(pv_pack_text(pack, PV_TEXT_DISPLAY_NAME, 0, text, sizeof text) && !strcmp(text, "校验"));
    assert(!pv_pack_text(pack, 5, 0, text, sizeof text) && !text[0]);
    assert(capability(pack, PV_EVT_DRAG_HOLD) == (extended ? PV_CAP_DIRECT : PV_CAP_SAFE_POSE));
    assert(capability(pack, PV_EVT_TRAVEL_RUN) == PV_CAP_NONE);
    assert(capability(pack, PV_EVT_INVITE_OFFER) == PV_CAP_NONE);
    assert(capability(pack, PV_EVT_AIR_GLIDE) == PV_CAP_DIRECT);
    assert(pv_pack_text(pack, PV_TEXT_DEFAULT_NAME, 0, text, sizeof text) && !strcmp(text, "校验"));
    assert(!pv_pack_text(pack, PV_TEXT_ID, 1, text, sizeof text));
    assert(!pv_pack_text(pack, PV_TEXT_MENU_LABEL, 0, text, 6) && !text[0]);
    assert(pv_pack_text(pack, PV_TEXT_MENU_LABEL, extended, text, 7) == 6);
    assert(!strcmp(text, extended ? "变色" : "闪烁"));
    assert(!pv_pack_text(pack, PV_TEXT_MENU_LABEL, info.menu_count, text, sizeof text));
    assert(pv_pack_text(pack, PV_TEXT_CLIP_ID, extended ? 3 : 1, text, sizeof text));
    assert(!strcmp(text, extended ? "flash" : "blink"));

    void *s = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    void *other = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_life_sync(other, now_ms, 0, 0));
    void *denied = NULL;
    assert(pv_open_pack_ex(":memory:", pack, PV_OPEN_LOCAL, &denied) == PV_PACK_MISMATCH && !denied);
    pv_pack_close(pack);
    const PvWindow window = {99, 100, 360, 900, 600};
    pv_windows(s, &window, 1);
    PvFrameEx f = step_ex(s, 100);
    assert(!f.base.adopted && !f.flags && !f.zone_set && f.physical == PV_PACK_NONE && f.clip == PV_PACK_NONE);
    assert(!pv_probe_touch_v2(s, &f, .43, .42) && perform(s, 0) < 0);
    pv_bounds(s, 0, 0, 1000, 720);
    assert(!pv_adopt(s, " ") && pv_adopt(s, "again") < 0);
    assert(pv_name(s, text, sizeof text) == 6 && !strcmp(text, "校验"));
    pv_drag(s, 400, 284); /* pre-adoption snapshot, baseline and +8 pt placement */
    f = step_ex(s, 0);
    assert((f.flags & PV_FLAG_HELD) && f.physical == (extended ? 7u : 0u));
    assert(!pv_probe_touch_v2(s, &f, .43, .42) && perform(s, 0) < 0);
    pv_release_2d(s, 0, 0);
    assert(step_ex(s, 350).base.y == 276 && pv_support(s) == 99);
    command(s, PV_CMD_SIZE_104);
    assert(step_ex(s, 0).base.y == 269 && pv_support(s) == 99);
    command(s, PV_CMD_SIZE_96);
    assert(step_ex(s, 0).base.y == 276 && pv_support(s) == 99);
    command(s, PV_CMD_RECOVER);
    f = step_ex(s, 0);
    const uint32_t mood = f.base.mood;
    assert(f.zone_set && (f.flags & PV_FLAG_TAPPABLE) && (f.flags & PV_FLAG_CAN_PERFORM));
    assert(!(f.flags & (PV_FLAG_CAN_WALK | PV_FLAG_CAN_RUN)));
    assert(pv_command(s, epoch(s), PV_CMD_WALK) == PV_PACK_REJECTED);
    assert(pv_command(s, epoch(s), PV_CMD_RUN) == PV_PACK_REJECTED);
    assert(pv_command(s, epoch(s), 21) == PV_PACK_INVALID_ARG);
    assert((f.flags & PV_FLAG_CAN_SIT) && (f.flags & PV_FLAG_CAN_PAT) && !(f.flags & PV_FLAG_CAN_STAND));
    assert(perform(s, info.menu_count) < 0 && step_ex(s, 0).base.x == f.base.x);
    for (uint32_t i = 0; i < info.menu_count; ++i) {
        assert(perform(s, i) == PV_PACK_OK);
        test_program(s, i);
    }
    command(s, PV_CMD_OPEN_CHAT);
    assert(perform(s, 0) < 0 && !reply(s, 0, text, 3));
    uint32_t bubble = 0;
    char expected[PV_SPEECH_TEXT_CAPACITY];
    void *control = open_local();
    assert(!pv_adopt(control, "另一个名字"));
    for (uint32_t i = 0; i < 2; ++i) {
        assert(step_ex(s, 0).flags & PV_FLAG_IDLE);
        assert(pv_reply_ex(s, epoch(s), 0, text, sizeof text, &bubble));
        assert(bubble == (i ? PV_BUBBLE_MIST : PV_BUBBLE_CLOUD));
        assert(reply(control, 0, expected, sizeof expected) && !strcmp(text, expected));
        assert(step_ex(s, 0).event == PV_EVT_CHAT_GREET);
        test_program(s, extended);
    }
    assert(pv_reply_ex(s, epoch(s), 1, text, sizeof text, &bubble) && bubble == PV_BUBBLE_EARS);
    assert(pv_reply_ex(s, epoch(s), 2, text, sizeof text, &bubble) && bubble == PV_BUBBLE_BURST);
    assert(step_ex(s, 0).flags & PV_FLAG_IDLE);
    assert(pv_speech_text(s, PV_SPEECH_WELCOME, 0, text, sizeof text, &bubble) && bubble == PV_BUBBLE_CLOUD);
    assert(pv_speech_text(control, PV_SPEECH_WELCOME, 0, expected, sizeof expected, &bubble));
    assert(!strcmp(text, expected));
    pv_close(control);
    command(s, PV_CMD_CLOSE_CHAT);
    f = step_ex(s, 0);
    assert(f.base.mood == mood && f.base.facing_left);
    assert(!pv_adopt(other, ""));
    assert(!pv_probe_touch_v2(s, &f, 1., 0.) && !pv_probe_touch_v2(s, &f, NAN, 0.));
    assert(!pv_probe_touch_v2(s, &f, 0., INFINITY));
    PvFrameEx stale = f;
    ++stale.physical;
    assert(!pv_probe_touch_v2(s, &stale, .43, .42));
    const uint64_t face = pv_probe_touch_v2(s, &f, .43, .42);
    const uint64_t ignored = pv_probe_touch_v2(s, &f, .43, .42);
    assert(face && ignored && ignored != face && !pv_probe_touch_v2(s, &f, .43, .42));
    assert(pv_commit_touch(other, face) < 0);
    pv_cancel_touch(s, ignored);
    assert(pv_commit_touch(s, ignored) < 0);
    command(s, PV_CMD_LEAVE);
    assert(step_ex(s, 250).physical == 2 && !pv_probe_touch_v2(s, &f, .43, .42));
    assert(!pv_commit_touch(s, face) && pv_commit_touch(s, face) < 0);
    test_program(s, extended);
    f = step_ex(s, 0);
    assert(f.base.mood == mood + 5);
    const uint64_t region = pv_probe_touch_v2(s, &f, .68, .72);
    assert(region && pv_commit_touch(s, region) == PV_EFFECT_NONE);
    if (extended) test_program(s, 1);
    else {
        assert(step_ex(s, 0).physical == 3);
        assert(step_ex(s, 699).flags & PV_FLAG_PAT);
        assert(step_ex(s, 1).flags & PV_FLAG_IDLE);
    }
    f = step_ex(s, 0);
    assert(f.base.mood == mood + 5);
    const uint64_t old = pv_probe_touch_v2(s, &f, .43, .42);
    pv_drag(s, 300, 40);
    assert(old && pv_commit_touch(s, old) < 0);
    pv_release_2d(s, 0, 0);
    assert(step_ex(s, 0).flags & PV_FLAG_AIRBORNE);
    f = step_ex(s, 2000);
    assert(pv_support(s) == 99 && f.base.y == 276);
    const uint64_t lost = pv_probe_touch_v2(s, &f, .43, .42);
    pv_windows(s, NULL, 0);
    assert(lost && (step_ex(s, 0).flags & PV_FLAG_AIRBORNE) && pv_commit_touch(s, lost) < 0);
    command(s, PV_CMD_RECOVER);
    command(s, PV_CMD_REDUCE);
    assert(!perform(s, extended));
    assert(step_ex(s, 399).physical == (extended ? 8u : 5u));
    assert(!step_ex(s, 1).base.next_ms);
    pv_close(other);
    pv_close(s);
}

static void test_real_press(void) {
    PvPackInfo info;
    PvPack *pack = load_manifest("assets/starmoon/manifest.json", &info);
    assert(info.cell == 256 && info.baseline == 250 && info.columns == 16 && info.rows == 16);
    assert(info.physical_count == 256 && info.logical_count == 262);
    for (uint32_t i = 0; i < info.physical_count; ++i) assert(pv_pack_uses_tile(pack, i) == 1u);
    void *s = open_session(":memory:", pack, PV_OPEN_LOCAL);
    pv_pack_close(pack);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, PV_CMD_RECOVER);
    const PvFrameEx initial = step_ex(s, 0);
    assert(initial.flags & PV_FLAG_HOVER_ELIGIBLE);
    command(s, PV_CMD_ENTER);
    PvFrameEx f = step_ex(s, 199);
    assert(f.physical == initial.physical && f.base.next_ms == 1 && (f.flags & PV_FLAG_HOVER_PENDING));
    command(s, PV_CMD_LEAVE);
    f = step_ex(s, 1);
    assert(!(f.flags & PV_FLAG_HOVER_PENDING) && (f.flags & PV_FLAG_IDLE));
    command(s, PV_CMD_ENTER);
    assert(step_ex(s, 199).flags & PV_FLAG_HOVER_PENDING);
    f = step_ex(s, 1);
    assert((f.flags & PV_FLAG_HOVER_GREETING) && f.zone_set);
    f = step_ex(s, 1000);
    assert((f.flags & PV_FLAG_INVITING) && !(f.flags & PV_FLAG_CAN_ACCEPT) && !f.zone_set);
    f = step_ex(s, 416);
    const uint64_t early = pv_probe_touch_v2(s, &f, .5, .5);
    assert(early && !pv_probe_intent(s, &f, PV_INTENT_ACCEPT));
    assert(step_ex(s, 1).flags & PV_FLAG_CAN_ACCEPT);
    assert(!pv_probe_touch_v2(s, &f, .5, .5));
    assert(pv_commit_touch(s, early) == PV_EFFECT_HEART);
    assert(step_ex(s, 0).flags & PV_FLAG_PAT);
    assert(!perform(s, 0));
    f = step_ex(s, 3299);
    assert((f.flags & PV_FLAG_CAN_ACCEPT) && f.base.next_ms == 1);
    const uint64_t last = pv_probe_touch_v2(s, &f, .5, .5);
    command(s, PV_CMD_LEAVE);
    assert(last && !pv_commit_touch(s, last));
    f = step_ex(s, 0);
    assert(f.base.tile == 141 && !(f.flags & (PV_FLAG_TAPPABLE | PV_FLAG_CAN_ACCEPT | PV_FLAG_INVITING)));
    assert(!pv_probe_touch_v2(s, &f, .5, .5));
    assert(step_ex(s, 500).flags & PV_FLAG_IDLE);
    command(s, PV_CMD_REDUCE);
    assert(!perform(s, 0));
    f = step_ex(s, 0);
    assert(f.flags & PV_FLAG_CAN_ACCEPT);
    const uint64_t reduced = pv_probe_touch_v2(s, &f, .5, .5);
    assert(reduced && !pv_commit_touch(s, reduced));
    const PvFrameEx hit = step_ex(s, 0);
    assert(hit.physical == f.physical && hit.clip != f.clip && !(hit.flags & PV_FLAG_CAN_ACCEPT));
    command(s, PV_CMD_NORMAL);
    command(s, PV_CMD_RECOVER);
    command(s, PV_CMD_STAND);
    f = step_ex(s, 50);
    assert(f.flags & PV_FLAG_TRANSITION);
    assert(!f.zone_set && expected_cell(f.base.tile) == f.physical);
    const uint64_t join = pv_probe_touch_v2(s, &f, .43, .42);
    assert(join && step_ex(s, 200).flags & PV_FLAG_STANDING);
    assert(pv_commit_touch(s, join) == PV_EFFECT_HEART);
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

static void test_offer_boundaries(void) {
    /* Same timing as the bundle, no ordinary touch. */
    const uint8_t no_pat[] =
        "{\"schema\":6,\"packId\":\"00000000-0000-4000-8000-000000000002\",\"version\":\"1.0.0\","
        "\"displayName\":\"A\",\"defaultName\":\"B\","
        "\"cell\":32,\"columns\":3,\"rows\":2,\"baseline\":28,"
        "\"sha256\":{\"atlas.png\":\"0000000000000000000000000000000000000000000000000000000000000000\","
        "\"portrait.png\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"},"
        "\"actions\":[{\"id\":\"base\",\"frames\":[0],\"fps\":2,\"loop\":true},"
        "{\"id\":\"offer\",\"frames\":[1,2,3],\"ms\":[417,2883,417],\"acceptWindowMs\":[417,3300]},"
        "{\"id\":\"hit\",\"frames\":[4],\"ms\":[500]}],"
        "\"events\":{\"pose.base\":\"base\",\"invite.offer\":\"offer\",\"invite.hit\":\"hit\"}}";
    PvPackInfo info;
    PvPack *only = NULL;
    assert(!pv_pack_create(no_pat, sizeof no_pat - 1, &only, &info, NULL, 0));
    assert(capability(only, PV_EVT_TOUCH_PAT) == PV_CAP_NONE);
    const uint32_t ages[] = {320, 416, 417, 3299, 3300, 3716};
    for (uint32_t variant = 0; variant < 2; ++variant) {
        for (size_t i = 0; i < sizeof ages / sizeof ages[0]; ++i) {
            void *s = variant ? open_session(":memory:", only, PV_OPEN_PREVIEW) : open_local();
            assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, ""));
            pv_bounds(s, 0, 0, 1000, 720);
            command(s, PV_CMD_RECOVER);
            assert(!perform(s, 0));
            const PvFrameEx f = step_ex(s, ages[i]);
            const int accepting = ages[i] >= 417 && ages[i] < 3300;
            assert(f.event == PV_EVT_INVITE_OFFER && (f.flags & PV_FLAG_INVITING));
            assert(!!(f.flags & PV_FLAG_CAN_ACCEPT) == accepting);
            const uint64_t ticket = pv_probe_touch_v2(s, &f, .5, .5);
            if (accepting) {
                assert(ticket && pv_commit_touch(s, ticket) == PV_EFFECT_NONE);
                const PvFrameEx hit = step_ex(s, 0);
                assert(hit.event == PV_EVT_INVITE_HIT && !(hit.flags & PV_FLAG_TAPPABLE));
                assert(!pv_probe_touch_v2(s, &hit, .5, .5) && !pv_probe_intent(s, &hit, PV_INTENT_PAT));
                assert(status_of(s).play_habit == 1 && status_of(s).calm_habit == 0);
            } else if (variant) {
                assert(!ticket && !pv_probe_intent(s, &f, PV_INTENT_PAT));
                const PvFrameEx still = step_ex(s, 0);
                assert(!memcmp(&f, &still, sizeof f) && !status_of(s).reward_left_ms);
            } else {
                assert(ticket && pv_commit_touch(s, ticket) == PV_EFFECT_HEART);
                assert(step_ex(s, 0).event == PV_EVT_TOUCH_PAT);
                assert(status_of(s).play_habit == 0 && status_of(s).calm_habit == 1);
            }
            pv_close(s);
        }
    }
    pv_pack_close(only);
    void *s = open_local();
    assert(!pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, PV_CMD_RECOVER);
    assert(!perform(s, 0));
    PvFrameEx f = step_ex(s, 320);
    const uint64_t menu = pv_probe_intent(s, &f, PV_INTENT_PAT);
    assert(menu && (step_ex(s, 97).flags & PV_FLAG_CAN_ACCEPT));
    assert(pv_commit_touch(s, menu) == PV_EFFECT_NONE);
    assert(step_ex(s, 0).event == PV_EVT_TOUCH_PAT && !status_of(s).reward_left_ms);
    assert(!perform(s, 0));
    f = step_ex(s, 3299);
    const uint64_t expired = pv_probe_intent(s, &f, PV_INTENT_ACCEPT);
    assert(expired && !(step_ex(s, 1).flags & PV_FLAG_CAN_ACCEPT));
    assert(pv_commit_touch(s, expired) == PV_PACK_REJECTED && !status_of(s).reward_left_ms);
    assert(!perform(s, 0));
    f = step_ex(s, 417);
    assert(!pv_probe_intent(s, &f, PV_INTENT_PAT));
    const uint64_t accept = pv_probe_intent(s, &f, PV_INTENT_ACCEPT);
    assert(accept && pv_commit_touch(s, accept) == PV_EFFECT_NONE);
    assert(step_ex(s, 0).event == PV_EVT_INVITE_HIT);
    assert(status_of(s).play_habit == 1 && status_of(s).calm_habit == 0);
    pv_close(s);
}

/* Compare differently named sessions. Failures between valid calls must
 * leave a running gesture and the corresponding speech cursor intact. */
static void test_bubbles(void) {
    static const uint32_t styles[3][4] = {{1, 6, 5, 3}, {2, 6, 4, 2}, {5, 4, 5, 3}};
    PvPackInfo info;
    PvPack *pack = load_manifest("assets/starmoon/manifest.json", &info);
    char text[PV_SPEECH_TEXT_CAPACITY], expected[PV_SPEECH_TEXT_CAPACITY];
    void *s = open_session(":memory:", pack, PV_OPEN_LOCAL);
    void *control = open_local();
    pv_pack_close(pack);
    uint32_t bubble = UINT32_MAX;
    assert(s && control);
    assert(!pv_reply_ex(NULL, 0, 0, text, sizeof text, &bubble) && bubble == UINT32_MAX);
    assert(!pv_reply_ex(s, epoch(s), 0, text, sizeof text, &bubble) && bubble == UINT32_MAX);
    assert(!pv_life_sync(s, now_ms, 0, 0));
    for (uint32_t field = PV_SPEECH_WELCOME; field <= PV_SPEECH_COMPACT_HELP; ++field) {
        const uint32_t count = field == PV_SPEECH_CHAT_LABEL ? 3u : 1u;
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t style = UINT32_MAX;
            uint32_t n = pv_speech_text(s, field, i, text, sizeof text, &style);
            assert(n && n == strlen(text));
            assert(style == (field == PV_SPEECH_WELCOME ? PV_BUBBLE_CLOUD : 0u));
            style = UINT32_MAX;
            assert(!pv_speech_text(s, field, i, text, n, &style) && !text[0] && style == UINT32_MAX);
            assert(pv_speech_text(s, field, i, text, n + 1, &style) == n);
        }
        assert(!pv_speech_text(s, field, count, text, sizeof text, &bubble) && bubble == UINT32_MAX);
    }
    assert(!pv_adopt(s, "测试") && !pv_adopt(control, "完全不同的昵称"));
    pv_bounds(s, 0, 0, 1000, 720);
    pv_bounds(control, 0, 0, 1000, 720);
    command(s, PV_CMD_RECOVER);
    command(control, PV_CMD_RECOVER);
    command(s, PV_CMD_OPEN_CHAT);
    command(control, PV_CMD_OPEN_CHAT);
    assert(!pv_life_sync(s, INT64_C(1704067200000), 0, PV_HOST_HIDDEN));
    assert(!pv_reply_ex(s, epoch(s), 0, text, sizeof text, &bubble) && bubble == UINT32_MAX);
    assert(!pv_life_sync(s, INT64_C(1704067200000), 0, 0));
    const PvFrameEx initial = step_ex(s, 0);
    assert(!pv_reply_ex(s, epoch(s), 0, text, sizeof text, NULL));
    assert(!pv_reply_ex(s, epoch(s), 0, NULL, sizeof text, &bubble) && bubble == UINT32_MAX);
    assert(!pv_reply_ex(s, epoch(s), 0, text, 0, &bubble) && bubble == UINT32_MAX);
    assert(!pv_reply_ex(s, epoch(s), UINT32_MAX, text, sizeof text, &bubble) && bubble == UINT32_MAX);
    const PvFrameEx unchanged = step_ex(s, 0);
    assert(!memcmp(&initial, &unchanged, sizeof initial));
    for (uint32_t round = 0; round < 8; ++round) {
        for (uint32_t cat = 0; cat < 3; ++cat) {
            const uint32_t n = reply(control, cat, expected, sizeof expected);
            assert(n && n == strlen(expected) && n < sizeof text);
            const PvFrameEx before = step_ex(s, 0);
            bubble = UINT32_MAX;
            assert(!pv_reply_ex(s, epoch(s), cat, text, n, &bubble) && bubble == UINT32_MAX);
            const PvFrameEx after = step_ex(s, 0);
            assert(!memcmp(&before, &after, sizeof before));
            assert(pv_reply_ex(s, epoch(s), cat, text, n + 1, &bubble) == n);
            assert(bubble == styles[cat][round % 4]);
            assert(!memcmp(text, expected, n + 1));
            const PvFrameEx ref = step_ex(control, 137);
            const PvFrameEx actual = step_ex(s, 137);
            assert(actual.input_stamp != ref.input_stamp);
            assert(!memcmp(&actual, &ref, offsetof(PvFrameEx, input_stamp)));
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
    void *s = open_local();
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
    command(s, PV_CMD_RECOVER);
    life = status_of(s);
    assert(life.days == 1 && life.phase == 1 && life.mood == 65 && life.energy == 75);
    const PvFrameEx before = step_ex(s, 0);
    const uint64_t ticket = pv_probe_touch_v2(s, &before, .5, .3);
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
    pat(s);
    life = status_of(s);
    assert(!life.flags && life.calm_habit == 1 && life.mood == 70 && life.reward_left_ms == 5000);
    for (int i = 0; i < 20; ++i) pat(s);
    assert(step_ex(s, 4999).base.mood == 70);
    pat(s);
    assert(status_of(s).reward_left_ms == 1);
    step_ex(s, 1);
    pat(s);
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
        void *s = open_local();
        assert(s && !pv_life_sync(s, start, 0, 0) && !pv_adopt(s, ""));
        pv_bounds(s, 0, 0, 1400, 800);
        command(s, PV_CMD_RECOVER);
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
            command(s, PV_CMD_ENTER);
            const PvFrameEx crossed = step_ex(s, 50);
            assert(crossed.clip == playing.clip && (crossed.flags & PV_FLAG_HOVER_PENDING));
            command(s, PV_CMD_LEAVE);
            assert(status_of(s).flags == PV_LIFE_REUNION_ACTIVE);
            command(s, PV_CMD_ENTER);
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

static void check_uuid(const char *id) {
    assert(strlen(id) == 36 && id[14] == '4' && strchr("89ab", id[19]));
    for (size_t i = 0; i < 36; ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) assert(id[i] == '-');
        else assert(strchr("0123456789abcdef", id[i]));
    }
}

/* The runner provides a fresh synthetic directory for each C/C++ execution.
 * Never print opaque IDs, paths or the state of a local profile. */
static void test_instances(const char *path) {
    PvPackInfo info;
    PvPack *foreign = load_manifest("assets/tests/fixtures/grid-b.json", &info);
    void *s = NULL;
    assert(pv_open_pack_ex(path, foreign, PV_OPEN_PREVIEW, &s) == PV_PACK_INVALID_ARG && !s);
    assert(pv_open_pack_ex(path, foreign, PV_OPEN_LOCAL, &s) == PV_PACK_MISMATCH && !s);
    s = open_session(path, bundle, PV_OPEN_LOCAL);
    PvIdentity empty = identity(s);
    check_uuid(empty.pack_id);
    assert(!empty.epoch && !empty.instance_id[0]);
    assert(pv_identity(NULL, &empty) == PV_PACK_INVALID_ARG && !empty.pack_id[0]);
    assert(pv_identity(s, NULL) == PV_PACK_INVALID_ARG);
    uint32_t n = UINT32_MAX;
    assert(pv_list_instances(s, NULL, 1, &n) == PV_PACK_INVALID_ARG && !n);
    assert(pv_list_instances(s, NULL, 0, NULL) == PV_PACK_INVALID_ARG);
    assert(!pv_list_instances(s, NULL, 0, &n) && !n);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, "合成"));
    const PvIdentity a = identity(s);
    check_uuid(a.pack_id);
    check_uuid(a.instance_id);
    assert(a.epoch && strcmp(a.instance_id, a.pack_id));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, PV_CMD_RECOVER);
    command(s, PV_CMD_SIZE_104);
    assert(!pv_proactive_set(s, a.epoch, PV_PRO_ON));
    const PvLifeSnapshot traits = status_of(s);
    const PvFrameEx first = step_ex(s, 0);
    const uint64_t ticket = pv_probe_touch_v2(s, &first, .50, .22);
    assert(ticket && !pv_select_instance(s, a.epoch, bundle, a.instance_id));
    assert(pv_adopt_new(s, a.epoch, foreign, "") == PV_PACK_MISMATCH);
    assert(pv_select_instance(s, a.epoch, bundle, "bad") == PV_PACK_INVALID_ARG);
    assert(pv_select_instance(s, a.epoch, bundle, a.pack_id) == PV_NOT_FOUND);
    void *stale = open_session(path, bundle, PV_OPEN_LOCAL);
    assert(epoch(stale) == a.epoch);
    assert(!pv_adopt_new(s, a.epoch, bundle, "合成"));
    /* The old handle still passes its own in-memory epoch check. A second
     * check inside the write transaction must catch the changed binding. */
    assert(pv_rename(stale, a.epoch, "过期") == PV_STALE_EPOCH);
    assert(pv_command(stale, a.epoch, PV_CMD_PAUSE) == PV_STALE_EPOCH);
    assert(!step_ex(stale, 0).base.paused);
    pv_close(stale);
    const PvIdentity b = identity(s);
    check_uuid(b.instance_id);
    assert(b.epoch > a.epoch && strcmp(a.instance_id, b.instance_id) && !strcmp(a.pack_id, b.pack_id));
    assert(!pro_state(s).options && step_ex(s, 0).base.size == 96);
    PvInstanceRow rows[2], untouched[2];
    memset(rows, 0xa5, sizeof rows);
    memcpy(untouched, rows, sizeof rows);
    assert(!pv_list_instances(s, NULL, 0, &n) && n == 2);
    assert(pv_list_instances(s, rows, 1, &n) == PV_BUFFER_TOO_SMALL && n == 2);
    assert(!memcmp(rows, untouched, sizeof rows));
    assert(!pv_list_instances(s, rows, 2, &n) && n == 2);
    assert(strcmp(rows[0].instance_id, rows[1].instance_id) < 0);
    for (size_t i = 0; i < 2; ++i) {
        const PvInstanceRow *row = &rows[i];
        assert(!row->reserved && row->adopted_at == now_ms / 1000);
        assert(!strcmp(row->pack_id, a.pack_id) && !strcmp(row->nickname, "合成"));
        assert(row->flags == (!strcmp(row->instance_id, b.instance_id) ? PV_INSTANCE_ACTIVE : 0u));
        assert(!strcmp(row->instance_id, row->flags ? b.instance_id : a.instance_id));
    }
    assert(!pv_rename(s, b.epoch, "第二只"));
    assert(!pv_life_sync(s, now_ms, 0, PV_HOST_HIDDEN));
    assert(pv_select_instance(s, b.epoch, bundle, a.instance_id) == PV_PACK_REJECTED);
    assert(!pv_life_sync(s, now_ms, 0, 0));
    assert(!pv_life_sync(s, now_ms, 0, PV_HOST_EXIT));
    pv_close(s);
    s = open_session(path, bundle, PV_OPEN_LOCAL);
    const PvIdentity current = identity(s);
    char text[PV_SPEECH_TEXT_CAPACITY];
    assert(!strcmp(current.instance_id, b.instance_id) && !strcmp(current.pack_id, b.pack_id));
    assert(pv_name(s, text, sizeof text) && !strcmp(text, "第二只"));
    assert(!pv_life_sync(s, now_ms + 35 * 60000, 0, 0));
    assert(!pv_select_instance(s, current.epoch, bundle, a.instance_id));
    const PvIdentity back = identity(s);
    assert(back.epoch > b.epoch && !strcmp(back.instance_id, a.instance_id));
    assert(!pv_life_sync(s, now_ms + 35 * 60000, 0, 0));
    pv_bounds(s, 0, 0, 1000, 720);
    const PvLifeSnapshot restored = status_of(s);
    assert(restored.activity == traits.activity && restored.curiosity == traits.curiosity);
    assert(!(restored.flags & (PV_LIFE_REUNION_ACTIVE | PV_LIFE_REUNION_PENDING)));
    assert(pro_state(s).options == PV_PRO_ON && step_ex(s, 0).base.size == 104);
    assert(pv_name(s, text, sizeof text) && !strcmp(text, "合成"));
    assert(!pv_probe_touch_v2(s, &first, .50, .22) && !pv_probe_intent(s, &first, PV_INTENT_PAT));
    assert(pv_commit_touch(s, ticket) == PV_PACK_REJECTED);
    assert(pv_rename(s, a.epoch, "过期") == PV_STALE_EPOCH);
    assert(pv_command(s, a.epoch, PV_CMD_SIZE_96) == PV_STALE_EPOCH);
    assert(pv_perform(s, a.epoch, 0) == PV_STALE_EPOCH);
    assert(pv_proactive_set(s, a.epoch, 0) == PV_STALE_EPOCH);
    uint32_t bubble = UINT32_MAX;
    assert(!pv_reply_ex(s, a.epoch, 0, text, sizeof text, &bubble) && bubble == UINT32_MAX && !text[0]);
    assert(pv_adopt_new(s, a.epoch, bundle, "") == PV_STALE_EPOCH);
    assert(pv_select_instance(s, a.epoch, bundle, b.instance_id) == PV_STALE_EPOCH);
    assert(!pv_list_instances(s, rows, 2, &n) && n == 2);
    assert(pv_command(s, back.epoch, 1) == PV_PACK_INVALID_ARG);
    assert(pv_command(s, back.epoch, PV_EVT_TOUCH_PAT) == PV_PACK_INVALID_ARG);
    assert(!status_of(s).reward_left_ms && pro_state(s).options == PV_PRO_ON);
    pv_close(s);
    pv_pack_close(foreign);
}

#include "single_test.h"
#include "roam_test.h"
#include "ledge_test.h"
#include "play_test.h"
#include "chain_test.h"
#include "bubble_test.h"
#include "companion_test.h"
#include "desktop_test.h"

int main(int argc, char **argv) {
    assert(argc == 4 && argv[1][0] && argv[2][0] && argv[3][0]);
    PvPackInfo info;
    bundle = load_manifest("assets/starmoon/manifest.json", &info);
    assert(info.clip_count == 86 && info.menu_count == 6);
    assert(pv_version() == PV_ABI_VERSION && PV_ABI_VERSION == 2);
    assert(PV_PACK_API_VERSION == 6 && PV_PACK_SCHEMA == 7);
    test_play();
    test_chain();
    test_bubble_panel();
    test_companion();
    test_desktop();
    test_instances(argv[1]);
    test_single_profiles(argv[1], argv[2], argv[3]);
    desktop_single(argv[2], bundle);
    PvPack *desktop_pack = load_manifest("assets/qingya/manifest.json", &info);
    desktop_single(argv[3], desktop_pack);
    pv_pack_close(desktop_pack);
    char buf[512];
    char tiny[7] = "xxxxxx";
    void *s;
    PvFrame f;

    test_bubbles();
    test_life();
    test_unlock();
    test_proactive();
    test_pack_errors();
    test_grid("assets/tests/fixtures/grid-a.json", 0);
    test_grid("assets/tests/fixtures/grid-b.json", 1);
    test_real_press();
    test_offer_boundaries();
    PvFrameEx invalid;
    assert(pv_step_v2(NULL, 0, &invalid) == PV_PACK_INVALID_ARG);
    assert(!pv_probe_intent(NULL, NULL, PV_INTENT_PAT));
    assert(pv_command(NULL, 0, 1) == PV_PACK_INVALID_ARG);
    pv_cancel_drag(NULL);
    pv_release_2d(NULL, 100, -100);
    pv_windows(NULL, NULL, 0);
    assert(!pv_support(NULL));
    pv_close(NULL);
    s = open_local();
    assert(s && pv_step_v2(s, 0, NULL) == PV_PACK_INVALID_ARG);
    assert(!step_ex(s, 0).base.adopted);
    assert(pv_rename(s, epoch(s), "小龙") != 0);
    assert(pv_adopt(s, NULL) != 0 && pv_adopt(s, "\xff") != 0);
    pv_bounds(s, -1000, -30, 0, 720);
    assert(!pv_adopt(s, "　 "));
    assert(pv_adopt(s, "重复") != 0);
    assert(!pv_name(s, NULL, 512) && !pv_name(s, tiny, 0));
    assert(!pv_name(s, tiny, 6) && tiny[0] == 0 && tiny[6] == 0);
    assert(pv_name(s, tiny, 7) == 6 && !strcmp(tiny, "星月"));
    assert(!pv_rename(s, epoch(s), "  小月  "));
    assert(pv_rename(s, epoch(s), "  ") != 0 && pv_rename(s, epoch(s), "星\n月") != 0);
    assert(pv_name(s, buf, sizeof buf) == 6 && !strcmp(buf, "小月"));
    f = read_frame(s, 1000);
    assert(f.adopted && f.size == 96 && f.y == 624 && f.action == 15);
    command(s, PV_CMD_PAUSE);
    command(s, PV_CMD_SIT);
    f = read_frame(s, 0);
    assert(f.paused && !f.next_ms && f.action == 15);
    command(s, PV_CMD_WALK);
    assert(read_frame(s, 16).action == 3);
    pat(s);
    assert(read_frame(s, 0).action == 4);
    pv_drag(s, -500, 0);
    assert(read_frame(s, 0).action == 5);
    pv_release_2d(s, 1000, 0); /* 2D level throw with the full velocity curve. */
    assert(read_frame(s, 16).action == 49);
    f = read_frame(s, 300);
    assert(f.action == 7 && fabs(f.x + 347.971310345) < .001);
    pv_drag(s, -700, 616);
    pv_release_2d(s, 0, 0);
    f = read_frame(s, 110);
    assert(f.action == 31 && f.tile == 44 && f.y == 624 && f.x == -700);
    pat(s);
    assert(read_frame(s, 0).action == 4);
    command(s, PV_CMD_SIZE_104);
    command(s, PV_CMD_REDUCE);
    pv_drag(s, -500, 616);
    pv_release_2d(s, 0, 0);
    assert(read_frame(s, 0).tile == 46);
    f = read_frame(s, UINT32_MAX);
    assert(f.reduced && f.size == 104 && f.y == 616 && !f.next_ms);
    command(s, PV_CMD_OPEN_CHAT);
    assert(!reply(s, 3, buf, sizeof buf));
    assert(!reply(s, 0, tiny, sizeof tiny));
    for (uint32_t category = 0; category < 3; ++category) {
        char lines[4][512];
        for (int i = 0; i < 4; ++i) {
            uint32_t n = reply(s, category, lines[i], sizeof lines[i]);
            assert(n && n == strlen(lines[i]));
            if (i == 1 || i == 3 || (category == 2 && i == 0)) {
                assert(step_ex(s, 0).event == PV_EVT_CHAT_GREET + category);
                f = read_frame(s, 2000);
                assert(f.action == 15 && f.tile == 95 && !f.next_ms);
            }
            for (int j = 0; j < i; ++j) assert(strcmp(lines[i], lines[j]));
        }
        for (int i = 0; i < 4; ++i) assert(!strstr(lines[i], "小月"));
    }
    command(s, PV_CMD_CLOSE_CHAT);
    command(s, PV_CMD_RECOVER);
    command(s, PV_CMD_RESUME);
    command(s, PV_CMD_SIZE_96);
    command(s, PV_CMD_NORMAL);
    f = read_frame(s, 0);
    assert(f.y == 624 && !f.paused && !f.reduced && f.next_ms == 250);
    stationary_catalog();
    test_motion(s);
    test_inert_probes(s);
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
    for (size_t i = 0; i < sizeof seen; ++i) if (!seen[i]) fprintf(stderr, "unseen tile %u\n", (unsigned)i);
    for (size_t i = 0; i < sizeof seen; ++i) assert(seen[i]);
    pv_pack_close(bundle);
    puts("C ABI v2 + pack API v6 + life API v1 + proactive API v2 + echo API v1 + ledge API v1 + chain API v1 + bubble API v1 + companion API v1 + desktop API v1 OK (102 events, 6 speech styles, 262 logical tiles, 256 used physical tiles)");
    return 0;
}
