/* The host supplies only fictitious geometry at the requested times.
 * No command can directly select a roam clip. */
#include "replay-scene.h"

static uint32_t cadence;

static uint32_t energy(void) {
    PvLifeSnapshot s = {0};
    assert(!pv_life_snapshot(ctx, &s));
    return s.energy;
}

static void fresh(const PvWindow *w) {
    assert(!pv_roam_scene(ctx, epoch, PV_ROAM_FRESH, w, 1));
    assert(!(step(0).flags & PV_FLAG_SCENE_DUE));
}

static PvFrameEx survey(int expect) {
    assert(!pv_roam_scene(ctx, epoch, PV_ROAM_READY, NULL, 0));
    assert(pv_roam_scene(ctx, epoch, PV_ROAM_FRESH, NULL, 0) == PV_PACK_REJECTED);
    PvFrameEx f = step(0);
    uint32_t t = 0;
    while (t < 60000 && !(f.flags & PV_FLAG_SCENE_DUE)) {
        assert(!(f.flags & PV_FLAG_ROAM_AIR));
        assert(f.event < PV_EVT_ROAM_FLY_READY);
        if (expect) assert(f.base.next_ms);
        const uint32_t dt = f.base.next_ms && f.base.next_ms < 100 ? f.base.next_ms : 100;
        f = step(dt);
        t += dt;
    }
    assert(!!(f.flags & PV_FLAG_SCENE_DUE) == expect);
    if (expect) {
        assert(t >= 25000 && f.base.next_ms && f.base.next_ms <= 150);
        assert(f.flags & PV_FLAG_IDLE);
    }
    return f;
}

static uint32_t interval(uint32_t t, uint32_t tick, uint32_t next) {
    if (cadence == 60) return tick * 1000u / 60u - t;
    return cadence == 1 ? 1u : next;
}

static void launch(const char *mode, int hop, int left) {
    const uint32_t ready = hop ? PV_EVT_ROAM_HOP_READY : PV_EVT_ROAM_FLY_READY;
    const PvFrameEx origin = survey(1);
    const double foot = size * (double)info.baseline / info.cell;
    const double b = size * 5. / 6.;
    const double y = 720. - size - b * (hop ? .4 : 2.4);
    /* A short exposed ledge over the current position. Either endpoint is
     * within hop range. The flight has enough headroom for a full descent. */
    const double x = fmax(0., fmin(1000. - 2 * size, origin.base.x - .5 * size));
    const PvWindow w = {7, x, y + foot, x + 2 * size, 740};
    fresh(&w);
    assert(pv_roam_scene(ctx, epoch, PV_ROAM_FRESH, &w, 1) == PV_PACK_REJECTED);
    if (!strcmp(mode, "too_high")) {
        fputs("declined\n", stdout);
        const PvFrameEx f = step(350);
        assert(!(f.flags & (PV_FLAG_SCENE_DUE | PV_FLAG_ROAM_AIR)));
        assert(f.event < PV_EVT_ROAM_FLY_READY && !pv_support(ctx));
        return;
    }
    assert(!(step(349).flags & PV_FLAG_SCENE_DUE));
    assert(step(1).flags & PV_FLAG_SCENE_DUE);
    fresh(&w);
    const uint32_t before = energy();
    Trace trace = {0};
    trace.name = "roam";
    PvFrameEx f = step(0);
    const uint32_t flip = f.base.facing_left;
    for (uint32_t t = 0, tick = 0; t < 620;) {
        assert(f.event == ready && !(f.flags & (PV_FLAG_AIRBORNE | PV_FLAG_SCENE_DUE | PV_FLAG_TRANSITION)));
        assert(f.base.x == origin.base.x && f.base.y == origin.base.y && f.base.facing_left == flip);
        sample(&trace, f, t);
        uint32_t dt = interval(t, ++tick, f.base.next_ms);
        if (dt > 620 - t) dt = 620 - t;
        t += dt;
        f = step(dt);
    }
    assert((f.flags & PV_FLAG_SCENE_DUE) && energy() == before);
    fresh(&w);
    assert(energy() + (hop ? 6u : 10u) == before);

    const uint32_t apex = hop ? 245 : 640, land = hop ? 387 : 814;
    uint32_t last = 0;
    f = step(0);
    for (uint32_t t = 0, tick = 0; t < land;) {
        assert(f.event == ready + (t < apex ? 1u : 2u));
        assert((f.flags & PV_FLAG_ROAM_AIR) && (f.flags & PV_FLAG_AIRBORNE));
        assert(!(f.flags & (PV_FLAG_TRANSITION | PV_FLAG_TAPPABLE | PV_FLAG_SCENE_DUE)));
        assert(f.base.facing_left == flip && !f.zone_set && !pv_support(ctx));
        assert(!pv_probe_touch_v2(ctx, &f, .5, .5));
        sample(&trace, f, 620 + t);
        uint32_t dt = interval(t, ++tick, f.base.next_ms);
        if (dt > land - t) dt = land - t;
        if (t + dt - last >= 80) {
            const int reduce = !strcmp(mode, "reduce_air");
            if (reduce || !strcmp(mode, "failed")) {
                if (reduce) command(PV_CMD_REDUCE);
                else assert(!pv_roam_scene(ctx, epoch, PV_ROAM_FAILED, NULL, 0));
                const PvFrameEx fall = step(0);
                assert(fall.event == PV_EVT_AIR_FALL && fall.base.reduced == (uint32_t)reduce);
                assert(fall.base.x == f.base.x && fall.base.y == f.base.y);
                assert(!(fall.flags & (PV_FLAG_ROAM_AIR | PV_FLAG_TRANSITION | PV_FLAG_TAPPABLE)));
                printf("fallback %u %u %u %u %u\n", t, fall.event, fall.base.action, fall.base.tile, fall.physical);
                step(4000);
                assert(!pv_support(ctx) && step(0).base.y == 720. - size);
                return;
            }
            fresh(&w);
            last = t;
        }
        t += dt;
        f = step(dt);
    }
    assert(pv_support(ctx) == w.id && fabs(f.base.y + foot - w.top) < 1e-6);
    assert(f.event == PV_EVT_LAND_CATCH_LEDGE && !(f.flags & PV_FLAG_AIRBORNE));
    assert(f.base.facing_left == flip && flip == (uint32_t)((f.base.x < origin.base.x) != left));
    sample(&trace, f, 620 + land);
    assert(step(349).event == PV_EVT_LAND_CATCH_LEDGE);
    assert(step(1).event == PV_EVT_POSE_BASE && pv_support(ctx) == w.id);
}

int main(int argc, char **argv) {
    assert(argc == 4 || argc == 5);
    start(argv[1]);
    cadence = (uint32_t)atoi(argv[2]);
    const char *mode = argv[3];
    if (!strcmp(mode, "reduced")) {
        command(PV_CMD_REDUCE);
        survey(0);
    } else if (!strcmp(mode, "absent")) {
        for (uint32_t code = PV_EVT_ROAM_FLY_READY; code <= PV_EVT_ROAM_HOP_DOWN; ++code) {
            uint32_t kind = PV_PACK_NONE;
            assert(!pv_pack_capability(pack, code, &kind) && kind == PV_CAP_NONE);
        }
        survey(0);
    } else {
        launch(mode, !strcmp(mode, "hop"), argc == 5 && !strcmp(argv[4], "left"));
    }
    finish();
    return 0;
}
