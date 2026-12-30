/* C11 and C++17 both drive the exported API. No test-only stage setter. */
CHECK_LAYOUT(sizeof(PvCompanionState) == 32 &&
             offsetof(PvCompanionState, token) == 0 && offsetof(PvCompanionState, ticket) == 8 &&
             offsetof(PvCompanionState, phase) == 16 && offsetof(PvCompanionState, enabled) == 20 &&
             offsetof(PvCompanionState, left_ms) == 24 && offsetof(PvCompanionState, count) == 28,
             "companion v1 layout");
CHECK_LAYOUT(PV_COMPANION_STATE == 1 && PV_COMPANION_ENABLE == 2 && PV_COMPANION_FIXTURE == 3 &&
             PV_COMPANION_CANCEL == 4 && PV_COMPANION_PRESS == 5, "companion operations");
CHECK_LAYOUT(PV_COMPANION_CROSS == 1 && PV_COMPANION_BUBBLE == 2 && PV_COMPANION_RHYTHM == 4,
             "companion abilities");
CHECK_LAYOUT(PV_COMPANION_PHASE_IDLE == 0 && PV_COMPANION_PHASE_BUBBLE_OFFER == 1 &&
             PV_COMPANION_PHASE_BUBBLE_HELD == 2 && PV_COMPANION_PHASE_BUBBLE_LIFT == 3 &&
             PV_COMPANION_PHASE_BUBBLE_POP == 4 && PV_COMPANION_PHASE_RHYTHM_DEMO == 5 &&
             PV_COMPANION_PHASE_RHYTHM_OFFER == 6 && PV_COMPANION_PHASE_RHYTHM_HELD == 7 &&
             PV_COMPANION_PHASE_RHYTHM_LISTEN == 8 && PV_COMPANION_PHASE_RHYTHM_REPLY == 9,
             "companion phases");
CHECK_LAYOUT(PV_LEDGE_PHASE_POINT == 6 && PV_LEDGE_PHASE_POINT_DUE == 7, "opt-in ledge phases");

static PvCompanionState companion_state(void *s) {
    PvCompanionState out;
    memset(&out, 0xff, sizeof out);
    assert(!pv_companion(s, epoch(s), 0, PV_COMPANION_STATE, 0, NULL, 0, 0, &out));
    assert(!out.ticket && (out.phase == 0) == (out.token == 0));
    assert((out.phase == 0) == (out.left_ms == 0));
    return out;
}

static void companion_error(void *s, uint64_t e, uint32_t op, uint32_t arg, int32_t code) {
    PvCompanionState out;
    memset(&out, 0xff, sizeof out);
    assert(pv_companion(s, e, 0, op, arg, NULL, 0, 0, &out) == code);
    assert(!out.ticket && !out.token && !out.phase && !out.enabled && !out.left_ms && !out.count);
}

static void companion_beats(void *s, uint64_t e) {
    static const uint32_t gaps[] = {240, 300, 320};
    for (uint32_t i = 0; i < 3; ++i) {
        const PvFrameEx f = step_ex(s, gaps[i] - 30);
        const double u = f.base.facing_left ? .45 : .55;
        const PvCompanionState before = companion_state(s);
        assert(before.phase == PV_COMPANION_PHASE_RHYTHM_LISTEN && before.count == i);
        PvCompanionState out;
        assert(!pv_companion(s, e, before.token, PV_COMPANION_PRESS, 0, &f, u, .72, &out));
        assert(out.ticket && out.token == before.token && out.left_ms == before.left_ms);
        step_ex(s, 30);
        assert(!pv_commit_touch(s, out.ticket));
        assert(companion_state(s).token != before.token);
        assert(status_of(s).play_habit == (i == 2 ? 1u : 0u));
    }
    assert(companion_state(s).phase == PV_COMPANION_PHASE_RHYTHM_REPLY);
    assert(step_ex(s, 300).event == PV_EVT_ECHO_FIRST);
    assert(step_ex(s, 300).event == PV_EVT_ECHO_SECOND);
    assert(step_ex(s, 320).event == PV_EVT_ECHO_THIRD);
    assert(companion_state(s).count == 3);
    step_ex(s, 180);
}

static void companion_game(const PvPack *pack, uint32_t game) {
    void *s = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    assert(!pv_life_sync(s, now_ms, 0, 0));
    companion_error(s, epoch(s), PV_COMPANION_FIXTURE, game, PV_PACK_REJECTED);
    assert(!pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    const uint64_t e = epoch(s);
    assert(!companion_state(s).enabled);
    companion_error(s, e + 1, PV_COMPANION_STATE, 0, PV_STALE_EPOCH);
    companion_error(s, e, PV_COMPANION_ENABLE, game, PV_PACK_REJECTED);
    companion_error(s, e, PV_COMPANION_FIXTURE, 8, PV_PACK_INVALID_ARG);
    PvCompanionState out;
    assert(!pv_companion(s, e, 0, PV_COMPANION_FIXTURE, game | PV_COMPANION_CROSS, NULL, 0, 0, &out));
    assert(out.enabled == game && !out.phase && !out.ticket);
    companion_error(s, e, PV_COMPANION_FIXTURE, game, PV_PACK_REJECTED);
    assert(!pv_roam_scene(s, e, PV_ROAM_READY, NULL, 0));

    /* Random PREVIEW personality, bounded simulated time and an empty desktop.
     * The seeded SINGLE replays in Rust also pin the exact start times. */
    const uint32_t bubble = game == PV_COMPANION_BUBBLE;
    const uint32_t offer = bubble ? PV_COMPANION_PHASE_BUBBLE_OFFER : PV_COMPANION_PHASE_RHYTHM_OFFER;
    PvFrameEx f = step_ex(s, 0);
    uint32_t elapsed = 0;
    while (companion_state(s).phase != offer) {
        assert(elapsed < 7200000);
        if (f.flags & PV_FLAG_SCENE_DUE) {
            assert(!pv_roam_scene(s, e, PV_ROAM_FRESH, NULL, 0));
            f = step_ex(s, 0);
        }
        const uint32_t dt = f.base.next_ms && f.base.next_ms < 200 ? f.base.next_ms : 200;
        f = step_ex(s, dt);
        elapsed += dt;
    }
    const PvCompanionState start = companion_state(s);
    assert(elapsed >= 45000 && start.left_ms == (bubble ? 4000u : 4500u));
    f = step_ex(s, start.left_ms - 81);
    assert(!pv_companion(s, e, start.token, PV_COMPANION_PRESS, 500, &f, .5, .42, &out));
    assert(out.ticket && out.token != start.token && out.left_ms == 1250);
    assert(out.phase == (bubble ? PV_COMPANION_PHASE_BUBBLE_HELD : PV_COMPANION_PHASE_RHYTHM_HELD));
    assert(!pv_roam_scene(s, e, PV_ROAM_BUSY, NULL, 0));
    step_ex(s, 80);
    assert(companion_state(s).left_ms == 1170);
    step_ex(s, 1100);
    assert(companion_state(s).left_ms == 70);
    assert(!pv_commit_touch(s, out.ticket));
    assert(pv_commit_touch(s, out.ticket) == PV_PACK_REJECTED);
    if (bubble) {
        assert(companion_state(s).phase == PV_COMPANION_PHASE_BUBBLE_LIFT);
        assert(step_ex(s, 0).event == PV_EVT_BUBBLE_LIFT);
        step_ex(s, companion_state(s).left_ms);
    } else {
        companion_beats(s, e);
    }
    assert(!companion_state(s).phase && status_of(s).play_habit == 1);
    pv_close(s);
}

static void test_companion(void) {
    assert(PV_COMPANION_API_VERSION == 1 && pv_companion_api_version() == PV_COMPANION_API_VERSION);
    companion_error(NULL, 0, PV_COMPANION_STATE, 0, PV_PACK_INVALID_ARG);
    assert(pv_companion(NULL, 0, 0, PV_COMPANION_STATE, 0, NULL, 0, 0, NULL) == PV_PACK_INVALID_ARG);
    PvPackInfo info;
    PvPack *sprout = load_manifest("assets/qingya/manifest.json", &info);
    companion_game(bundle, PV_COMPANION_BUBBLE);
    companion_game(bundle, PV_COMPANION_RHYTHM);
    companion_game(sprout, PV_COMPANION_BUBBLE);
    companion_game(sprout, PV_COMPANION_RHYTHM);
    pv_pack_close(sprout);
}
