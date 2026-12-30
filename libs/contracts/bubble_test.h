/* Real C11 and C++17 clients. These semantic inputs never use the desktop. */
CHECK_LAYOUT(sizeof(PvBubbleState) == 24, "bubble v1");
CHECK_LAYOUT(offsetof(PvBubbleState, token) == 0 && offsetof(PvBubbleState, round) == 8 &&
             offsetof(PvBubbleState, phase) == 12 && offsetof(PvBubbleState, size_permille) == 16 &&
             offsetof(PvBubbleState, flags) == 20, "bubble offsets");
CHECK_LAYOUT(PV_BUBBLE_OPEN == 1 && PV_BUBBLE_BEGIN == 2 && PV_BUBBLE_RELEASE == 3 &&
             PV_BUBBLE_FIXED == 4 && PV_BUBBLE_WIND == 5 && PV_BUBBLE_RESET == 6 &&
             PV_BUBBLE_CLOSE == 7 && PV_BUBBLE_STATE == 8, "bubble commands");
CHECK_LAYOUT(PV_BUBBLE_CLOSED == 0 && PV_BUBBLE_IDLE == 1 && PV_BUBBLE_BLOWING == 2 &&
             PV_BUBBLE_WAIT_WIND == 3 && PV_BUBBLE_LIFTING == 4 && PV_BUBBLE_POPPING == 5 &&
             PV_BUBBLE_READY == 6, "bubble phases");
CHECK_LAYOUT(PV_BUBBLE_AVAILABLE == 1 && PV_BUBBLE_CAN_OPEN == 2 && PV_BUBBLE_CAN_BLOW == 4 &&
             PV_BUBBLE_CAN_WIND == 8 && PV_BUBBLE_REDUCED == 16 && PV_BUBBLE_HOLD_EXPIRED == 32,
             "bubble flags");
CHECK_LAYOUT(PV_EVT_BUBBLE_LIFT == 1901 && PV_EVT_BUBBLE_POP == 1902, "bubble events");

static PvBubbleState bubble_ok(void *s, uint64_t token, uint32_t round, uint32_t op) {
    PvBubbleState out;
    memset(&out, 0xff, sizeof out);
    assert(pv_bubble(s, epoch(s), token, round, op, &out) == PV_PACK_OK);
    assert((out.phase == PV_BUBBLE_CLOSED) == (out.token == 0));
    assert((out.flags & PV_BUBBLE_AVAILABLE) && out.size_permille <= 1000);
    return out;
}

static void bubble_error(void *s, uint64_t e, uint64_t token, uint32_t round,
                         uint32_t op, int32_t expected) {
    PvBubbleState out, empty;
    memset(&out, 0xff, sizeof out);
    memset(&empty, 0, sizeof empty);
    assert(pv_bubble(s, e, token, round, op, &out) == expected);
    assert(!memcmp(&out, &empty, sizeof out));
}

typedef struct BubbleArt {
    uint32_t action, first, second, beat, still, duration;
} BubbleArt;

static void bubble_scene(void *s, const BubbleArt *art, uint64_t t, uint32_t round,
                         uint32_t left, uint32_t reduced) {
    const uint32_t event = round == 1 ? PV_EVT_BUBBLE_LIFT : PV_EVT_BUBBLE_POP;
    const uint32_t phase = round == 1 ? PV_BUBBLE_LIFTING : PV_BUBBLE_POPPING;
    const uint32_t samples[] = {0, art->beat - 1, art->beat, art->duration - 1};
    uint32_t last = 0;
    for (size_t i = 0; i < sizeof samples / sizeof samples[0]; ++i) {
        const uint32_t at = samples[i];
        const PvFrameEx f = step_ex(s, at - last);
        const PvBubbleState state = bubble_ok(s, 0, 0, PV_BUBBLE_STATE);
        assert(state.phase == phase && state.token == t && state.round == round);
        assert(state.size_permille == (round == 1 ? 1000u : 600u));
        assert(state.flags == (PV_BUBBLE_AVAILABLE | (reduced ? PV_BUBBLE_REDUCED : 0)));
        assert(f.event == event && f.base.action == art->action && f.base.facing_left == left);
        assert(f.base.reduced == reduced && !f.zone_set && !(f.flags & PV_FLAG_TRANSITION));
        if (reduced) {
            assert(f.physical == art->still && f.base.next_ms == art->duration - at);
        } else if (at < art->beat) {
            assert(f.physical == art->first && f.base.next_ms == art->beat - at);
        } else if (at == art->beat) {
            assert(f.physical == art->second && f.base.next_ms >= 80);
        }
        last = at;
    }
    bubble_error(s, epoch(s), t, round, PV_BUBBLE_WIND, PV_PACK_REJECTED);
    const PvFrameEx end = step_ex(s, 1);
    assert(end.event == PV_EVT_POSE_BASE && end.base.next_ms == 12000);
    const PvBubbleState ready = bubble_ok(s, 0, 0, PV_BUBBLE_STATE);
    assert(ready.phase == PV_BUBBLE_READY && !ready.size_permille && (ready.flags & PV_BUBBLE_CAN_BLOW));
}

static void bubble_session(const PvPack *pack, const BubbleArt art[2], uint32_t size,
                           uint32_t left, uint32_t reduced) {
    void *s = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    if (size == 104) command(s, PV_CMD_SIZE_104);
    command(s, PV_CMD_RECOVER);
    if (!left) {
        pv_drag(s, 420, 720. - size);
        pv_release_2d(s, 320, 0);
        step_ex(s, 800);
    }
    if (reduced) command(s, PV_CMD_REDUCE);
    const uint64_t e = epoch(s);
    const PvBubbleState opened = bubble_ok(s, 0, 0, PV_BUBBLE_OPEN);
    const uint64_t t = opened.token;
    assert(t && !opened.round && opened.phase == PV_BUBBLE_IDLE);
    assert(step_ex(s, 0).base.size == size);
    echo_fail(s, e, 0, PV_ECHO_OPEN, PV_PACK_REJECTED);
    bubble_error(s, e + 1, t, 0, PV_BUBBLE_CLOSE, PV_STALE_EPOCH);
    bubble_error(s, e, t, 1, PV_BUBBLE_CLOSE, PV_PACK_INVALID_ARG);
    assert(bubble_ok(s, t, 0, PV_BUBBLE_BEGIN).round == 1);
    assert(step_ex(s, 1600).base.next_ms == 3400);
    assert(bubble_ok(s, t, 1, PV_BUBBLE_RELEASE).phase == PV_BUBBLE_WAIT_WIND);
    assert(step_ex(s, 2399).base.next_ms == 1);
    assert(bubble_ok(s, t, 1, PV_BUBBLE_WIND).phase == PV_BUBBLE_LIFTING);
    bubble_scene(s, &art[0], t, 1, left, reduced);
    assert(bubble_ok(s, t, 1, PV_BUBBLE_FIXED).round == 2);
    bubble_error(s, e, t, 1, PV_BUBBLE_WIND, PV_PACK_REJECTED);
    assert(step_ex(s, 2400).event == PV_EVT_BUBBLE_POP);
    bubble_scene(s, &art[1], t, 2, left, reduced);
    assert(!bubble_ok(s, t, 0, PV_BUBBLE_CLOSE).token);
    const uint64_t other = bubble_ok(s, 0, 0, PV_BUBBLE_OPEN).token;
    assert(other != t);
    bubble_error(s, e, t, 0, PV_BUBBLE_CLOSE, PV_PACK_REJECTED);
    assert(bubble_ok(s, other, 0, PV_BUBBLE_BEGIN).phase == PV_BUBBLE_BLOWING);
    assert(step_ex(s, 5000).base.next_ms == 12000);
    assert(bubble_ok(s, 0, 0, PV_BUBBLE_STATE).flags & PV_BUBBLE_HOLD_EXPIRED);
    bubble_error(s, e, other, 1, PV_BUBBLE_RELEASE, PV_PACK_REJECTED);
    assert(!pv_play_reset(s, e));
    assert(!bubble_ok(s, 0, 0, PV_BUBBLE_STATE).token);
    pv_close(s);
}

static void test_bubble_panel(void) {
    assert(PV_BUBBLE_API_VERSION == 1 && pv_bubble_api_version() == PV_BUBBLE_API_VERSION);
    bubble_error(NULL, 0, 0, 0, PV_BUBBLE_STATE, PV_PACK_INVALID_ARG);
    assert(pv_bubble(NULL, 0, 0, 0, PV_BUBBLE_STATE, NULL) == PV_PACK_INVALID_ARG);
    static const BubbleArt star[] = {{85,255,59,460,255,1250}, {86,198,197,190,189,1000}};
    static const BubbleArt sprout[] = {{96,214,215,200,216,1130}, {97,217,218,210,218,1100}};
    PvPackInfo info;
    PvPack *second = load_manifest("assets/qingya/manifest.json", &info);
    for (uint32_t size = 96; size <= 104; size += 8) {
        for (uint32_t left = 0; left <= 1; ++left) {
            for (uint32_t reduced = 0; reduced <= 1; ++reduced) {
                bubble_session(bundle, star, size, left, reduced);
                bubble_session(second, sprout, size, left, reduced);
            }
        }
    }
    pv_pack_close(second);
}
