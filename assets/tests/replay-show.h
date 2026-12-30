/* Shared timing for stationary performances. Input happens between samples,
 * so each observation clock starts at the successful public API call. */
#ifndef PETVERSE_REPLAY_SHOW_H
#define PETVERSE_REPLAY_SHOW_H
#include "replay-scene.h"

static PvChainState chain(uint32_t op, uint64_t token, const PvFrameEx *drawn) {
    PvChainState state;
    assert(!pv_chain(ctx, epoch, token, op, drawn, &state));
    if (!state.phase) {
        assert(!state.token && state.u == 0. && state.v == 0. && !state.mark && !state.event && !state.left_ms);
    }
    return state;
}

static PvChainState hint(void) {
    return chain(PV_CHAIN_STATE, 0, NULL);
}

static uint32_t delta(PvFrameEx f, uint32_t t, uint32_t cadence) {
    assert(f.base.next_ms);
    if (cadence == 1u) return 1;
    if (cadence == 60u) return ((t * 60u + 59u) / 1000u + 1u) * 1000u / 60u - t;
    assert(!cadence);
    return f.base.next_ms;
}

static uint32_t show(const char *name, uint32_t event, uint32_t cadence) {
    Trace trace = {0};
    trace.name = name;
    PvFrameEx f = step(0);
    uint32_t t = 0;
    while (f.event == event) {
        assert(t < 4000 && !hint().phase);
        if (event == PV_EVT_CHAIN_PAIR || event == PV_EVT_CHAIN_REPEAT ||
            event == PV_EVT_BUBBLE_LIFT || event == PV_EVT_BUBBLE_POP) {
            assert(!f.zone_set && !(f.flags & PV_FLAG_TRANSITION));
        }
        sample(&trace, f, t);
        const uint32_t dt = delta(f, t, cadence);
        f = step(dt);
        t += dt;
    }
    assert(t && trace.until <= t && f.event == PV_EVT_POSE_BASE);
    printf("end %u %u\n", event, t);
    return t;
}
#endif
