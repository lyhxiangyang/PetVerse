/* Panel interruption and press-order checks for the in-memory host. */
#ifndef PETVERSE_BUBBLE_INTERRUPT_H
#define PETVERSE_BUBBLE_INTERRUPT_H

static void lost_support(void) {
    const PvWindow edge = {7, 100, 360, 900, 650};
    PvLifeSnapshot before, after;
    pv_windows(ctx, &edge, 1);
    pv_drag(ctx, 400., edge.top - size * 250. / 256. + 2.);
    pv_release_2d(ctx, 0., 0.);
    assert(step(350).event == PV_EVT_POSE_BASE && pv_support(ctx) == 7);
    assert(!pv_life_snapshot(ctx, &before) && before.quiet_left_ms == 300000);
    const uint64_t token = open_panel();
    assert(call(token, 0, PV_BUBBLE_FIXED).phase == PV_BUBBLE_WAIT_WIND);
    assert(call(token, 1, PV_BUBBLE_WIND).phase == PV_BUBBLE_LIFTING);
    assert(step(2000).event == PV_EVT_POSE_BASE && state().phase == PV_BUBBLE_READY);
    assert(!pv_life_snapshot(ctx, &after) && after.quiet_left_ms == 298000);
    assert(before.calm_habit == after.calm_habit && before.play_habit == after.play_habit);
    assert(!before.reward_left_ms && !after.reward_left_ms);
    assert(call(token, 1, PV_BUBBLE_FIXED).phase == PV_BUBBLE_WAIT_WIND);
    pv_windows(ctx, NULL, 0);
    assert(!pv_support(ctx) && !state().phase && (step(0).flags & PV_FLAG_AIRBORNE));
    reject(epoch, token, 2, PV_BUBBLE_WIND, PV_PACK_REJECTED);
}

static void interruptions(void) {
    PvEchoState echo;
    assert(!pv_echo(ctx, epoch, 0, PV_ECHO_OPEN, &echo));
    reject(epoch, 0, 0, PV_BUBBLE_OPEN, PV_PACK_REJECTED);
    assert(!pv_echo(ctx, epoch, echo.token, PV_ECHO_CLOSE, &echo));
    const uint64_t original = open_panel();
    assert(pv_echo(ctx, epoch, 0, PV_ECHO_OPEN, &echo) == PV_PACK_REJECTED);
    assert(call(original, 0, PV_BUBBLE_BEGIN).round == 1);
    stationary(4999, PV_BUBBLE_BLOWING, 1000, 1);
    stationary(1, PV_BUBBLE_IDLE, 0, 12000);
    assert(state().flags & PV_BUBBLE_HOLD_EXPIRED);
    reject(epoch, original, 1, PV_BUBBLE_RELEASE, PV_PACK_REJECTED);
    for (int i = 0; i < 20; ++i) assert(state().phase == PV_BUBBLE_IDLE);
    stationary(11999, PV_BUBBLE_IDLE, 0, 1);
    step(1);
    assert(!state().phase);

    const uint64_t token = open_panel();
    assert(token != original);
    reject(epoch + 1u, token, 0, PV_BUBBLE_BEGIN, PV_STALE_EPOCH);
    reject(epoch, original, 0, PV_BUBBLE_CLOSE, PV_PACK_REJECTED);
    assert(call(token, 0, PV_BUBBLE_FIXED).round == 1);
    reject(epoch, original, 1, PV_BUBBLE_WIND, PV_PACK_REJECTED);
    assert(step(5000).event == PV_EVT_POSE_BASE && state().phase == PV_BUBBLE_READY);
    reject(epoch, token, 1, PV_BUBBLE_WIND, PV_PACK_REJECTED);
    assert(call(token, 1, PV_BUBBLE_BEGIN).round == 2);
    assert(call(token, 2, PV_BUBBLE_RESET).phase == PV_BUBBLE_IDLE);
    assert(call(token, 2, PV_BUBBLE_BEGIN).round == 3);
    assert(call(token, 3, PV_BUBBLE_RELEASE).size_permille == 250);
    assert(call(token, 3, PV_BUBBLE_RESET).phase == PV_BUBBLE_IDLE);
    stationary(11999, PV_BUBBLE_IDLE, 0, 1);
    step(1);
    assert(!state().phase);
    const uint64_t next = open_panel();
    assert(call(next, 0, PV_BUBBLE_BEGIN).round == 1);
    assert(!pv_play_reset(ctx, epoch) && !state().phase);
    reject(epoch, next, 1, PV_BUBBLE_RELEASE, PV_PACK_REJECTED);
    command(PV_CMD_PAUSE);
    reject(epoch, 0, 0, PV_BUBBLE_OPEN, PV_PACK_REJECTED);
    command(PV_CMD_RESUME);
    const uint32_t masks[] = {PV_HOST_HIDDEN, PV_HOST_ASLEEP, PV_HOST_FULLSCREEN, PV_HOST_LOCKED};
    for (size_t i = 0; i < sizeof masks / sizeof masks[0]; ++i) {
        const uint64_t held = open_panel();
        assert(call(held, 0, PV_BUBBLE_BEGIN).phase == PV_BUBBLE_BLOWING);
        assert(!pv_life_sync(ctx, 1735689600000LL, 480, masks[i]));
        assert(!state().phase && !step(0).base.next_ms);
        reject(epoch, 0, 0, PV_BUBBLE_OPEN, PV_PACK_REJECTED);
        assert(!pv_life_sync(ctx, 1735689600000LL, 480, 0));
        reject(epoch, held, 1, PV_BUBBLE_RELEASE, PV_PACK_REJECTED);
    }
    lost_support();
}

/* Either order is possible in the same dispatch. Use the displayed frame
 * and the same physical press, including after focus loss cleared the cue. */
static void press(int lift, int close_first) {
    const uint64_t token = open_panel();
    assert(call(token, 0, PV_BUBBLE_FIXED).round == 1);
    if (lift) assert(call(token, 1, PV_BUBBLE_WIND).phase == PV_BUBBLE_LIFTING);
    const PvFrameEx f = step(lift ? 0u : 2400u);
    assert(f.event == (lift ? PV_EVT_BUBBLE_LIFT : PV_EVT_BUBBLE_POP));
    assert((f.flags & PV_FLAG_CAN_PAT) && !f.zone_set && !(f.flags & PV_FLAG_TRANSITION));
    if (close_first) assert(!call(token, 0, PV_BUBBLE_CLOSE).phase);
    const uint64_t ticket = pv_probe_touch_v2(ctx, &f, .5, .5);
    assert(ticket);
    if (!close_first) assert(!call(token, 0, PV_BUBBLE_CLOSE).phase);
    step(250);
    assert(pv_commit_touch(ctx, ticket) >= 0);
    assert(pv_commit_touch(ctx, ticket) == PV_PACK_REJECTED);
    assert(step(0).event == PV_EVT_TOUCH_PAT);
    printf("pat %u %u %u %d\n", f.event, f.physical, f.base.facing_left, close_first);
}

#endif
