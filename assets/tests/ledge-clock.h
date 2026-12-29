/* A frame counts only if it is actually held for a positive host step.
 * Geometry calls and step(0) alone do not produce a trace entry. */
#ifndef PETVERSE_LEDGE_CLOCK_H
#define PETVERSE_LEDGE_CLOCK_H
#include "replay-scene.h"

static uint32_t now, cadence, since;
static uint32_t quiet_end, resumed;
static Trace trace;
static uint32_t pressed_event, pressed_tile;
static double u, v;

static PvLedgeState call(uint32_t op, uint64_t token, const PvWindow *rows, uint32_t count) {
    PvLedgeState out;
    assert(!pv_ledge(ctx, epoch, token, op, rows, count, &out));
    assert(!out.reserved && !!out.phase == !!out.token);
    if (out.phase != PV_LEDGE_PHASE_AIR) assert(!out.contact_ms);
    return out;
}

static PvLedgeState state(void) {
    return call(PV_LEDGE_STATE, 0, NULL, 0);
}

static PvLifeSnapshot life(void) {
    PvLifeSnapshot out;
    assert(!pv_life_snapshot(ctx, &out));
    return out;
}

static void pairs(void) {
    const uint32_t codes[] = {1701, 1702, 1703, 1704, 1705, 1706, 1711, 1712, 1713, 1714};
    for (size_t i = 0; i < sizeof codes / sizeof codes[0]; ++i) {
        uint32_t kind = PV_PACK_NONE, cells[2] = {7, 8};
        assert(!pv_pack_capability(pack, codes[i], &kind));
        const int32_t rc = pv_ledge_pair(pack, codes[i], cells);
        if (kind == PV_CAP_NONE) {
            assert(rc == PV_PACK_REJECTED && !cells[0] && !cells[1]);
            continue;
        }
        assert(kind == PV_CAP_DIRECT && !rc && cells[0] != cells[1]);
        assert(pv_pack_uses_tile(pack, cells[0]) && pv_pack_uses_tile(pack, cells[1]));
        printf("pair %u %u %u\n", codes[i], cells[0], cells[1]);
    }
}

/* The caller selected a real opaque pixel in the displayed orientation.
 * A fresh replay per press prevents earlier taps from supplying later frames. */
static void press(PvFrameEx f) {
    PvFrameEx stale = f;
    stale.physical = (stale.physical + 1u) % info.physical_count;
    assert(!pv_probe_touch_v2(ctx, &stale, u, v));
    const uint64_t ticket = pv_probe_touch_v2(ctx, &f, u, v);
    if (f.event == PV_EVT_CROSS_AIR) {
        assert(!ticket && !(f.flags & PV_FLAG_TAPPABLE));
        pv_drag(ctx, f.base.x, f.base.y);
        const PvFrameEx held = step(0);
        assert((held.flags & PV_FLAG_HELD) && !(held.flags & (PV_FLAG_AIRBORNE | PV_FLAG_CROSS_AIR)));
        printf("grab %u %u\n", f.event, f.physical);
    } else {
        assert(ticket && (f.flags & PV_FLAG_CAN_PAT));
        const int32_t effect = pv_commit_touch(ctx, ticket);
        assert(effect >= 0 && pv_commit_touch(ctx, ticket) == PV_PACK_REJECTED);
        assert(step(0).event == PV_EVT_TOUCH_PAT);
        printf("pat %u %u %d\n", f.event, f.physical, effect);
    }
    assert(!state().phase);
    finish();
    exit(0);
}

static void record(PvFrameEx f) {
    if (trace.event && f.event != trace.event) {
        assert(now > since && trace.until <= now - since);
        if (trace.event >= PV_EVT_LEDGE_FISH && trace.event <= PV_EVT_CORNER_NEST) {
            assert(f.event >= PV_EVT_POSE_BASE && f.event <= PV_EVT_POSE_STAND);
            resumed = f.event;
            /* A 60 Hz observer can first notice the end up to 16 ms late.
             * The 1 ms and next_ms replays require the entire 2 s floor. */
            quiet_end = now + 2000 - (cadence == 60 ? 16u : 0u);
        }
        printf("end %u %u\n", now, trace.event);
        memset(&trace, 0, sizeof trace);
    }
    if (now < quiet_end) assert(f.event == resumed && !(f.flags & PV_FLAG_TRANSITION));
    if (f.event < PV_EVT_LEDGE_HIDE) return;
    assert(!f.base.reduced && !f.zone_set && !(f.flags & PV_FLAG_TRANSITION));
    if (!trace.event) {
        since = now;
        trace.name = "beat";
        printf("start %u %u\n", now, f.event);
    }
    if (pressed_event == f.event && pressed_tile == f.base.tile) press(f);
    sample(&trace, f, now - since);
}

static uint32_t delay(PvFrameEx f, uint32_t limit) {
    assert(now < limit);
    uint32_t dt = f.base.next_ms;
    if (cadence == 1) dt = 1;
    if (cadence == 60) {
        const uint32_t phase = now % 50u;
        dt = (phase < 16 ? 16u : phase < 33 ? 33u : 50u) - phase;
    }
    return !dt || dt > limit - now ? limit - now : dt;
}

static void advance(PvFrameEx f, uint32_t dt) {
    assert(dt > 0);
    record(f);
    step(dt);
    now += dt;
}

static void watch(uint32_t until) {
    while (now < until) {
        PvFrameEx f = step(0);
        if (f.flags & PV_FLAG_LEDGE_DUE) {
            const PvLedgeState due = state();
            assert(due.phase == PV_LEDGE_PHASE_CORNER && !pv_support(ctx));
            assert(!call(PV_LEDGE_VERIFY, due.token, NULL, 0).phase);
            f = step(0);
            assert(f.event == PV_EVT_CORNER_NEST);
        }
        advance(f, delay(f, until));
    }
}

static void observe(const PvWindow *rows, uint32_t count, uint32_t samples) {
    const PvFrameEx origin = step(0);
    for (uint32_t i = 0; i < samples; ++i) {
        assert(!call(PV_LEDGE_SAMPLE, 0, rows, count).phase);
        watch(now + 200);
        const PvFrameEx f = step(0);
        assert(f.base.x == origin.base.x && f.base.y == origin.base.y && pv_support(ctx) == 1);
    }
}
#endif
