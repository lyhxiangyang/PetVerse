/* Feed only panel operations and elapsed time. Both shows must come from
 * pv_step_v2, never a manual clip, a guessed action number or a mock frame. */
#include "replay-show.h"
#include <stddef.h>

_Static_assert(sizeof(PvBubbleState) == 24 && offsetof(PvBubbleState, token) == 0 &&
               offsetof(PvBubbleState, round) == 8 && offsetof(PvBubbleState, phase) == 12 &&
               offsetof(PvBubbleState, size_permille) == 16 && offsetof(PvBubbleState, flags) == 20,
               "Bubble API 1 layout");

static const int64_t morning = 1704099600000LL;

/* Only exact bundled bytes are allowed to open a seeded scratch profile. */
static void builtin(const char *points, int init) {
    const char *path = init ? "initial.sqlite3" : "trial.sqlite3";
    PvIdentity prior, id;
    pack = read_pack(&info);
    assert(info.schema == 7u && pv_pack_is_bundled(pack));
    assert(!pv_local_identity(path, &prior));
    assert(!pv_open_pack_ex(path, pack, PV_OPEN_SINGLE, &ctx));
    assert(!pv_life_sync(ctx, morning, 0, 0));
    if (init) {
        assert(!prior.epoch && !pv_adopt(ctx, ""));
        return;
    }
    assert(!pv_identity(ctx, &id) && id.epoch && prior.epoch == id.epoch);
    assert(!strcmp(prior.instance_id, id.instance_id));
    epoch = id.epoch;
    size = (uint32_t)atoi(points);
    assert(size == 96u || size == 104u);
    if (size == 104u) command(PV_CMD_SIZE_104);
    pv_bounds(ctx, 0, 0, 1000, 720);
    command(PV_CMD_RECOVER);
}

static PvBubbleState call(uint64_t token, uint32_t round_id, uint32_t op) {
    PvBubbleState out;
    assert(!pv_bubble(ctx, epoch, token, round_id, op, &out));
    assert(!!out.token == !!out.phase);
    if (!out.phase) assert(!out.round && !out.size_permille);
    return out;
}

static PvBubbleState state(void) {
    return call(0, 0, PV_BUBBLE_STATE);
}

static void reject(uint64_t generation, uint64_t token, uint32_t round_id, uint32_t op, int32_t code) {
    const PvBubbleState before = state();
    PvBubbleState out;
    memset(&out, 0xff, sizeof out);
    assert(pv_bubble(ctx, generation, token, round_id, op, &out) == code);
    assert(!out.token && !out.round && !out.phase && !out.flags && !out.size_permille);
    out = state();
    assert(!memcmp(&before, &out, sizeof out));
}

static uint64_t open_panel(void) {
    assert(state().flags & PV_BUBBLE_CAN_OPEN);
    const PvBubbleState s = call(0, 0, PV_BUBBLE_OPEN);
    assert(s.phase == PV_BUBBLE_IDLE && !s.round && !s.size_permille && (s.flags & PV_BUBBLE_CAN_BLOW));
    assert(!(s.flags & (PV_BUBBLE_CAN_OPEN | PV_BUBBLE_CAN_WIND)));
    return s.token;
}

static void capabilities(void) {
    uint32_t lift, pop, cross, echo;
    assert(!pv_pack_capability(pack, PV_EVT_BUBBLE_LIFT, &lift));
    assert(!pv_pack_capability(pack, PV_EVT_BUBBLE_POP, &pop));
    assert(!pv_pack_capability(pack, PV_EVT_CROSS_READY, &cross));
    assert(!pv_pack_capability(pack, PV_EVT_ECHO_FIRST, &echo));
    assert(lift == pop && (lift == PV_CAP_NONE || lift == PV_CAP_DIRECT));
    assert(!!(state().flags & PV_BUBBLE_AVAILABLE) == !!lift);
    printf("pack %u %u %u %u %u %u\n", info.schema, pv_pack_is_bundled(pack), lift, pop, cross, echo);
}

static void stationary(uint32_t dt, uint32_t phase, uint32_t amount, uint32_t wake) {
    const PvFrameEx f = step(dt);
    const PvBubbleState s = state();
    assert(s.phase == phase && s.size_permille == amount);
    assert(f.event == PV_EVT_POSE_BASE && !(f.flags & (PV_FLAG_TRANSITION | PV_FLAG_HOVER_ELIGIBLE)));
    assert(f.base.next_ms == wake);
}

static void rounds(uint32_t cadence, int reduced) {
    const uint64_t token = open_panel();
    const PvBubbleState held = call(token, 0, PV_BUBBLE_BEGIN);
    assert(held.round == 1 && held.phase == PV_BUBBLE_BLOWING && held.size_permille == 250);
    stationary(0, PV_BUBBLE_BLOWING, 250, reduced ? 600u : 180u);
    if (reduced) {
        stationary(599, PV_BUBBLE_BLOWING, 250, 1);
        stationary(1, PV_BUBBLE_BLOWING, 600, 600);
        stationary(599, PV_BUBBLE_BLOWING, 600, 1);
        stationary(1, PV_BUBBLE_BLOWING, 1000, 3800);
    } else {
        stationary(180, PV_BUBBLE_BLOWING, 250, 33);
        stationary(1419, PV_BUBBLE_BLOWING, 999, 1);
        stationary(1, PV_BUBBLE_BLOWING, 1000, 3400);
    }
    const PvBubbleState wait = call(token, 1, PV_BUBBLE_RELEASE);
    assert(wait.round == 1 && (wait.flags & PV_BUBBLE_CAN_WIND));
    stationary(0, PV_BUBBLE_WAIT_WIND, 1000, 2400);
    reject(epoch, token, 1, PV_BUBBLE_RELEASE, PV_PACK_REJECTED);
    stationary(2399, PV_BUBBLE_WAIT_WIND, 1000, 1);
    const PvBubbleState lift = call(token, 1, PV_BUBBLE_WIND);
    assert(lift.phase == PV_BUBBLE_LIFTING && lift.size_permille == 1000);
    reject(epoch, token, 1, PV_BUBBLE_WIND, PV_PACK_REJECTED);
    reject(epoch, token, 1, PV_BUBBLE_FIXED, PV_PACK_REJECTED);
    printf("wake %u\n", step(0).base.next_ms);
    show("lift", PV_EVT_BUBBLE_LIFT, cadence);
    assert(state().phase == PV_BUBBLE_READY && !state().size_permille);

    const PvBubbleState fixed = call(token, 1, PV_BUBBLE_FIXED);
    assert(fixed.round == 2 && (fixed.flags & PV_BUBBLE_CAN_WIND));
    stationary(0, PV_BUBBLE_WAIT_WIND, 600, 2400);
    reject(epoch, token, 1, PV_BUBBLE_WIND, PV_PACK_REJECTED);
    reject(epoch, token, 1, PV_BUBBLE_RESET, PV_PACK_REJECTED);
    stationary(2399, PV_BUBBLE_WAIT_WIND, 600, 1);
    assert(step(1).event == PV_EVT_BUBBLE_POP);
    assert(state().phase == PV_BUBBLE_POPPING && state().size_permille == 600);
    reject(epoch, token, 2, PV_BUBBLE_WIND, PV_PACK_REJECTED);
    reject(epoch, token, 2, PV_BUBBLE_BEGIN, PV_PACK_REJECTED);
    printf("wake %u\n", step(0).base.next_ms);
    show("pop", PV_EVT_BUBBLE_POP, cadence);
    const PvBubbleState ready = state();
    assert(ready.phase == PV_BUBBLE_READY && ready.token == token && ready.round == 2);
    assert((ready.flags & PV_BUBBLE_CAN_BLOW) && !ready.size_permille);
    reject(epoch, token, 2, PV_BUBBLE_CLOSE, PV_PACK_INVALID_ARG);
    assert(!call(token, 0, PV_BUBBLE_CLOSE).phase);
}

#include "bubble-interrupt.h"

static void face(int sign) {
    pv_drag(ctx, 400., 720. - size);
    pv_release_2d(ctx, 450. * sign, 0.);
    assert(step(350).event == PV_EVT_POSE_BASE);
}

int main(int argc, char **argv) {
    assert(argc == 6);
    const int init = !strcmp(argv[2], "init");
    const int single = init || !strcmp(argv[2], "seed");
    if (single) builtin(argv[1], init);
    else start(argv[1]);
    if (!init) {
        capabilities();
        if (!strcmp(argv[2], "absent")) {
            assert(!state().flags);
            reject(epoch, 0, 0, PV_BUBBLE_OPEN, PV_PACK_REJECTED);
            assert(!state().phase);
        } else {
            const int sign = atoi(argv[4]), reduced = atoi(argv[5]);
            face(sign);
            if (reduced) command(PV_CMD_REDUCE);
            assert(step(0).base.reduced == (uint32_t)reduced);
            assert(!!(state().flags & PV_BUBBLE_REDUCED) == !!reduced);
            if (!strcmp(argv[2], "interrupt")) {
                interruptions();
                for (int lift = 1; lift >= 0; --lift) {
                    for (int close_first = 0; close_first <= 1; ++close_first) {
                        /* RECOVER resets facing. In reduced mode, place
                         * gently to keep the direction set before REDUCE. */
                        face(reduced ? 0 : sign);
                        press(lift, close_first);
                    }
                }
            } else {
                assert(single || !strcmp(argv[2], "preview"));
                rounds((uint32_t)atoi(argv[3]), reduced);
            }
        }
    }
    if (single) assert(!pv_life_sync(ctx, morning, 0, PV_HOST_EXIT));
    finish();
    return 0;
}
