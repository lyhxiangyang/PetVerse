/* Public C11/C++17 clients, synthetic time and in-memory sessions. */
CHECK_LAYOUT(sizeof(PvChainState) == 40, "chain v1");
CHECK_LAYOUT(offsetof(PvChainState, token) == 0 && offsetof(PvChainState, u) == 8 &&
             offsetof(PvChainState, v) == 16 && offsetof(PvChainState, phase) == 24 &&
             offsetof(PvChainState, mark) == 28 && offsetof(PvChainState, event) == 32 &&
             offsetof(PvChainState, left_ms) == 36, "chain offsets");
CHECK_LAYOUT(PV_CHAIN_STATE == 0 && PV_CHAIN_ENABLE == 1 && PV_CHAIN_PRESENT == 2 &&
             PV_CHAIN_DISMISS == 3 && PV_CHAIN_RESET == 4, "chain ops");
CHECK_LAYOUT(PV_CHAIN_PHASE_IDLE == 0 && PV_CHAIN_PHASE_READY == 1 &&
             PV_CHAIN_PHASE_SHOWN == 2, "chain phases");
CHECK_LAYOUT(PV_CHAIN_MARK_FEATHER == 1 && PV_CHAIN_MARK_STAR == 2 && PV_CHAIN_MARK_DROP == 3 &&
             PV_CHAIN_MARK_RIPPLE == 4 && PV_CHAIN_MARK_RING == 5, "chain marks");
CHECK_LAYOUT(PV_EVT_CHAIN_PAIR == 1801 && PV_EVT_CHAIN_REPEAT == 1802, "chain events");

static PvChainState chain_call(void *s, uint64_t token, uint32_t op, const PvFrameEx *f) {
    PvChainState out;
    memset(&out, 0xff, sizeof out);
    assert(pv_chain(s, epoch(s), token, op, f, &out) == PV_PACK_OK);
    if (out.phase == PV_CHAIN_PHASE_IDLE) {
        assert(!out.token && !out.u && !out.v && !out.mark && !out.event && !out.left_ms);
    } else {
        assert(out.token && out.left_ms && out.u > 0 && out.u < 1 && out.v > 0 && out.v < 1);
    }
    return out;
}

static void chain_error(void *s, uint64_t e, uint64_t token, uint32_t op,
                        const PvFrameEx *f, int32_t expected) {
    PvChainState out, empty;
    memset(&out, 0xff, sizeof out);
    memset(&empty, 0, sizeof empty);
    assert(pv_chain(s, e, token, op, f, &out) == expected);
    assert(!memcmp(&out, &empty, sizeof out));
}

typedef struct ChainCase {
    double x, y, target_x, target_y;
    uint32_t ms, mark, event, action, first, second, beat, still, duration;
} ChainCase;

static void chain_session(const PvPack *pack, const ChainCase *c, uint32_t size, uint32_t reduced) {
    void *s = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, PV_CMD_RECOVER);
    if (size == 104) command(s, PV_CMD_SIZE_104);
    if (reduced) command(s, PV_CMD_REDUCE);
    const uint64_t e = epoch(s);
    assert(!chain_call(s, 0, PV_CHAIN_ENABLE, NULL).phase);
    char help[PV_SPEECH_TEXT_CAPACITY];
    uint32_t bubble = 1;
    assert(pv_speech_text(s, PV_SPEECH_HELP, 0, help, sizeof help, &bubble) > 0 && !bubble);
    if (pack == bundle) assert(strstr(help, "羽毛") && strstr(help, "星星") && strstr(help, "小爪"));
    else assert(strstr(help, "水滴") && strstr(help, "嫩芽") && strstr(help, "水圈"));
    PvFrameEx f = step_ex(s, 0);
    assert(f.event == PV_EVT_POSE_BASE && f.zone_set && f.base.facing_left == 1);
    const uint64_t press = pv_probe_touch_v2(s, &f, 1 - c->x / 256, c->y / 256);
    assert(press && pv_commit_touch(s, press) == PV_EFFECT_NONE);
    assert(step_ex(s, c->ms - 1).event == PV_EVT_TOUCH_PART);
    assert(!chain_call(s, 0, PV_CHAIN_STATE, NULL).phase);
    f = step_ex(s, 1);
    uint32_t join = 0;
    while (f.flags & PV_FLAG_TRANSITION) {
        assert(!f.zone_set && f.base.next_ms && !reduced);
        assert(!chain_call(s, 0, PV_CHAIN_STATE, NULL).phase);
        join += f.base.next_ms;
        assert(join <= 167);
        f = step_ex(s, f.base.next_ms);
    }
    assert(f.event == PV_EVT_POSE_BASE && f.zone_set && f.base.size == size);
    assert((join > 0) == (!reduced && c->mark == PV_CHAIN_MARK_STAR));
    PvChainState hint = chain_call(s, 0, PV_CHAIN_STATE, NULL);
    assert(hint.phase == PV_CHAIN_PHASE_READY && hint.left_ms == 250 && hint.token != press);
    assert(hint.mark == c->mark && hint.event == c->event);
    assert(hint.u == 1 - c->target_x / 256 && hint.v == c->target_y / 256);
    chain_error(s, e + 1, hint.token, PV_CHAIN_PRESENT, &f, PV_STALE_EPOCH);
    chain_error(s, e, 0, PV_CHAIN_PRESENT, &f, PV_PACK_INVALID_ARG);
    chain_error(s, e, press, PV_CHAIN_DISMISS, NULL, PV_PACK_REJECTED);
    chain_error(s, e, hint.token, PV_CHAIN_PRESENT, NULL, PV_PACK_INVALID_ARG);
    chain_error(s, e, 0, PV_CHAIN_STATE, &f, PV_PACK_INVALID_ARG);
    const uint64_t token = hint.token;
    hint = chain_call(s, token, PV_CHAIN_PRESENT, &f);
    assert(hint.token == token && hint.left_ms == 6000 && hint.phase == PV_CHAIN_PHASE_SHOWN);
    chain_error(s, e, token, PV_CHAIN_PRESENT, &f, PV_PACK_REJECTED);
    command(s, PV_CMD_ENTER);
    f = step_ex(s, 250);
    assert(f.event == PV_EVT_POSE_BASE && !(f.flags & (PV_FLAG_INVITING | PV_FLAG_HOVER_PENDING)));
    f = step_ex(s, 5749);
    assert(f.base.next_ms == 1 && chain_call(s, 0, PV_CHAIN_ENABLE, NULL).left_ms == 1);
    const uint64_t pair = pv_probe_touch_v2(s, &f, hint.u, hint.v);
    assert(pair && pair != token && pair != press);
    assert(!chain_call(s, 0, PV_CHAIN_STATE, NULL).phase);
    chain_error(s, e, token, PV_CHAIN_DISMISS, NULL, PV_PACK_REJECTED);
    step_ex(s, 350);
    assert(pv_commit_touch(s, pair) == PV_EFFECT_NONE);
    assert(pv_commit_touch(s, pair) == PV_PACK_REJECTED);
    assert(status_of(s).reward_left_ms == 5000 && status_of(s).calm_habit == 2);
    f = step_ex(s, 0);
    assert(!f.zone_set && f.event == c->event && f.base.action == c->action);
    assert(f.physical == (reduced ? c->still : c->first));
    assert(step_ex(s, c->beat - 1).physical == f.physical);
    f = step_ex(s, 1);
    assert(f.physical == (reduced ? c->still : c->second) && f.event == c->event);
    assert(step_ex(s, c->duration - c->beat - 1).event == c->event);
    assert(step_ex(s, 1).event == PV_EVT_POSE_BASE);
    assert(!chain_call(s, 0, PV_CHAIN_STATE, NULL).phase);
    assert(!chain_call(s, 0, PV_CHAIN_RESET, NULL).phase);
    pv_close(s);
}

static void test_chain(void) {
    assert(PV_CHAIN_API_VERSION == 1 && pv_chain_api_version() == PV_CHAIN_API_VERSION);
    assert(pv_chain(NULL, 0, 0, PV_CHAIN_STATE, NULL, NULL) == PV_PACK_INVALID_ARG);
    chain_error(NULL, 0, 0, PV_CHAIN_STATE, NULL, PV_PACK_INVALID_ARG);
    const ChainCase cases[] = {
        {65, 156, 95, 223, 1000, 1, 1801, 81, 112, 253, 160, 253, 1120},
        {95, 223, 95, 223, 400, 2, 1802, 82, 148, 254, 120, 254, 1120},
        {75, 184, 128.5, 80.5, 2440, 3, 1801, 93, 202, 203, 175, 204, 1170},
        {127.5, 227.5, 127.5, 227.5, 915, 4, 1802, 94, 205, 206, 170, 206, 1130}
    };
    PvPackInfo info;
    PvPack *sprout = load_manifest("assets/qingya/manifest.json", &info);
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (uint32_t size = 96; size <= 104; size += 8) {
            for (uint32_t reduced = 0; reduced <= 1; ++reduced) {
                chain_session(i < 2 ? bundle : sprout, &cases[i], size, reduced);
            }
        }
    }
    pv_pack_close(sprout);
}
