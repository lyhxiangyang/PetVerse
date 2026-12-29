/* Synthetic clock and windows only. Emit changes, never a path or identity. */
#ifndef PETVERSE_REPLAY_SCENE_H
#define PETVERSE_REPLAY_SCENE_H
#include "replay-input.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static PvPackInfo info;
static PvPack *pack;
static uint32_t size;
static uint64_t epoch;
static void *ctx;

static PvFrameEx step(uint32_t ms) {
    PvFrameEx f;
    assert(!pv_step_v2(ctx, ms, &f));
    assert(f.input_stamp && !f.reserved && f.base.adopted && f.base.size == size);
    assert(f.clip < info.clip_count && f.base.action == f.clip + 1);
    assert(f.base.tile < info.logical_count && pv_pack_uses_tile(pack, f.physical));
    return f;
}

static void command(uint32_t cmd) {
    assert(!pv_command(ctx, epoch, cmd));
}

static void start(const char *points) {
    PvIdentity id = {0};
    PvProactiveState state = {0};
    pack = read_pack(&info);
    size = (uint32_t)atoi(points);
    assert(size == 96 || size == 104);
    assert(!pv_open_pack_ex(":memory:", pack, PV_OPEN_PREVIEW, &ctx));
    pv_bounds(ctx, 0, 0, 1000, 720);
    assert(!pv_life_sync(ctx, 1735689600000LL, 480, 0));
    assert(!pv_adopt(ctx, ""));
    assert(!pv_identity(ctx, &id) && id.epoch);
    epoch = id.epoch;
    command(PV_CMD_RECOVER);
    command(size == 96 ? PV_CMD_SIZE_96 : PV_CMD_SIZE_104);
    assert(step(0).event == PV_EVT_POSE_BASE);
    assert(pv_proactive_set(ctx, epoch, PV_PRO_ON) == PV_PACK_REJECTED);
    assert(!pv_proactive_state(ctx, &state) && !state.options && !state.next_ms && !state.token);
    assert(state.flags == PV_PRO_HAS_EXAMPLES);
}

static void finish(void) {
    pv_close(ctx);
    pv_pack_close(pack);
}

typedef struct {
    const char *name;
    uint32_t until, event, clip, logical, tile, flip, join;
} Trace;

static void sample(Trace *s, PvFrameEx f, uint32_t t) {
    const uint32_t join = f.flags & PV_FLAG_TRANSITION;
    if (!t || f.event != s->event || f.clip != s->clip || f.base.tile != s->logical || f.physical != s->tile ||
        f.base.facing_left != s->flip || join != s->join) {
        /* Every previously advertised wake has to respect this change. */
        assert(s->until <= t);
        s->event = f.event;
        s->clip = f.clip;
        s->logical = f.base.tile;
        s->tile = f.physical;
        s->flip = f.base.facing_left;
        s->join = join;
        printf("%s %u %u %u %u %u %u %u\n", s->name, t, f.event, f.base.action,
               f.base.tile, f.physical, s->flip, join);
    }
    assert(f.base.next_ms);
    if (s->until < t + f.base.next_ms) s->until = t + f.base.next_ms;
}
#endif
