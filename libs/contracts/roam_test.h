/* Same sealed public ABI from C11 and C++17. Synthetic geometry only. */
CHECK_LAYOUT(PV_ROAM_READY == 1 && PV_ROAM_BUSY == 2 && PV_ROAM_FRESH == 3 &&
             PV_ROAM_FAILED == 4, "roam op values");
CHECK_LAYOUT(PV_FLAG_SCENE_DUE == 0x80000 && PV_FLAG_ROAM_AIR == 0x100000, "roam flags");

static void check_roam(const PvPack *pack, uint32_t size, uint32_t hop) {
    void *s = open_session(":memory:", pack, PV_OPEN_PREVIEW);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, ""));
    pv_bounds(s, 0, 0, 1000, 720);
    if (size == 104) command(s, PV_CMD_SIZE_104);
    command(s, PV_CMD_RECOVER);
    const PvWindow w = {11, 0, hop ? 686. : 240., 1000, 710};
    const uint64_t e = epoch(s);
    const uint32_t ready = hop ? PV_EVT_ROAM_HOP_READY : PV_EVT_ROAM_FLY_READY;
    assert(pv_roam_scene(NULL, e, PV_ROAM_READY, NULL, 0) == PV_PACK_INVALID_ARG);
    assert(pv_roam_scene(s, e, PV_ROAM_FRESH, &w, 1) == PV_PACK_REJECTED);
    assert(pv_roam_scene(s, e, PV_ROAM_BUSY, &w, 0) == PV_PACK_INVALID_ARG);
    assert(pv_roam_scene(s, e, PV_ROAM_READY, NULL, 1) == PV_PACK_INVALID_ARG);
    assert(pv_roam_scene(s, e, 5, NULL, 0) == PV_PACK_INVALID_ARG);
    assert(!pv_roam_scene(s, e, PV_ROAM_READY, NULL, 0));
    PvFrameEx f = step_ex(s, 0);
    uint32_t t = 0, last = 0, requests = 0, phases = 0, energy = 0;
    while (!pv_support(s)) {
        assert(t <= 60000);
        if (pack == bundle) read_frame(s, 0);
        if (f.flags & PV_FLAG_SCENE_DUE) {
            assert(!(f.flags & PV_FLAG_AIRBORNE) && f.base.next_ms && f.base.next_ms <= 150);
            assert(requests < 3);
            if (requests == 0) assert(t >= 25000);
            else assert(t - last == (requests == 1 ? 350u : 620u));
            assert(pv_roam_scene(s, e + 1, PV_ROAM_FAILED, NULL, 0) == PV_STALE_EPOCH);
            assert(!pv_roam_scene(s, e, PV_ROAM_READY, NULL, 0));
            if (requests == 2) energy = status_of(s).energy;
            assert(!pv_roam_scene(s, e, PV_ROAM_FRESH, &w, 1));
            last = t;
            f = step_ex(s, 0);
            assert(!(f.flags & PV_FLAG_SCENE_DUE));
            if (++requests < 3) {
                assert(pv_roam_scene(s, e, PV_ROAM_FRESH, &w, 1) == PV_PACK_REJECTED);
                if (requests == 2) assert(f.event == ready);
            } else {
                assert(f.event == ready + 1 && (f.flags & PV_FLAG_ROAM_AIR));
                assert(status_of(s).energy == energy - (hop ? 6u : 10u));
            }
            continue;
        }
        const uint32_t dt = f.base.next_ms;
        assert(dt > 0);
        if (f.event >= PV_EVT_ROAM_FLY_READY) {
            assert(f.event >= ready && f.event <= ready + 2);
            phases |= 1u << (f.event - ready);
        }
        if (f.flags & PV_FLAG_ROAM_AIR) {
            assert((f.flags & PV_FLAG_AIRBORNE) && dt <= 16);
            assert(f.event == ready + 1 || f.event == ready + 2);
            if (t + dt - last >= 80) {
                assert(!pv_roam_scene(s, e, PV_ROAM_FRESH, &w, 1));
                last = t;
            }
        }
        t += dt;
        f = step_ex(s, dt);
    }
    assert(phases == 7 && requests == 3 && t <= 60000 && pv_support(s) == w.id);
    assert(f.event == PV_EVT_LAND_CATCH_LEDGE && !(f.flags & (PV_FLAG_AIRBORNE | PV_FLAG_ROAM_AIR)));
    assert(f.base.y == w.top - size * 250. / 256.);
    assert(!pv_roam_scene(s, e, PV_ROAM_BUSY, NULL, 0));
    assert(pv_roam_scene(s, e, PV_ROAM_FAILED, NULL, 0) == PV_PACK_REJECTED);
    assert(pv_support(s) == w.id);
    pv_close(s);
}

static void test_roam(const PvPack *pack) {
    static const uint32_t ranges[][2] = {
        {1000,1020}, {1101,1128}, {1201,1209}, {1301,1303},
        {1401,1412}, {1501,1506}, {1511,1513}, {1601,1606}, {1701,1706}, {1711,1714}, {1801,1802}, {1901,1902}
    };
    uint32_t count = 0;
    for (size_t i = 0; i < sizeof ranges / sizeof ranges[0]; ++i) {
        for (uint32_t id = ranges[i][0]; id <= ranges[i][1]; ++id) {
            assert(capability(pack, id) == PV_CAP_DIRECT);
            ++count;
        }
    }
    assert(count == 102);
    for (uint32_t size = 96; size <= 104; size += 8) {
        check_roam(pack, size, 0);
        check_roam(pack, size, 1);
    }
}
