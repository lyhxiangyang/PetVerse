/* Included by abi_test.c, exercised separately under C11 and C++17. */
static PvEchoState echo_ok(void *s, uint64_t token, uint32_t op) {
    PvEchoState out;
    memset(&out, 0xff, sizeof out);
    assert(pv_echo(s, epoch(s), token, op, &out) == PV_PACK_OK);
    assert(out.flags & PV_ECHO_AVAILABLE);
    assert(out.input_count <= 3 && out.replay_count <= out.input_count);
    assert((out.phase == PV_ECHO_CLOSED) == (out.token == 0));
    return out;
}

static void echo_fail(void *s, uint64_t generation, uint64_t token, uint32_t op, int32_t error) {
    PvEchoState out, empty;
    memset(&out, 0xff, sizeof out);
    memset(&empty, 0, sizeof empty);
    assert(pv_echo(s, generation, token, op, &out) == error);
    assert(!memcmp(&out, &empty, sizeof out));
}

static void check_echo(void *s, uint32_t rest, uint32_t gap1, uint32_t gap2, int reduced) {
    const uint64_t generation = epoch(s);
    const PvEchoState opened = echo_ok(s, 0, PV_ECHO_OPEN);
    const uint64_t t = opened.token;
    assert(t && opened.phase == PV_ECHO_LISTENING && !opened.input_count);
    assert((opened.flags & PV_ECHO_CAN_TAP) && !(opened.flags & PV_ECHO_CAN_OPEN));
    assert(!!(opened.flags & PV_ECHO_REDUCED) == reduced);
    const PvFrameEx base = step_ex(s, 0);
    assert(base.base.next_ms == 12000 && !(base.flags & PV_FLAG_HOVER_ELIGIBLE));
    echo_fail(s, generation, 0, PV_ECHO_OPEN, PV_PACK_REJECTED);
    echo_fail(s, generation, 0, PV_ECHO_TAP, PV_PACK_INVALID_ARG);
    echo_fail(s, generation, t, PV_ECHO_STATE, PV_PACK_INVALID_ARG);
    echo_fail(s, generation + 1, t, PV_ECHO_CLOSE, PV_STALE_EPOCH);
    assert(pv_play_reset(s, generation + 1) == PV_STALE_EPOCH);
    assert(echo_ok(s, t, PV_ECHO_TAP).input_count == 1);
    assert(step_ex(s, 179).base.next_ms == 1322);
    assert(echo_ok(s, t, PV_ECHO_TAP).input_count == 1);
    assert(step_ex(s, gap1 - 179).base.next_ms == 1501 - gap1);
    assert(echo_ok(s, t, PV_ECHO_TAP).input_count == 2);
    assert(step_ex(s, gap2).base.tile == base.base.tile);
    const PvEchoState waiting = echo_ok(s, t, PV_ECHO_TAP);
    assert(waiting.phase == PV_ECHO_PAUSING && waiting.input_count == 3 && !waiting.replay_count);
    assert(step_ex(s, 0).base.next_ms == 300);
    echo_fail(s, generation, t, PV_ECHO_TAP, PV_PACK_REJECTED);
    assert(step_ex(s, 299).base.next_ms == 1);
    const uint32_t lengths[] = {gap1, gap2, 180};
    for (uint32_t i = 0; i < 3; ++i) {
        const uint32_t gap = lengths[i];
        const uint32_t event = reduced ? PV_EVT_POSE_BASE : PV_EVT_ECHO_FIRST + i;
        const uint32_t hit = reduced ? base.base.tile : rest - 3 + i;
        const uint32_t calm = reduced ? base.base.tile : rest;
        const uint32_t times[] = {0, 84, 85, 159, 160, gap - 1};
        uint32_t last = 0;
        for (size_t j = 0; j < sizeof times / sizeof times[0]; ++j) {
            const uint32_t at = times[j];
            const PvFrameEx f = step_ex(s, j ? at - last : 1);
            const PvEchoState state = echo_ok(s, 0, PV_ECHO_STATE);
            assert(state.phase == PV_ECHO_REPLAYING && state.token == t);
            assert(state.input_count == 3 && state.replay_count == i + 1);
            assert(!(state.flags & PV_ECHO_CAN_TAP));
            assert(f.event == event && f.base.tile == (at < 85 ? hit : calm));
            assert(f.base.next_ms == ((!reduced && at < 85 ? 85 : gap) - at));
            assert(reduced || !f.zone_set);
            if (rest == 225) assert(read_frame(s, 0).tile == f.base.tile);
            last = at;
        }
    }
    const PvFrameEx back = step_ex(s, 1);
    const PvEchoState ready = echo_ok(s, 0, PV_ECHO_STATE);
    assert(ready.phase == PV_ECHO_READY && ready.input_count == 3 && ready.replay_count == 3);
    assert(ready.flags & PV_ECHO_CAN_TAP);
    assert(back.base.tile == base.base.tile && back.base.next_ms == 12000);
    assert(echo_ok(s, t, PV_ECHO_TAP).input_count == 1);
    assert(!echo_ok(s, t, PV_ECHO_CLOSE).token);
    const uint64_t next = echo_ok(s, 0, PV_ECHO_OPEN).token;
    assert(next != t);
    echo_fail(s, generation, t, PV_ECHO_CLOSE, PV_PACK_REJECTED);
    assert(echo_ok(s, 0, PV_ECHO_STATE).token == next);
    assert(!pv_play_reset(s, generation));
    assert(!echo_ok(s, 0, PV_ECHO_STATE).token);
}

static void play_session(const PvPack *pack, uint32_t size) {
    void *s = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    assert(echo_ok(s, 0, PV_ECHO_STATE).flags == PV_ECHO_AVAILABLE);
    echo_fail(s, epoch(s), 0, PV_ECHO_OPEN, PV_PACK_REJECTED);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, "合成"));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, PV_CMD_RECOVER);
    command(s, size == 96 ? PV_CMD_SIZE_96 : PV_CMD_SIZE_104);
    PvWindow w = {87, 100, 360, 900, 600};
    pv_windows(s, &w, 1);
    pv_drag(s, 400, w.top - size * 250.0 / 256);
    pv_release_2d(s, 0, 0);
    assert(step_ex(s, 0).event == PV_EVT_LAND_PLACE_LEDGE);
    assert(step_ex(s, 350).flags & PV_FLAG_IDLE);
    assert(pv_support(s) == w.id && status_of(s).quiet_left_ms == 300000);
    step_ex(s, 250);
    w.left -= 50;
    w.right -= 50;
    pv_windows(s, &w, 1);
    PvFrameEx f = step_ex(s, 0);
    assert(f.event == PV_EVT_RIDE_LEFT && f.base.x == 350 && f.base.facing_left && !f.zone_set);
    if (pack == bundle) assert(read_frame(s, 0).tile == 215);
    assert(step_ex(s, 75).event == PV_EVT_RIDE_LEFT);
    if (pack == bundle) assert(read_frame(s, 0).tile == 216);
    w.top += 5;
    w.bottom += 5;
    pv_windows(s, &w, 1);
    assert(step_ex(s, 0).event == PV_EVT_RIDE_DOWN);
    if (pack == bundle) assert(read_frame(s, 0).tile == 217);
    step_ex(s, 100);
    w.left -= 5;
    w.right -= 5;
    pv_windows(s, &w, 1);
    assert(step_ex(s, 319).base.next_ms == 1);
    assert(step_ex(s, 1).event == PV_EVT_RIDE_LEFT);
    pv_windows(s, &w, 1);
    assert(step_ex(s, 0).event == PV_EVT_RIDE_STOP);
    if (pack == bundle) assert(read_frame(s, 0).tile == 218);
    assert(step_ex(s, 240).event == PV_EVT_POSE_BASE);
    const uint32_t rest = pack == bundle ? 225 : 134;
    check_echo(s, rest, 300, 700, 0);
    check_echo(s, rest, 180, 1500, 0);
    command(s, PV_CMD_REDUCE);
    check_echo(s, rest, 180, 1500, 1);
    command(s, PV_CMD_NORMAL);
    const uint64_t t = echo_ok(s, 0, PV_ECHO_OPEN).token;
    f = step_ex(s, 0);
    const uint64_t ticket = pv_probe_intent(s, &f, PV_INTENT_PAT);
    assert(ticket && !echo_ok(s, t, PV_ECHO_CLOSE).token);
    assert(!pv_play_reset(s, epoch(s)));
    assert(pv_commit_touch(s, ticket) >= 0);
    assert(step_ex(s, 0).flags & PV_FLAG_PAT);
    pv_drag(s, 400, 200);
    for (uint32_t i = 0; i < 3; ++i) {
        step_ex(s, 150);
        pv_drag(s, i == 1 ? 400 : 450, 200);
    }
    f = step_ex(s, 0);
    assert(f.event == PV_EVT_DRAG_SWING && (f.flags & PV_FLAG_HELD) && !f.zone_set);
    if (pack == bundle) assert(read_frame(s, 0).tile == 220);
    assert(step_ex(s, 220).event == PV_EVT_DRAG_SWING);
    if (pack == bundle) assert(read_frame(s, 0).tile == 221);
    assert(step_ex(s, 239).event == PV_EVT_DRAG_SWING);
    assert(step_ex(s, 1).event == PV_EVT_DRAG_HOLD);
    pv_release_2d(s, 0, -410);
    assert(step_ex(s, 25).flags & PV_FLAG_AIRBORNE);
    pv_drag(s, 450, 120);
    assert(step_ex(s, 0).event == PV_EVT_DRAG_CATCH);
    assert(step_ex(s, 1200).event == PV_EVT_DRAG_WAIT);
    pv_release_2d(s, 0, 0);
    for (uint32_t i = 0; i < 2000 && !pv_support(s); ++i) step_ex(s, 1);
    assert(pv_support(s) == w.id && step_ex(s, 0).event == PV_EVT_LAND_CATCH_LEDGE);
    if (pack == bundle) assert(read_frame(s, 0).tile == 219);
    pv_close(s);
}

static void test_play(void) {
    assert(PV_ECHO_API_VERSION == 1 && pv_echo_api_version() == PV_ECHO_API_VERSION);
    assert(pv_play_reset(NULL, 0) == PV_PACK_INVALID_ARG);
    echo_fail(NULL, 0, 0, PV_ECHO_STATE, PV_PACK_INVALID_ARG);
    assert(pv_echo(NULL, 0, 0, PV_ECHO_STATE, NULL) == PV_PACK_INVALID_ARG);
    PvPackInfo info;
    PvPack *sprout = load_manifest("assets/qingya/manifest.json", &info);
    assert(info.columns == 14 && info.rows == 16 && info.clip_count == 95);
    assert(info.physical_count == 224 && info.logical_count == 224);
    for (uint32_t i = 0; i < 224; ++i) assert(pv_pack_uses_tile(sprout, i) == (i < 214u ? 1u : 0u));
    test_roam(bundle);
    test_roam(sprout);
    test_ledge(bundle);
    test_ledge(sprout);
    for (uint32_t size = 96; size <= 104; size += 8) {
        play_session(bundle, size);
        play_session(sprout, size);
    }
    pv_pack_close(sprout);
}
