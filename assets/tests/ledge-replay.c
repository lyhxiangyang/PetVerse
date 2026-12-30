/* Offline public-API replay. SINGLE is only for exact built-ins in the
 * test's empty scratch directory. Custom packs use synthetic PREVIEW. */
#include "ledge-clock.h"

static const int64_t morning = 1704099600000LL;
static int left, reduced;

static void builtin(const char *points, const char *scene) {
    const int init = !strcmp(scene, "init");
    const char *path = init ? "initial.sqlite3" : "trial.sqlite3";
    PvIdentity before = {0}, id = {0};
    char expected[37];
    pack = read_pack(&info);
    assert(pv_pack_is_bundled(pack));
    assert(pv_pack_text(pack, PV_TEXT_ID, 0, expected, sizeof expected) == 36);
    assert(!pv_local_identity(path, &before));
    assert(init ? !before.instance_id[0] : !strcmp(before.pack_id, expected));
    assert(!pv_open_pack_ex(path, pack, PV_OPEN_SINGLE, &ctx));
    assert(!pv_identity(ctx, &id) && !strcmp(id.pack_id, expected));
    assert(!strcmp(id.instance_id, before.instance_id));
    assert(!pv_life_sync(ctx, morning, 0, 0));
    if (init) {
        assert(!pv_adopt(ctx, ""));
        assert(!pv_life_sync(ctx, morning, 0, PV_HOST_EXIT));
        finish();
        exit(0);
    }
    epoch = id.epoch;
    size = (uint32_t)atoi(points);
    assert(epoch && (size == 96 || size == 104));
    if (size == 104) command(PV_CMD_SIZE_104);
    pv_bounds(ctx, 0, 0, 1000, 720);
    if (!strcmp(scene, "nap")) {
        /* Let ordinary decisions tire the pet out before visiting. */
        watch(116000);
        assert(life().energy <= 24 && life().mind == PV_MIND_RESTING);
        now = 0;
    } else if (!strcmp(scene, "fish")) {
        assert(!pv_life_sync(ctx, morning, 0, PV_HOST_ASLEEP));
        assert(!pv_life_sync(ctx, morning + 1500000, 0, 0));
        assert(life().energy >= 75 && life().mind != PV_MIND_RESTING);
    }
    assert(!call(PV_LEDGE_ENABLE, 0, NULL, 0).phase);
}

static void place(double center, const PvWindow *rows, uint32_t count) {
    const double x = center - size / 2.;
    double y = 720. - size;
    for (uint32_t i = 0; i < count; ++i) {
        if (rows[i].id == 1) y = rows[i].top - size * (double)info.baseline / info.cell;
    }
    pv_drag(ctx, x, 240.);
    if (count) pv_windows(ctx, rows, count);
    pv_drag(ctx, x, count ? y + 3. : y);
    step(48);
    pv_drag(ctx, x, count ? y + 3. : y);
    pv_release_2d(ctx, 0, 0);
    assert(!pv_roam_scene(ctx, epoch, PV_ROAM_READY, NULL, 0));
    if (count) call(PV_LEDGE_SAMPLE, 0, rows, count);
    step(200);
    if (count) call(PV_LEDGE_SAMPLE, 0, rows, count);
    const PvFrameEx f = step(150);
    assert(pv_support(ctx) == (count ? 1u : 0u));
    assert(fabs(f.base.x - x) < 1e-6 && fabs(f.base.y - y) < 1e-6);
    assert(life().quiet_left_ms == 300000);
    if (info.clip_count == 1) assert(!f.base.next_ms);
}

static void sides(int balance) {
    PvWindow wide[] = {{2, 0, 300, 300, 600}, {1, 100, 360, 900, 600}};
    const double pad = 0.65 * size * 5. / 6.;
    /* Balance starts narrow only on the opposite side, so the direction
     * comes from one real contraction rather than an arbitrary tie. */
    if (balance && left) wide[1].right = 500. + pad;
    if (balance && !left) wide[0].right = 500. - pad;
    PvWindow narrow[2];
    memcpy(narrow, wide, sizeof wide);
    if (left) narrow[0].right = 500. - pad;
    else narrow[1].right = 500. + pad;
    place(500., wide, 2);
    observe(wide, 2, 3);
    observe(narrow, 2, 6);
    observe(wide, 2, 5);
}

static void visit(int corner) {
    const PvWindow row = {1, 100, 360, 900, 600};
    if (corner) {
        place(left ? 995. - size / 2. : 5. + size / 2., NULL, 0);
        const PvFrameEx origin = step(0);
        watch(18000);
        const PvFrameEx f = step(0);
        assert(!pv_support(ctx) && f.base.x == origin.base.x && f.base.y == origin.base.y);
    } else {
        place(left ? 600. : 400., &row, 1);
        observe(&row, 1, 90);
    }
    assert(life().quiet_left_ms == 300000 - now);
}

static void jump(void) {
    const PvWindow banks[] = {
        {1, left ? 700. : 100., 174, left ? 900. : 300., 600},
        {2, left ? 468. : 332., 174, left ? 668. : 532., 600}
    };
    place(left ? 752. : 248., banks, 2);
    observe(banks, 2, 9);
    assert(!pv_roam_scene(ctx, epoch, PV_ROAM_BUSY, NULL, 0));
    assert(!pv_play_reset(ctx, epoch));
    uint32_t kind = PV_PACK_NONE;
    assert(!pv_pack_capability(pack, PV_EVT_CROSS_READY, &kind));
    if (reduced || kind == PV_CAP_NONE) {
        PvLedgeState out;
        assert(pv_ledge(ctx, epoch, 0, PV_LEDGE_OPEN, banks, 2, &out) == PV_PACK_REJECTED);
        assert(!out.phase && !out.token && !out.directions && !state().phase);
        assert(pv_support(ctx) == 1);
        return;
    }
    const PvLedgeState menu = call(PV_LEDGE_OPEN, 0, banks, 2);
    assert(menu.phase == PV_LEDGE_PHASE_MENU);
    assert(menu.directions == (left ? PV_LEDGE_DIR_LEFT : PV_LEDGE_DIR_RIGHT));
    const PvLedgeState prep = call(left ? PV_LEDGE_LEFT : PV_LEDGE_RIGHT, menu.token, banks, 2);
    assert(prep.phase == PV_LEDGE_PHASE_READY && prep.token != menu.token);
    assert(!pv_roam_scene(ctx, epoch, PV_ROAM_READY, NULL, 0));
    const uint32_t pick = now;
    uint32_t next = pick + 200;
    while (!(step(0).flags & PV_FLAG_LEDGE_DUE)) {
        assert(now - pick < 437 && pv_support(ctx) == 1);
        if (now == next) {
            assert(call(PV_LEDGE_SAMPLE, 0, banks, 2).token == prep.token);
            next += 200;
        }
        const PvFrameEx f = step(0);
        assert(f.event == PV_EVT_CROSS_READY);
        advance(f, delay(f, next));
    }
    const PvLedgeState due = state();
    assert(due.phase == PV_LEDGE_PHASE_DUE && due.token == prep.token && now - pick >= 420);
    const PvLedgeState air = call(PV_LEDGE_VERIFY, prep.token, banks, 2);
    assert(air.phase == PV_LEDGE_PHASE_AIR && air.token != prep.token && air.contact_ms == 490);
    const uint32_t launch = now;
    uint32_t fresh = now;
    while (step(0).flags & PV_FLAG_CROSS_AIR) {
        const PvFrameEx f = step(0);
        assert(!pv_support(ctx) && f.event == PV_EVT_CROSS_AIR);
        assert((f.flags & PV_FLAG_AIRBORNE) && !(f.flags & (PV_FLAG_ROAM_AIR | PV_FLAG_TAPPABLE)));
        assert(f.base.next_ms && f.base.next_ms <= 16 && now - launch < 490);
        const uint32_t dt = delay(f, launch + 507), contact = state().contact_ms;
        assert(contact == 490 - (now - launch));
        if (now - fresh + dt >= 80 || (contact && dt >= contact)) {
            assert(call(PV_LEDGE_AIR, air.token, banks, 2).token == air.token);
            fresh = now;
        }
        advance(f, dt);
    }
    assert(pv_support(ctx) == 2 && step(0).event == PV_EVT_CROSS_LAND);
    assert(!state().phase && now - launch >= 490 && now - launch <= 506);
    call(PV_LEDGE_SAMPLE, 0, banks, 2);
    watch(now + 200);
    call(PV_LEDGE_SAMPLE, 0, banks, 2);
    if (cadence != 60) {
        watch(launch + 840);
        assert(life().quiet_left_ms == 300000);
    }
    watch(now + 200);
    assert(life().quiet_left_ms == 300840 + launch - now && pv_support(ctx) == 2);
}

int main(int argc, char **argv) {
    assert(argc == 7 || argc == 11);
    const char *scene = argv[2];
    cadence = (uint32_t)atoi(argv[3]);
    left = atoi(argv[4]);
    reduced = atoi(argv[5]);
    if (argc == 11) {
        pressed_event = (uint32_t)atoi(argv[7]);
        pressed_tile = (uint32_t)atoi(argv[8]);
        u = (atoi(argv[9]) + .5) / atoi(argv[1]);
        v = (atoi(argv[10]) + .5) / atoi(argv[1]);
    }
    if (!strcmp(argv[6], "builtin")) builtin(argv[1], scene);
    else {
        start(argv[1]);
        PvLedgeState out;
        assert(pv_ledge(ctx, epoch, 0, PV_LEDGE_ENABLE, NULL, 0, &out) == PV_PACK_REJECTED);
        /* Advance the preview's synthetic local clock from 08:00 to 22:00. */
        if (!strcmp(scene, "nap")) assert(!pv_life_sync(ctx, 1735740000000LL, 480, 0));
        assert(!call(PV_LEDGE_FIXTURE, 0, NULL, 0).phase);
    }
    if (reduced) command(PV_CMD_REDUCE);
    pairs();
    if (!strcmp(scene, "jump")) jump();
    else if (!strcmp(scene, "side") || !strcmp(scene, "balance")) sides(!strcmp(scene, "balance"));
    else {
        assert(!strcmp(scene, "fish") || !strcmp(scene, "nap") || !strcmp(scene, "corner"));
        visit(!strcmp(scene, "corner"));
    }
    assert(!pressed_event && !trace.event);
    finish();
    return 0;
}
