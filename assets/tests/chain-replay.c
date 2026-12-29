/* Synthetic in-memory host. The Node side checks the same sampled physical
 * cells and chosen presses against the original and rasterized artwork. */
#include "replay-show.h"

static void rejected(uint64_t generation, uint64_t token, uint32_t op,
                     const PvFrameEx *drawn, int32_t error) {
    PvChainState state;
    memset(&state, 0xff, sizeof state);
    assert(pv_chain(ctx, generation, token, op, drawn, &state) == error);
    assert(!state.phase && !state.event && !state.mark && !state.left_ms);
    assert(!state.token && state.u == 0. && state.v == 0.);
}

static uint64_t press(const char *tag, PvFrameEx f, double u, double v) {
    assert(f.event == PV_EVT_POSE_BASE && f.zone_set && (f.flags & PV_FLAG_TAPPABLE));
    assert(!(f.flags & PV_FLAG_TRANSITION));
    const uint64_t ticket = pv_probe_touch_v2(ctx, &f, u, v);
    assert(ticket && !hint().phase);
    printf("%s %u %u %u %u\n", tag, f.base.tile, f.physical, f.base.facing_left, f.zone_set);
    return ticket;
}

static void commit(uint64_t ticket) {
    const int32_t effect = pv_commit_touch(ctx, ticket);
    assert(effect >= 0 && pv_commit_touch(ctx, ticket) == PV_PACK_REJECTED);
    printf("fx %d\n", effect);
}

static PvChainState present(uint32_t cadence, uint32_t t) {
    PvFrameEx f = step(0);
    while (f.flags & PV_FLAG_TRANSITION) {
        assert(t < 4000 && !f.zone_set && !hint().phase);
        const uint32_t dt = delta(f, t, cadence);
        f = step(dt);
        t += dt;
    }
    const PvChainState ready = hint();
    assert(f.event == PV_EVT_POSE_BASE && f.zone_set && (f.flags & PV_FLAG_TAPPABLE));
    assert(ready.phase == PV_CHAIN_PHASE_READY && ready.token && ready.left_ms && ready.left_ms <= 250);
    assert(f.base.next_ms && f.base.next_ms <= ready.left_ms);
    assert(chain(PV_CHAIN_ENABLE, 0, NULL).token == ready.token);
    printf("ready %u %u %u %u %u %u %u %.17g %.17g\n", t, ready.left_ms, f.base.tile,
           f.physical, f.base.facing_left, ready.mark, ready.event, ready.u, ready.v);
    const PvChainState state = chain(PV_CHAIN_PRESENT, ready.token, &f);
    assert(state.phase == PV_CHAIN_PHASE_SHOWN && state.token == ready.token && state.left_ms == 6000);
    assert(state.u == ready.u && state.v == ready.v && state.mark == ready.mark && state.event == ready.event);
    rejected(epoch, ready.token, PV_CHAIN_PRESENT, &f, PV_PACK_REJECTED);
    rejected(epoch + 1u, ready.token, PV_CHAIN_DISMISS, NULL, PV_STALE_EPOCH);
    rejected(epoch, ready.token + 1u, PV_CHAIN_DISMISS, NULL, PV_PACK_REJECTED);
    assert(hint().token == ready.token);
    return state;
}

static void run(char **args) {
    const uint32_t cadence = (uint32_t)atoi(args[2]);
    const char *scenario = args[3];
    const int mode = atoi(args[4]);
    const int sign = atoi(args[5]);
    void *denied = NULL;
    assert(pv_open_pack_ex("denied.sqlite3", pack, PV_OPEN_PREVIEW, &denied) == PV_PACK_INVALID_ARG && !denied);
    if (!pv_pack_is_bundled(pack)) {
        assert(pv_open_pack_ex("denied.sqlite3", pack, PV_OPEN_SINGLE, &denied) == PV_PACK_MISMATCH && !denied);
        assert(pv_open_pack_ex(":memory:", pack, PV_OPEN_LOCAL, &denied) == PV_PACK_MISMATCH && !denied);
    }
    uint32_t pair, repeat;
    assert(!pv_pack_capability(pack, PV_EVT_CHAIN_PAIR, &pair));
    assert(!pv_pack_capability(pack, PV_EVT_CHAIN_REPEAT, &repeat));
    printf("pack %u %u %u %u\n", info.schema, pv_pack_is_bundled(pack), pair, repeat);
    if (strcmp(scenario, "disabled")) assert(!chain(PV_CHAIN_ENABLE, 0, NULL).phase);
    pv_drag(ctx, 400., 720. - size);
    pv_release_2d(ctx, 450. * sign, 0);
    step(350);
    if (mode & 1) command(PV_CMD_REDUCE);
    if (mode & 2) command(PV_CMD_PAUSE);
    PvFrameEx f = step(0);
    assert(f.base.paused == (uint32_t)(mode >> 1) && f.base.reduced == (uint32_t)(mode & 1));
    if (!strcmp(scenario, "bare")) {
        assert(!f.zone_set && !pair && !repeat && !hint().phase);
        assert(!pv_probe_touch_v2(ctx, &f, .5, .5));
        return;
    }
    commit(press("source", f, atof(args[6]), atof(args[7])));
    const uint32_t first = show("first", PV_EVT_TOUCH_PART, cadence);
    if (!strcmp(scenario, "absent") || !strcmp(scenario, "disabled")) {
        for (uint32_t i = 0; i < 500; ++i) {
            assert(!hint().phase);
            step(1);
        }
        return;
    }
    const PvChainState state = present(cadence, first);
    command(PV_CMD_ENTER);
    const uint32_t delay = (uint32_t)atoi(args[10]);
    f = step(delay);
    assert(f.event == PV_EVT_POSE_BASE && !(f.flags & (PV_FLAG_HOVER_PENDING | PV_FLAG_HOVER_GREETING)));
    if (delay < 6000) {
        assert(hint().token == state.token && hint().left_ms == 6000u - delay);
        assert(f.base.next_ms && f.base.next_ms <= 6000u - delay);
        if (mode) assert(f.base.next_ms == 6000u - delay);
    } else assert(!hint().phase);
    if (!strcmp(scenario, "dismiss")) {
        assert(!chain(PV_CHAIN_DISMISS, state.token, NULL).phase);
        /* Same drawn frame, before another positive step. */
    }
    const uint64_t ticket = press("target", f, atof(args[8]), atof(args[9]));
    rejected(epoch, state.token, PV_CHAIN_DISMISS, NULL, PV_PACK_REJECTED);
    if (!strcmp(scenario, "cancel")) {
        pv_cancel_touch(ctx, ticket);
        assert(pv_commit_touch(ctx, ticket) == PV_PACK_REJECTED && !hint().phase);
        assert(step(500).event == PV_EVT_POSE_BASE);
        return;
    }
    if (!strcmp(scenario, "reset")) assert(!chain(PV_CHAIN_RESET, 0, NULL).phase);
    step((uint32_t)atoi(args[11]));
    commit(ticket);
    if (delay >= 6000 || strcmp(scenario, "complete")) {
        f = step(0);
        assert(f.event == PV_EVT_TOUCH_PART);
        printf("ordinary %u\n", f.base.action);
        return;
    }
    show("finish", state.event, cadence);
    assert(!hint().phase);
    assert(step(250).event == PV_EVT_POSE_BASE && !hint().phase);
}

int main(int argc, char **argv) {
    assert(argc == 12);
    start(argv[1]);
    run(argv);
    finish();
    return 0;
}
