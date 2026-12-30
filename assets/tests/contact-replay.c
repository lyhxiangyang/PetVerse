/* Public input only. Keep wall contacts, main animation clocks and cues in
 * the same run so a clipped or replaced pose can't pass via metadata. */
#include "replay-scene.h"

static uint32_t cadence;

static void release(double x, double y, double vx, double vy) {
    pv_drag(ctx, x, y);
    assert(step(0).flags & PV_FLAG_HELD);
    pv_release_2d(ctx, vx, vy);
}

static void observe(const char *name, uint32_t duration) {
    Trace trace = {0};
    trace.name = name;
    PvFrameEx f = step(0);
    for (uint32_t t = 0, tick = 0; t < duration;) {
        sample(&trace, f, t);
        if (f.flags & (PV_FLAG_EDGE | PV_FLAG_AIRBORNE)) {
            assert(!f.zone_set && !(f.flags & PV_FLAG_TAPPABLE));
            assert(!pv_probe_touch_v2(ctx, &f, .5, .5));
        }
        if (f.event == PV_EVT_EDGE_PEEK || f.event == PV_EVT_EDGE_CLIMB)
            assert(f.base.x == (f.base.facing_left ? 1000. - size : 0.));
        if (f.event == PV_EVT_EDGE_HANG) assert(f.base.y == 0.);
        uint32_t dt = cadence == 60 ? (++tick * 1000u / 60u - t) : cadence ? 1 : f.base.next_ms;
        if (dt > duration - t) dt = duration - t;
        t += dt;
        f = step(dt);
    }
}

static void edges(int sign) {
    const double edge = sign < 0 ? 0. : 1000. - size;
    const double x = edge - sign * 5.;
    release(x, 224, 0, 0);
    observe("side", 5370);
    assert(step(0).event == PV_EVT_POSE_BASE && step(0).base.y == 720. - size);

    release(x, 5, 0, 0);
    observe("top", 4167);
    assert(step(0).event == PV_EVT_AIR_GLIDE);

    release(edge - sign * 100., 400, sign * 640., -640);
    observe("wall_up", 530);
    assert(step(0).event == PV_EVT_EDGE_CLIMB);
    release(edge - sign * 32., 224, sign * 640., 0);
    observe("wall_down", 350);
    assert(step(0).event == PV_EVT_EDGE_CLIMB);

    pv_drag(ctx, 400, 200);
    observe("unhook", 170);
    assert(step(0).event == PV_EVT_DRAG_HOLD);
    pv_cancel_drag(ctx);
}

static void cues(void) {
    const double floor_y = 720. - size;
    release(400, floor_y, 0, -640);
    observe("rise", size == 96 ? 320 : 309);
    assert(step(0).event == PV_EVT_AIR_APEX);
    release(400, 224, 640, 0);
    observe("level", 80);
    release(400, 224, 0, 640);
    observe("down", 80);
    release(400, floor_y - size, 0, 0); /* 1.2 B, no cue */
    /* Below the 1.5 B glide threshold, sqrt(1.2/10) s to the floor. */
    observe("fall", 347);
    assert(step(0).event == PV_EVT_LAND_HARD);

    for (int blocked = 0; blocked <= 1; ++blocked) {
        PvWindow w = {7, 100, 360, 900, 650};
        pv_windows(ctx, &w, 1);
        release(400, w.top - size * 250. / 256, 0, 0);
        assert(step(350).event == PV_EVT_POSE_BASE && pv_support(ctx) == w.id);
        w.right = 140;
        pv_windows(ctx, blocked ? &w : NULL, (uint32_t)blocked);
        assert(!pv_support(ctx));
        observe(blocked ? "blocked" : "lost", 167);
        assert(step(0).event == PV_EVT_AIR_GLIDE);
    }

    pv_windows(ctx, NULL, 0);
    release(50, floor_y, -450, 0);
    assert(step(350).event == PV_EVT_POSE_BASE);
    command(PV_CMD_WALK);
    for (uint32_t t = 0; t < 1500 && step(0).event != PV_EVT_TRAVEL_TURN; ++t) step(1);
    assert(step(0).event == PV_EVT_TRAVEL_TURN);
    observe("turn", 80);
    assert(step(0).event == PV_EVT_TRAVEL_WALK);
}

static void no_grip(void) {
    release(5, 224, 0, 0);
    assert(step(0).flags & PV_FLAG_AIRBORNE);
    assert(step(125).event == PV_EVT_AIR_FALL);
    release(5, 5, 0, 0);
    assert(step(0).flags & PV_FLAG_AIRBORNE);
    assert(step(125).event == PV_EVT_AIR_FALL);
    release(1000. - size - 32, 224, 640, 0);
    assert((step(350).flags & (PV_FLAG_AIRBORNE | PV_FLAG_EDGE)) == PV_FLAG_AIRBORNE);
}

int main(int argc, char **argv) {
    assert(argc == 4);
    start(argv[1]);
    cadence = (uint32_t)atoi(argv[2]);
    const int sign = atoi(argv[3]);
    if (sign) {
        assert(pv_pack_is_bundled(pack));
        edges(sign);
        cues();
        command(PV_CMD_REDUCE);
        no_grip();
    } else {
        assert(!pv_pack_is_bundled(pack));
        no_grip();
    }
    finish();
    return 0;
}
