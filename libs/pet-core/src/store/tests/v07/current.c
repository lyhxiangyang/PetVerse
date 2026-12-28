/* The actual candidate ABI, with a synthetic clock and synthetic gate only. */
#include "pet_core.h"
#include <assert.h>
#include <string.h>

static void preview(void *ctx) {
    PvProactiveState before, after;
    PvLifeSnapshot life, saved;
    assert(pv_proactive_state(ctx, &before) == 0 && (before.flags & PV_PRO_AVAILABLE));
    assert(pv_life_snapshot(ctx, &life) == 0);
    for (unsigned bubble = 1; bubble <= 6; ++bubble) {
        PvProactiveExample example;
        char text[PV_PRO_TEXT_CAPACITY];
        assert(pv_proactive_preview(ctx, bubble, 0, &example) == 0 && example.bubble == bubble);
        assert(pv_proactive_text(ctx, example.line_id, PV_PRO_TEXT, text, sizeof text) > 0);
        if (example.kind == PV_PRO_ASK)
            assert(pv_proactive_text(ctx, example.line_id, PV_PRO_RESPONSE, text, sizeof text) > 0);
    }
    assert(pv_proactive_state(ctx, &after) == 0 && memcmp(&before, &after, sizeof before) == 0);
    assert(pv_life_snapshot(ctx, &saved) == 0 && memcmp(&life, &saved, sizeof life) == 0);
}

static void goodnight(void *ctx) {
    const int64_t t = INT64_C(1704067200000) + 37 * 3600000;
    pv_bounds(ctx, 0, 0, 1000, 800);
    pv_event(ctx, 9);
    assert(pv_life_sync(ctx, t, 480, 0) == 0);
    assert(pv_proactive_set(ctx, PV_PRO_ON | PV_PRO_IDLE | PV_PRO_NIGHT) == 0);
    PvFrame frame;
    assert(pv_step(ctx, 180000, &frame) == 0);
    assert(pv_life_sync(ctx, t + 180000, 480, 0) == 0);
    PvProactiveState s;
    assert(pv_proactive_state(ctx, &s) == 0 && (s.flags & PV_PRO_SAMPLE));
    PvProactiveInput i = {.op = PV_PRO_POLL, .gate = PV_PRO_CLEAR,
                          .flags = PV_PRO_READY, .idle = PV_PRO_PAUSE};
    assert(pv_proactive_event(ctx, &i, &s) == 0 && s.phase == PV_PRO_PREPARED);
    i.token = s.token;
    i.op = PV_PRO_VERIFY;
    assert(pv_proactive_event(ctx, &i, &s) == 0 && s.phase == PV_PRO_VERIFIED);
    i.op = PV_PRO_SHOWN;
    i.flags |= PV_PRO_VISIBLE;
    i.idle = PV_PRO_NO_SAMPLE;
    assert(pv_proactive_event(ctx, &i, &s) == 0 && s.phase == PV_PRO_SHOWING);
    assert(s.kind == PV_PRO_SAY && s.remaining_ms == 6000 && s.missed == 2);
    assert(pv_step(ctx, 6000, &frame) == 0);
    assert(pv_life_sync(ctx, t + 186000, 480, 0) == 0);
    i.op = PV_PRO_EXPIRE;
    i.flags |= PV_PRO_CONTINUOUS;
    assert(pv_proactive_event(ctx, &i, &s) == 0 && s.phase == PV_PRO_NONE && s.missed == 2);
    assert(pv_life_sync(ctx, t + 186000, 480, PV_HOST_EXIT) == 0);
}

int main(int argc, char **argv) {
    assert(argc == 3 && pv_proactive_api_version() == 1);
    void *ctx = pv_open(argv[1]);
    assert(ctx);
    if (strcmp(argv[2], "preview") == 0) {
        preview(ctx);
    } else if (strcmp(argv[2], "revoke") == 0) {
        PvProactiveState s;
        assert(pv_proactive_state(ctx, &s) == 0 && s.options == 15 && s.missed == 2);
        assert(s.interval_ms == 10800000 && pv_proactive_set(ctx, 0) == 0);
    } else {
        assert(strcmp(argv[2], "night") == 0);
        goodnight(ctx);
    }
    pv_close(ctx);
    return 0;
}
