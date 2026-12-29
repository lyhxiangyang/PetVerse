/* Serialized C11 and C++17 exercise on synthetic rows, never a desktop. */
CHECK_LAYOUT(sizeof(PvLedgeState) == 24, "ledge v1");
CHECK_LAYOUT(offsetof(PvLedgeState, token) == 0 && offsetof(PvLedgeState, phase) == 8 &&
             offsetof(PvLedgeState, directions) == 12 && offsetof(PvLedgeState, contact_ms) == 16 &&
             offsetof(PvLedgeState, reserved) == 20, "ledge offsets");
CHECK_LAYOUT(PV_FLAG_LEDGE_DUE == 0x200000 && PV_FLAG_CROSS_AIR == 0x400000, "ledge flags");
CHECK_LAYOUT(PV_LEDGE_PHASE_IDLE == 0 && PV_LEDGE_PHASE_MENU == 1 && PV_LEDGE_PHASE_READY == 2 &&
             PV_LEDGE_PHASE_DUE == 3 && PV_LEDGE_PHASE_AIR == 4 && PV_LEDGE_PHASE_CORNER == 5 &&
             PV_LEDGE_DIR_LEFT == 1 && PV_LEDGE_DIR_RIGHT == 2, "ledge phases");
CHECK_LAYOUT(PV_LEDGE_STATE == 1 && PV_LEDGE_ENABLE == 2 && PV_LEDGE_FIXTURE == 3 &&
             PV_LEDGE_RESET == 4 && PV_LEDGE_SAMPLE == 5 && PV_LEDGE_MISS == 6 &&
             PV_LEDGE_OPEN == 7 && PV_LEDGE_LEFT == 8 && PV_LEDGE_RIGHT == 9 &&
             PV_LEDGE_VERIFY == 10 && PV_LEDGE_AIR == 11 && PV_LEDGE_CANCEL == 12, "ledge ops");

static PvLedgeState ledge_call(void *s, uint64_t token, uint32_t op, const PvWindow *rows, uint32_t n) {
    PvLedgeState out;
    memset(&out, 0xff, sizeof out);
    assert(!pv_ledge(s, epoch(s), token, op, rows, n, &out));
    assert(!out.reserved && (out.phase == 0) == (out.token == 0));
    if (out.phase != PV_LEDGE_PHASE_AIR) assert(!out.contact_ms);
    return out;
}

static void ledge_error(void *s, uint64_t e, uint64_t token, uint32_t op, int32_t status) {
    PvLedgeState out;
    memset(&out, 0xff, sizeof out);
    assert(pv_ledge(s, e, token, op, NULL, 0, &out) == status);
    assert(!out.token && !out.phase && !out.directions && !out.contact_ms && !out.reserved);
}

static void ledge_visual(void *s, const PvPack *pack, uint32_t event, uint32_t first) {
    uint32_t cells[2];
    assert(!pv_ledge_pair(pack, event, cells) && cells[0] != cells[1]);
    PvFrameEx f = step_ex(s, 0);
    assert(f.event == event && f.physical == cells[0] && !f.zone_set && !(f.flags & PV_FLAG_TRANSITION));
    assert(f.base.next_ms && f.base.next_ms <= first);
    assert(step_ex(s, first - 1).physical == cells[0]);
    f = step_ex(s, 1);
    assert(f.event == event && f.physical == cells[1] && !f.zone_set && !(f.flags & PV_FLAG_TRANSITION));
}

static void ledge_session(const PvPack *pack, uint32_t size, uint32_t left) {
    void *s = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    if (size == 104) command(s, PV_CMD_SIZE_104);
    command(s, PV_CMD_RECOVER);
    const uint64_t e = epoch(s);
    ledge_error(s, e, 0, PV_LEDGE_ENABLE, PV_PACK_REJECTED);
    ledge_error(s, e + 1, 0, PV_LEDGE_FIXTURE, PV_STALE_EPOCH);
    ledge_error(s, e, 1, PV_LEDGE_FIXTURE, PV_PACK_INVALID_ARG);
    ledge_error(s, e, 0, 13, PV_PACK_INVALID_ARG);
    ledge_call(s, 0, PV_LEDGE_FIXTURE, NULL, 0);
    assert(!pv_roam_scene(s, e, PV_ROAM_READY, NULL, 0));
    const PvWindow rows[] = {
        {81, left ? 700. : 100., 174, left ? 900. : 300., 600},
        {82, left ? 468. : 332., 174, left ? 668. : 532., 600}
    };
    pv_drag(s, (left ? 752. : 248.) - size / 2., 174 - size * 250. / 256.);
    pv_windows(s, rows, 2);
    pv_release_2d(s, 0, 0);
    assert(pv_support(s) == 81 && step_ex(s, 0).event == PV_EVT_LAND_PLACE_LEDGE);
    step_ex(s, 350);
    for (uint32_t i = 0; i <= 5; ++i) {
        if (i) step_ex(s, 200);
        ledge_call(s, 0, PV_LEDGE_SAMPLE, rows, 2);
    }
    ledge_visual(s, pack, PV_EVT_CROSS_POINT, 100);
    assert(!pv_roam_scene(s, e, PV_ROAM_BUSY, NULL, 0));
    const PvLedgeState menu = ledge_call(s, 0, PV_LEDGE_OPEN, rows, 2);
    assert(menu.phase == PV_LEDGE_PHASE_MENU);
    assert(menu.directions == (left ? PV_LEDGE_DIR_LEFT : PV_LEDGE_DIR_RIGHT));
    assert(!pv_play_reset(s, e));
    const uint32_t choice = left ? PV_LEDGE_LEFT : PV_LEDGE_RIGHT;
    PvLedgeState ready = ledge_call(s, menu.token, choice, rows, 2);
    assert(ready.phase == PV_LEDGE_PHASE_READY && menu.token != ready.token);
    ledge_error(s, e, menu.token, PV_LEDGE_CANCEL, PV_PACK_REJECTED);
    assert(!pv_roam_scene(s, e, PV_ROAM_READY, NULL, 0));
    ledge_visual(s, pack, PV_EVT_CROSS_READY, 100);
    assert(!(step_ex(s, 319).flags & PV_FLAG_LEDGE_DUE));
    assert(step_ex(s, 1).flags & PV_FLAG_LEDGE_DUE);
    assert(ledge_call(s, 0, PV_LEDGE_STATE, NULL, 0).token == ready.token);
    PvLedgeState air = ledge_call(s, ready.token, PV_LEDGE_VERIFY, rows, 2);
    assert(air.phase == PV_LEDGE_PHASE_AIR && air.contact_ms == 490 && air.token != ready.token);
    assert(!pv_support(s));
    uint32_t cells[2];
    assert(!pv_ledge_pair(pack, PV_EVT_CROSS_AIR, cells));
    for (uint32_t t = 0; t < 490; t += 10) {
        PvFrameEx f = step_ex(s, 0);
        assert(f.event == PV_EVT_CROSS_AIR && f.base.facing_left == left);
        assert((f.flags & (PV_FLAG_CROSS_AIR | PV_FLAG_AIRBORNE | PV_FLAG_ROAM_AIR)) ==
               (PV_FLAG_CROSS_AIR | PV_FLAG_AIRBORNE));
        assert(f.base.next_ms && f.base.next_ms <= 16);
        if (t <= 100) assert(f.physical == cells[t / 100]);
        if (!(t % 70) || t == 480) {
            air = ledge_call(s, air.token, PV_LEDGE_AIR, rows, 2);
            assert(air.contact_ms == 490 - t);
        }
        step_ex(s, 10);
    }
    assert(pv_support(s) == 82 && status_of(s).quiet_left_ms == 300350);
    ledge_visual(s, pack, PV_EVT_CROSS_LAND, 90);
    step_ex(s, 260);
    assert(status_of(s).quiet_left_ms == 300000);
    pv_close(s);
}

static void test_ledge(const PvPack *pack) {
    assert(pv_ledge_api_version() == 1 && PV_LEDGE_API_VERSION == 1);
    ledge_error(NULL, 0, 0, PV_LEDGE_STATE, PV_PACK_INVALID_ARG);
    uint32_t cells[2] = {7, 9};
    assert(pv_ledge_pair(NULL, PV_EVT_CROSS_AIR, cells) == PV_PACK_INVALID_ARG);
    assert(!cells[0] && !cells[1]);
    assert(pv_ledge_pair(pack, PV_EVT_ROAM_FLY_UP, cells) == PV_PACK_INVALID_ARG);
    assert(pv_ledge_pair(pack, PV_EVT_LEDGE_HIDE, NULL) == PV_PACK_INVALID_ARG);
    const uint32_t starts[] = {0, 3, 4, 9, 15, 6, 18, 20, 22, 25};
    const uint32_t base = pack == bundle ? 226u : 175u;
    for (uint32_t i = 0; i < 10; ++i) {
        const uint32_t event = i < 6 ? 1701 + i : 1711 + i - 6;
        assert(!pv_ledge_pair(pack, event, cells));
        assert(cells[0] == base + starts[i] && cells[1] == (i == 1 ? base : cells[0] + 1));
        assert(pv_pack_uses_tile(pack, cells[0]) && pv_pack_uses_tile(pack, cells[1]));
    }
    for (uint32_t size = 96; size <= 104; size += 8) {
        for (uint32_t left = 0; left < 2; ++left) ledge_session(pack, size, left);
    }
}
