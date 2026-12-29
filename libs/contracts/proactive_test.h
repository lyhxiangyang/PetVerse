/* Included once by abi_test.c. Compiled and exercised as C11 and C++17. */
CHECK_LAYOUT(sizeof(PvProactiveInput) == 32, "proactive input");
CHECK_LAYOUT(offsetof(PvProactiveInput, token) == 0, "input token");
CHECK_LAYOUT(offsetof(PvProactiveInput, op) == 8, "op");
CHECK_LAYOUT(offsetof(PvProactiveInput, gate) == 12, "gate");
CHECK_LAYOUT(offsetof(PvProactiveInput, flags) == 16, "readiness");
CHECK_LAYOUT(offsetof(PvProactiveInput, hold) == 20, "hold");
CHECK_LAYOUT(offsetof(PvProactiveInput, idle) == 24, "observation");
CHECK_LAYOUT(offsetof(PvProactiveInput, reserved) == 28, "input reserved");
CHECK_LAYOUT(sizeof(PvProactiveState) == 56, "proactive state");
CHECK_LAYOUT(offsetof(PvProactiveState, token) == 0, "output token");
CHECK_LAYOUT(offsetof(PvProactiveState, options) == 8, "effective options");
CHECK_LAYOUT(offsetof(PvProactiveState, saved_options) == 12, "saved options");
CHECK_LAYOUT(offsetof(PvProactiveState, flags) == 16, "state flags");
CHECK_LAYOUT(offsetof(PvProactiveState, phase) == 20, "phase");
CHECK_LAYOUT(offsetof(PvProactiveState, line_id) == 24, "line");
CHECK_LAYOUT(offsetof(PvProactiveState, bubble) == 28, "bubble");
CHECK_LAYOUT(offsetof(PvProactiveState, kind) == 32, "kind");
CHECK_LAYOUT(offsetof(PvProactiveState, remaining_ms) == 36, "visible time");
CHECK_LAYOUT(offsetof(PvProactiveState, next_ms) == 40, "wake");
CHECK_LAYOUT(offsetof(PvProactiveState, missed) == 44, "missed");
CHECK_LAYOUT(offsetof(PvProactiveState, interval_ms) == 48, "policy");
CHECK_LAYOUT(offsetof(PvProactiveState, reserved) == 52, "state reserved");
CHECK_LAYOUT(sizeof(PvProactiveExample) == 12, "proactive example");
CHECK_LAYOUT(offsetof(PvProactiveExample, line_id) == 0, "example line");
CHECK_LAYOUT(offsetof(PvProactiveExample, bubble) == 4, "example style");
CHECK_LAYOUT(offsetof(PvProactiveExample, kind) == 8, "example kind");

static PvProactiveState pro_state(void *ctx) {
    PvProactiveState s;
    assert(!pv_proactive_state(ctx, &s) && !s.reserved);
    return s;
}

static PvProactiveState pro_event(void *ctx, PvProactiveInput i, int32_t expected) {
    PvProactiveState s, zero;
    memset(&s, 255, sizeof s);
    memset(&zero, 0, sizeof zero);
    assert(pv_proactive_event(ctx, &i, &s) == expected);
    const PvProactiveState after = pro_state(ctx);
    assert(!memcmp(&s, expected ? &zero : &after, sizeof s));
    return after;
}

static void pro_examples(void *ctx) {
    static const uint32_t ids[] = {3, 10, 1, 24, 6, 33};
    static const uint32_t art[] = {3, 7, 13, 19, 26, 33};
    char buf[PV_PRO_TEXT_CAPACITY];
    PvProactiveExample ex;
    const PvProactiveState before = pro_state(ctx);
    const PvFrameEx pose = step_ex(ctx, 0);
    const PvLifeSnapshot life = status_of(ctx);
    for (uint32_t style = 1; style <= 6; ++style) {
        assert(!pv_proactive_preview(ctx, style, 0, &ex));
        assert(ex.bubble == style && ex.line_id == ids[style - 1] && ex.kind == PV_PRO_SAY);
        assert(!pv_proactive_preview(ctx, 0, art[style - 1], &ex));
        assert(ex.bubble == style && ex.line_id == art[style - 1]);
    }
    uint32_t invitations = 0;
    for (uint32_t id = 1; id <= PV_PRO_MAX_LINES; ++id) {
        if (id > 36) {
            assert(pv_proactive_preview(ctx, 0, id, &ex) == PV_PACK_REJECTED);
            assert(!ex.line_id && !ex.kind && !ex.bubble);
            continue;
        }
        assert(!pv_proactive_preview(ctx, 0, id, &ex));
        assert(ex.line_id == id && ex.bubble >= 1 && ex.bubble <= 6);
        assert(ex.kind == PV_PRO_SAY || ex.kind == PV_PRO_ASK);
        if (ex.kind == PV_PRO_ASK) ++invitations;
        for (uint32_t field = PV_PRO_TEXT; field <= PV_PRO_RESPONSE; ++field) {
            const uint32_t cap = field == PV_PRO_ACCEPT || field == PV_PRO_DEFER
                ? PV_PRO_LABEL_CAPACITY : PV_PRO_TEXT_CAPACITY;
            memset(buf, 127, sizeof buf);
            const uint32_t n = pv_proactive_text(ctx, id, field, buf, cap);
            if (field != PV_PRO_TEXT && ex.kind == PV_PRO_SAY) {
                assert(!n && !buf[0]);
                continue;
            }
            assert(n && n < cap && n == strlen(buf));
            assert(!pv_proactive_text(ctx, id, field, buf, n));
            assert(!buf[0] && pv_proactive_text(ctx, id, field, buf, n + 1) == n);
        }
    }
    assert(invitations == 16);
    const PvProactiveState after = pro_state(ctx);
    const PvFrameEx again = step_ex(ctx, 0);
    const PvLifeSnapshot same = status_of(ctx);
    assert(!memcmp(&before, &after, sizeof before));
    assert(!memcmp(&pose, &again, sizeof pose));
    assert(!memcmp(&life, &same, sizeof life));
}

static void pro_delivery(void *ctx, int64_t now) {
    assert(!pv_proactive_set(ctx, epoch(ctx), PV_PRO_ON | PV_PRO_IDLE));
    assert(pro_state(ctx).next_ms == 180000);
    step_ex(ctx, 180000);
    now += 180000;
    assert(!pv_life_sync(ctx, now, 0, 0));
    assert(pro_state(ctx).flags & PV_PRO_SAMPLE);
    PvProactiveInput i = {0, PV_PRO_POLL, PV_PRO_UNAVAILABLE, PV_PRO_READY, 0, PV_PRO_PAUSE, 0};
    PvProactiveState s = pro_event(ctx, i, 0);
    assert(s.phase == PV_PRO_PREPARED && s.token && s.next_ms == 2000);
    assert(s.flags & PV_PRO_SAMPLE);
    const uint64_t token = s.token;
    assert(pv_commit_touch(ctx, token) == PV_PACK_REJECTED);
    i.op = PV_PRO_VERIFY;
    i.token = token;
    assert(pro_event(ctx, i, 0).phase == PV_PRO_VERIFIED);
    assert(pro_event(ctx, i, PV_PACK_REJECTED).token == token);
    i.op = PV_PRO_SHOWN;
    i.flags |= PV_PRO_VISIBLE;
    i.idle = PV_PRO_NO_SAMPLE;
    s = pro_event(ctx, i, 0);
    assert(s.phase == PV_PRO_SHOWING && s.token == token && !(s.flags & PV_PRO_SAMPLE));
    const uint32_t duration = s.kind == PV_PRO_ASK ? 15000u : 6000u;
    assert(!s.missed && s.remaining_ms == duration && s.interval_ms == 3600000);
    i.flags |= PV_PRO_CONTINUOUS;
    i.op = PV_PRO_READ;
    i.hold = PV_PRO_HOVER | PV_PRO_ASSIST;
    assert(pro_event(ctx, i, 0).flags & PV_PRO_HELD);
    step_ex(ctx, 10000);
    now += 10000;
    assert(!pv_life_sync(ctx, now, 0, 0));
    i.hold = 0;
    s = pro_event(ctx, i, 0);
    assert(s.remaining_ms == duration && s.next_ms == duration);
    if (s.kind == PV_PRO_ASK) {
        i.op = PV_PRO_YES;
        s = pro_event(ctx, i, 0);
        assert(s.token && s.token != token && s.kind == PV_PRO_REPLY && s.remaining_ms == 6000);
        assert(pro_event(ctx, i, PV_PACK_REJECTED).token == s.token);
        i.token = s.token;
    }
    step_ex(ctx, 6000);
    assert(!pv_life_sync(ctx, now + 6000, 0, 0));
    i.op = PV_PRO_EXPIRE;
    s = pro_event(ctx, i, 0);
    assert(!s.token && !s.missed && !s.phase);
    assert(!pv_proactive_set(ctx, epoch(ctx), 0));
    assert(!pro_state(ctx).next_ms);
}

static void test_proactive(void) {
    PvProactiveState s;
    PvProactiveExample ex;
    char buf[64];
    const int64_t start = INT64_C(1704099600000);
    const PvProactiveInput invalid[] = {
        {0, 0, 3, 1, 0, 0, 0}, {0, 10, 3, 1, 0, 0, 0}, {1, 2, 3, 1, 0, 0, 0},
        {0, 3, 3, 1, 0, 0, 0}, {0, 1, 4, 1, 0, 0, 0}, {0, 2, 3, 8, 0, 0, 0},
        {0, 2, 3, 1, 16, 0, 0}, {0, 2, 3, 1, 0, 6, 0}, {0, 2, 3, 1, 0, 0, 1}
    };
    assert(pv_proactive_api_version() == PV_PROACTIVE_API_VERSION && PV_PROACTIVE_API_VERSION == 2);
    assert(pv_proactive_set(NULL, 0, 1) == PV_PACK_INVALID_ARG);
    assert(pv_proactive_state(NULL, &s) == PV_PACK_INVALID_ARG && !s.flags);
    assert(pv_proactive_event(NULL, NULL, &s) == PV_PACK_INVALID_ARG && !s.token);
    assert(pv_proactive_preview(NULL, 1, 0, &ex) == PV_PACK_INVALID_ARG && !ex.kind);
    assert(!pv_proactive_text(NULL, 1, 1, buf, sizeof buf) && !buf[0]);
    PvPackInfo info;
    PvPack *pack = load_manifest("assets/starmoon/manifest.json", &info);
    assert(pv_pack_text(pack, PV_TEXT_VERSION, 0, buf, sizeof buf));
    void *ctx = open_session(":memory:", pack, PV_OPEN_LOCAL);
    pv_pack_close(pack);
    assert(ctx && !pro_state(ctx).flags);
    assert(pv_proactive_set(ctx, epoch(ctx), 1) == PV_PACK_REJECTED);
    assert(pv_proactive_preview(ctx, 1, 0, &ex) == PV_PACK_REJECTED);
    assert(!pv_life_sync(ctx, start, 0, 0) && !pv_adopt(ctx, ""));
    pv_bounds(ctx, 0, 0, 1000, 720);
    command(ctx, PV_CMD_RECOVER);
    command(ctx, PV_CMD_REDUCE);
    assert(pv_proactive_state(ctx, NULL) == PV_PACK_INVALID_ARG);
    assert(pv_proactive_event(ctx, &invalid[0], NULL) == PV_PACK_INVALID_ARG);
    assert(pv_proactive_event(ctx, NULL, &s) == PV_PACK_INVALID_ARG);
    assert(pv_proactive_set(ctx, epoch(ctx), 2) == PV_PACK_INVALID_ARG);
    assert(pv_proactive_set(ctx, epoch(ctx), 17) == PV_PACK_INVALID_ARG);
    assert(pv_proactive_preview(ctx, 0, 1, NULL) == PV_PACK_INVALID_ARG);
    assert(pv_proactive_preview(ctx, 0, 0, &ex) == PV_PACK_INVALID_ARG);
    assert(pv_proactive_preview(ctx, 4, 7, &ex) == PV_PACK_INVALID_ARG);
    assert(pv_proactive_preview(ctx, 0, 65, &ex) == PV_PACK_INVALID_ARG);
    assert(pv_proactive_preview(ctx, 7, 0, &ex) == PV_PACK_INVALID_ARG);
    assert(!pv_proactive_text(ctx, 1, 1, NULL, 5));
    assert(!pv_proactive_text(ctx, 1, 5, buf, sizeof buf) && !buf[0]);
    assert(!pv_proactive_text(ctx, 65, 1, buf, sizeof buf) && !buf[0]);
    for (size_t k = 0; k < sizeof invalid / sizeof invalid[0]; ++k)
        pro_event(ctx, invalid[k], PV_PACK_INVALID_ARG);
    s = pro_state(ctx);
    assert(!s.options && !s.saved_options && !s.next_ms && !s.token && !s.missed);
    assert(s.flags == (PV_PRO_AVAILABLE | PV_PRO_HAS_EXAMPLES));
    pro_examples(ctx);
    pro_delivery(ctx, start);
    pv_close(ctx);

    pack = load_manifest("assets/tests/fixtures/grid-b.json", &info);
    ctx = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    pv_pack_close(pack);
    assert(!pv_life_sync(ctx, start, 0, 0) && !pv_adopt(ctx, ""));
    assert(pv_proactive_set(ctx, epoch(ctx), PV_PRO_ON) == PV_PACK_REJECTED);
    for (uint32_t k = 1; k <= 6; ++k) {
        assert(!pv_proactive_preview(ctx, k, 0, &ex));
        assert(ex.kind == PV_PRO_SAY && ex.bubble == k);
        assert(pv_proactive_text(ctx, ex.line_id, PV_PRO_TEXT, buf, sizeof buf));
    }
    assert(pv_proactive_preview(ctx, 0, 7, &ex) == PV_PACK_REJECTED);
    assert(!pv_proactive_text(ctx, 7, PV_PRO_TEXT, buf, sizeof buf) && !buf[0]);
    step_ex(ctx, 180000);
    assert(!pv_life_sync(ctx, start + 180000, 0, 0));
    s = pro_state(ctx);
    assert(s.flags == PV_PRO_HAS_EXAMPLES && !s.token && !s.options && !s.saved_options && !s.next_ms);
    pv_close(ctx);
}
