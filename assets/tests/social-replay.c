/* Real SINGLE sessions, freshly seeded copies in this test's scratch
 * directory only. Never select an event or trim the framework line pool. */
#include "replay-show.h"

static const int64_t morning = 1704099600000LL;
static const int64_t day_ms = 86400000LL;
static int64_t utc;

static void sync_life(uint32_t mask) {
    assert(!pv_life_sync(ctx, utc, 0, mask));
}

static PvLifeSnapshot life(void) {
    PvLifeSnapshot s;
    assert(!pv_life_snapshot(ctx, &s));
    return s;
}

static PvFrameEx advance(uint32_t dt) {
    utc += dt;
    return step(dt);
}

static void face(int left) {
    const double body = size * 5. / 6.;
    const double vx = (left ? -8. : 8.) * body;
    const double y = 720. - size - .4 * body;
    pv_drag(ctx, 450. - vx * .048, y);
    advance(48);
    pv_drag(ctx, 450., y);
    pv_release_2d(ctx, vx, 0.);
    const PvFrameEx f = advance(800);
    assert((f.flags & PV_FLAG_IDLE) && f.base.facing_left == (uint32_t)left);
}

static void reunion(uint32_t cadence, int reduced) {
    if (reduced) command(PV_CMD_REDUCE);
    sync_life(PV_HOST_ASLEEP);
    assert(!step(0).base.next_ms);
    utc += 1800000;
    sync_life(0);
    advance(749);
    const PvLifeSnapshot before = life();
    const PvFrameEx f = advance(1);
    if (reduced) {
        /* The established motion preference suppresses autonomous returns.
         * Restoring motion must not replay a missed reunion. */
        assert(!before.flags && !life().flags && !f.base.next_ms && f.event == PV_EVT_POSE_BASE);
        command(PV_CMD_NORMAL);
        assert(advance(750).event == PV_EVT_POSE_BASE && !life().flags);
        printf("quiet %u\n", before.mind);
        return;
    }
    assert(before.flags == PV_LIFE_REUNION_PENDING && life().flags == PV_LIFE_REUNION_ACTIVE);
    assert(before.mind <= PV_MIND_PLAYFUL);
    const uint32_t event = PV_EVT_REUNION_CALM + before.mind;
    assert(f.event == event && !f.base.reduced);
    utc += show("reunion", event, cadence);
    assert(!life().flags && !hint().phase);
    assert(advance(750).event == PV_EVT_POSE_BASE && !life().flags);
}

static PvProactiveState send_event(uint32_t op, uint32_t idle) {
    PvProactiveState before, after;
    PvProactiveInput input = {0};
    sync_life(0);
    assert(!pv_proactive_state(ctx, &before));
    assert(!!(before.flags & PV_PRO_SAMPLE) == !!idle);
    input.op = op;
    input.token = op <= PV_PRO_POLL ? 0 : before.token;
    input.gate = PV_PRO_CLEAR;
    input.flags = PV_PRO_READY;
    if (op >= PV_PRO_SHOWN) input.flags |= PV_PRO_VISIBLE;
    if (op > PV_PRO_SHOWN) input.flags |= PV_PRO_CONTINUOUS;
    input.idle = idle;
    assert(!pv_proactive_event(ctx, &input, &after));
    return after;
}

static void invitation(uint32_t line, uint32_t cadence, int reduced) {
    advance(121000);
    sync_life(0);
    assert(!pv_proactive_set(ctx, epoch, PV_PRO_ON | PV_PRO_IDLE));
    assert(send_event(PV_PRO_ENV, PV_PRO_NO_SAMPLE).next_ms == 180000);
    if (line == 35u) {
        /* A real uninterrupted active interval qualifies the break lines. */
        advance(180000);
        for (int i = 0; i < 46; i++) {
            if (i) advance(60000);
            assert(send_event(PV_PRO_POLL, PV_PRO_ACTIVE).phase == PV_PRO_NONE);
        }
        advance(59000);
    } else advance(179000);
    command(PV_CMD_SIT);
    if (reduced) command(PV_CMD_REDUCE);
    const PvFrameEx pose = advance(1000);
    const PvLifeSnapshot before = life();
    assert(before.days >= 366 && !before.quiet_left_ms && pose.event == PV_EVT_POSE_BASE);
    assert(pose.base.reduced == (uint32_t)reduced);
    const PvProactiveState request = send_event(PV_PRO_POLL, PV_PRO_PAUSE);
    assert(request.phase == PV_PRO_PREPARED && request.line_id == line && request.kind == PV_PRO_ASK);
    const PvProactiveState verified = send_event(PV_PRO_VERIFY, PV_PRO_PAUSE);
    assert(verified.phase == PV_PRO_VERIFIED && request.token && verified.token == request.token);
    const PvProactiveState shown = send_event(PV_PRO_SHOWN, PV_PRO_NO_SAMPLE);
    assert(shown.phase == PV_PRO_SHOWING && shown.token == request.token && shown.remaining_ms == 15000);
    advance(500);
    const PvProactiveState reply = send_event(PV_PRO_YES, PV_PRO_NO_SAMPLE);
    assert(reply.phase == PV_PRO_ANSWERED && reply.kind == PV_PRO_REPLY && reply.line_id == line);
    assert(reply.token && reply.token != shown.token && reply.remaining_ms == 6000);
    const PvFrameEx first = step(0);
    assert(first.event >= PV_EVT_ANSWER_COZY && first.event <= PV_EVT_ANSWER_STRETCH);
    assert(first.base.reduced == (uint32_t)reduced && first.base.facing_left == pose.base.facing_left);
    printf("yes %u %u\n", reply.line_id, first.event);
    const uint32_t duration = show("answer", first.event, cadence);
    utc += duration;
    const PvLifeSnapshot after = life();
    assert(after.mood == before.mood && after.play_habit == before.play_habit && after.calm_habit == before.calm_habit);
    assert(!hint().phase && duration <= 2000);
    assert(advance(6000u - duration).event == PV_EVT_POSE_BASE && !hint().phase);
    assert(!send_event(PV_PRO_EXPIRE, PV_PRO_NO_SAMPLE).token);
}

typedef enum { PROFILE_COPY, PROFILE_INIT, PROFILE_ENTRY } Profile;

static void open_profile(const char *points, int day, Profile source) {
    const char *path = source == PROFILE_ENTRY ? "entry.sqlite3" :
                       source == PROFILE_INIT ? "initial.sqlite3" : "trial.sqlite3";
    PvIdentity prior, id;
    pack = read_pack(&info);
    assert(info.schema == 7 && pv_pack_is_bundled(pack));
    assert(!pv_local_identity(path, &prior));
    assert(!pv_open_pack_ex(path, pack, PV_OPEN_SINGLE, &ctx));
    utc = morning + day_ms * day;
    sync_life(0);
    if (source != PROFILE_COPY) {
        assert(!prior.epoch && !pv_adopt(ctx, ""));
        if (source == PROFILE_INIT) return;
    }
    assert(!pv_identity(ctx, &id));
    if (source == PROFILE_COPY) assert(prior.epoch == id.epoch && !strcmp(prior.instance_id, id.instance_id));
    epoch = id.epoch;
    size = (uint32_t)atoi(points);
    assert(epoch && (size == 96 || size == 104));
    if (size == 104) command(PV_CMD_SIZE_104);
    pv_bounds(ctx, 0, 0, 1000, 720);
    assert(!chain(PV_CHAIN_ENABLE, 0, NULL).phase);
}

#include "daily.h"

int main(int argc, char **argv) {
    assert(argc == 7);
    const uint32_t cadence = (uint32_t)atoi(argv[2]);
    const int left = atoi(argv[3]), reduced = atoi(argv[4]);
    const int line = atoi(argv[5]);
    if (!strcmp(argv[5], "old")) {
        PvIdentity id = {0};
        id.epoch = 1;
        pack = read_pack(&info);
        assert(pv_local_identity("initial.sqlite3", &id) == PV_STORE_VERSION && !id.epoch);
        assert(pv_open_pack_ex("initial.sqlite3", pack, PV_OPEN_SINGLE, &ctx) == PV_STORE_VERSION && !ctx);
        pv_pack_close(pack);
        return 0;
    } else if (!strcmp(argv[5], "free") || !strcmp(argv[5], "placed") || !strcmp(argv[5], "standing")) {
        open_profile(argv[1], -366, PROFILE_COPY);
        idle_variants(argv[5], left, cadence, atoi(argv[6]));
        sync_life(PV_HOST_EXIT);
    } else if (!strcmp(argv[5], "daily") || !strcmp(argv[5], "entry")) {
        const int entry = !strcmp(argv[5], "entry");
        open_profile(argv[1], -366, entry ? PROFILE_ENTRY : PROFILE_COPY);
        if (entry) {
            assert(advance(244).event != PV_EVT_LAND_ENTRY);
            assert(advance(1).event == PV_EVT_LAND_ENTRY);
            watch("entry", 350, cadence);
        } else daily(left, cadence);
        sync_life(PV_HOST_EXIT);
    } else if (line < 0) {
        /* Preview the same reunion art via a synthetic pack with an added
         * menu binding. This is a reduced pose check, not a reunion. */
        start(argv[1]);
        assert(!pv_pack_is_bundled(pack));
        face(left);
        command(PV_CMD_REDUCE);
        assert(!pv_perform(ctx, epoch, info.menu_count - 1u));
        show("static", PV_EVT_MANUAL, cadence);
    } else {
        open_profile(argv[1], atoi(argv[6]), line ? PROFILE_COPY : PROFILE_INIT);
        if (line) {
            face(line == 35 || left);
            if (line == 1) reunion(cadence, reduced);
            else invitation((uint32_t)line, cadence, reduced);
        }
        sync_life(PV_HOST_EXIT);
    }
    finish();
    return 0;
}
