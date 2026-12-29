/* Synthetic points, clock and ledge. The caller verifies the pack's original bytes. */
#include "../../libs/contracts/pet_core.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef NDEBUG
#error "Qingya replay requires assertions"
#endif

static void *ctx;
static PvIdentity id;

static PvFrameEx step(uint32_t ms) {
    PvFrameEx f;
    assert(!pv_step_v2(ctx, ms, &f));
    assert(f.input_stamp && !f.reserved && f.physical != PV_PACK_NONE);
    return f;
}

static void command(uint32_t cmd) {
    assert(!pv_command(ctx, id.epoch, cmd));
}

static PvLifeSnapshot life(void) {
    PvLifeSnapshot snapshot;
    assert(!pv_life_snapshot(ctx, &snapshot));
    return snapshot;
}

static void preview(PvPack *pack, const char *pack_id) {
    char name[PV_NAME_CAPACITY], expected[PV_NAME_CAPACITY];
    PvProactiveState pro;
    assert(pv_open_pack_ex(":memory:", pack, PV_OPEN_LOCAL, &ctx) == PV_PACK_MISMATCH && !ctx);
    assert(!pv_open_pack_ex(":memory:", pack, PV_OPEN_PREVIEW, &ctx));
    pv_bounds(ctx, 0, 0, 3000, 720);
    assert(!pv_life_sync(ctx, 1735689600000LL, 480, 0));
    assert(!pv_identity(ctx, &id) && !id.epoch && !id.instance_id[0]);
    assert(!pv_adopt(ctx, ""));
    assert(!pv_identity(ctx, &id) && id.epoch && id.instance_id[0] && !strcmp(id.pack_id, pack_id));
    assert(pv_pack_text(pack, PV_TEXT_DEFAULT_NAME, 0, expected, sizeof expected));
    assert(pv_name(ctx, name, sizeof name) && !strcmp(name, expected));
    assert(pv_proactive_set(ctx, id.epoch, PV_PRO_ON | PV_PRO_IDLE) == PV_PACK_REJECTED);
    assert(!pv_proactive_state(ctx, &pro) && (pro.flags & PV_PRO_HAS_EXAMPLES));
    assert(!(pro.flags & (PV_PRO_AVAILABLE | PV_PRO_SAMPLE)) && !pro.options && !pro.next_ms && !pro.token);
    command(PV_CMD_RECOVER);
}

static void invitation(uint32_t open, uint32_t close, uint32_t hit_ms, uint32_t timeout_ms) {
    assert(!pv_perform(ctx, id.epoch, 0));
    if (open) assert(!(step(open - 1).flags & PV_FLAG_CAN_ACCEPT));
    const PvFrameEx offer = step(open ? 1 : 0);
    assert(offer.event == PV_EVT_INVITE_OFFER && (offer.flags & PV_FLAG_CAN_ACCEPT));
    const PvFrameEx last = step(close - open - 1);
    assert(last.flags & PV_FLAG_CAN_ACCEPT);
    const uint64_t late = pv_probe_intent(ctx, &last, PV_INTENT_ACCEPT);
    const PvFrameEx expired = step(1);
    assert(!(expired.flags & PV_FLAG_CAN_ACCEPT) && expired.event != PV_EVT_INVITE_HIT);
    assert(late && pv_commit_touch(ctx, late) == PV_PACK_REJECTED);
    if (timeout_ms) {
        assert(expired.event == PV_EVT_INVITE_TIMEOUT && step(timeout_ms - 1).event == PV_EVT_INVITE_TIMEOUT);
        assert(step(1).event == PV_EVT_POSE_BASE);
    }

    assert(!pv_perform(ctx, id.epoch, 0));
    const PvFrameEx again = step(open);
    const uint64_t ticket = pv_probe_touch_v2(ctx, &again, again.base.facing_left ? .31 : .69, .58);
    assert(ticket && pv_commit_touch(ctx, ticket) == PV_EFFECT_NONE);
    assert(step(0).event == PV_EVT_INVITE_HIT && pv_commit_touch(ctx, ticket) == PV_PACK_REJECTED);
    assert(step(hit_ms - 1).event == PV_EVT_INVITE_HIT && step(1).event == PV_EVT_POSE_BASE);
}

/* Even an identical seated image cannot revive a press interrupted by a drag. */
static void interrupted_press(void) {
    const PvFrameEx before = step(0);
    const double u = before.base.facing_left ? .57 : .43;
    const uint64_t ticket = pv_probe_touch_v2(ctx, &before, u, .42);
    pv_drag(ctx, before.base.x, before.base.y);
    assert(ticket && (step(0).flags & PV_FLAG_HELD));
    pv_cancel_drag(ctx);
    const PvFrameEx after = step(350);
    assert(after.event == PV_EVT_POSE_BASE && before.physical == after.physical);
    assert(before.input_stamp != after.input_stamp && !pv_probe_touch_v2(ctx, &before, u, .42));
    assert(pv_commit_touch(ctx, ticket) == PV_PACK_REJECTED && !life().reward_left_ms);
}

/* A horizontal release on the floor changes direction without a flight. */
static void mirrored_touch(void) {
    PvFrameEx first = {0};
    uint32_t flip = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        pv_drag(ctx, 400, 624);
        pv_release_2d(ctx, sign * 450., 0);
        const PvFrameEx f = step(350);
        assert(f.event == PV_EVT_POSE_BASE && f.zone_set);
        const double u = f.base.facing_left ? .68 : .32;
        const uint64_t ticket = pv_probe_touch_v2(ctx, &f, u, .72);
        assert(ticket && pv_commit_touch(ctx, ticket) >= 0);
        const PvFrameEx response = step(0);
        assert(response.event == PV_EVT_TOUCH_PART);
        if (sign < 0) {
            first = response;
            flip = f.base.facing_left;
            assert(life().reward_left_ms == 5000 && first.base.mood == f.base.mood + 5);
        } else {
            assert(f.base.facing_left != flip && response.clip == first.clip);
            assert(life().reward_left_ms == 4650 && response.base.mood == first.base.mood);
        }
        command(PV_CMD_SIT);
        const PvFrameEx seated = step(0);
        assert(seated.base.facing_left == f.base.facing_left);
        const uint64_t pat = pv_probe_touch_v2(ctx, &seated, 1.0 - u, .72);
        assert(pat && pv_commit_touch(ctx, pat) >= 0);
        assert(step(0).event == PV_EVT_TOUCH_PAT);
    }
    step(4649);
    assert(life().reward_left_ms == 1);
    command(PV_CMD_RECOVER);
    const PvFrameEx ready = step(1);
    const uint64_t next = pv_probe_touch_v2(ctx, &ready, ready.base.facing_left ? .57 : .43, .42);
    assert(next && pv_commit_touch(ctx, next) >= 0);
    assert(life().reward_left_ms == 5000 && step(0).base.mood == first.base.mood + 5);
}

static void ledge(double size) {
    const PvWindow edge = {7, 100, 360, 900, 650};
    const double y = edge.top - size * 250 / 256;
    pv_windows(ctx, &edge, 1);
    pv_drag(ctx, 400, y + 2);
    pv_release_2d(ctx, 0, 0);
    const PvFrameEx seated = step(350);
    assert(pv_support(ctx) == 7 && seated.event == PV_EVT_POSE_BASE && fabs(seated.base.y - y) < 1e-6);
    const double u = seated.base.facing_left ? .57 : .43;
    const uint64_t ticket = pv_probe_touch_v2(ctx, &seated, u, .42);
    assert(ticket && step(0).input_stamp == seated.input_stamp);
    pv_windows(ctx, NULL, 0);
    const PvFrameEx lost = step(0);
    assert((lost.flags & PV_FLAG_AIRBORNE) && lost.input_stamp != seated.input_stamp);
    assert(!pv_probe_touch_v2(ctx, &seated, u, .42) && pv_commit_touch(ctx, ticket) == PV_PACK_REJECTED);
    pv_drag(ctx, 400, 250);
    assert(step(0).flags & PV_FLAG_HELD);
    pv_release_2d(ctx, 0, 0);
    assert(step(166).event == PV_EVT_AIR_FALL && step(1).event == PV_EVT_AIR_GLIDE);
}

// POINTER.md reference times. After the short apex cue the already running glide is visible.
static void toss(int sign, double y, double speed, uint32_t apex, uint32_t end, double dx) {
    pv_drag(ctx, 1200, y);
    pv_release_2d(ctx, sign * speed, -speed);
    assert(step(apex - 1).event == PV_EVT_AIR_RISE);
    assert(step(1).event == PV_EVT_AIR_APEX);
    assert(step(180).event == PV_EVT_AIR_GLIDE);
    assert(step(end - apex - 181).event == PV_EVT_AIR_GLIDE);
    const PvFrameEx land = step(1);
    assert(land.event == PV_EVT_LAND_GLIDE && fabs(land.base.x - (1200 + sign * dx)) < .01);
    assert(!(step(182).flags & PV_FLAG_TRANSITION) && (step(1).flags & PV_FLAG_TRANSITION));
    assert(step(166).event == PV_EVT_LAND_GLIDE && step(1).event == PV_EVT_POSE_BASE);
}

int main(int argc, char **argv) {
    static uint8_t data[PV_PACK_MAX_JSON + 1];
    const size_t len = fread(data, 1, sizeof data, stdin);
    PvPack *pack = NULL;
    PvPackInfo info;
    assert(argc == 8 && !ferror(stdin) && len <= PV_PACK_MAX_JSON);
    assert(pv_version() == PV_ABI_VERSION && pv_pack_api_version() == PV_PACK_API_VERSION);
    assert(pv_life_api_version() == PV_LIFE_API_VERSION && pv_proactive_api_version() == PV_PROACTIVE_API_VERSION);
    assert(pv_echo_api_version() == PV_ECHO_API_VERSION);
    assert(!pv_pack_create(data, (uint32_t)len, &pack, &info, NULL, 0));
    assert(info.schema == 5 && pv_pack_is_bundled(pack) == 1);
    assert(info.clip_count == 46 && info.logical_count == 144 && info.physical_count == 144 && info.menu_count == 7);
    for (uint32_t i = 0; i < 144; ++i) assert(pv_pack_uses_tile(pack, i) == (uint32_t)(i < 135));
    preview(pack, argv[1]);
    interrupted_press();
    mirrored_touch();
    const uint32_t timeout_ms = (uint32_t)atoi(argv[7]);
    invitation((uint32_t)atoi(argv[2]), (uint32_t)atoi(argv[3]), (uint32_t)atoi(argv[6]), timeout_ms);
    for (int large = 0; large <= 1; ++large) {
        command(large ? PV_CMD_SIZE_104 : PV_CMD_SIZE_96);
        ledge(large ? 104 : 96);
        for (int sign = -1; sign <= 1; sign += 2) {
            if (!large) toss(sign, 624, 320, 200, 482, 117.43);
            toss(sign, 250, 640, large ? 309 : 320, large ? 2760 : 3011, large ? 517.13 : 508.83);
        }
    }
    command(PV_CMD_SIZE_96);
    pv_drag(ctx, 400, 574);
    pv_release_2d(ctx, 0, 0);
    assert(step(249).event == PV_EVT_AIR_FALL && step(1).event == PV_EVT_LAND_HARD);
    pv_drag(ctx, 400, 616);
    pv_release_2d(ctx, 450, 0);
    assert(step(100).event == PV_EVT_LAND_THROW);
    pv_drag(ctx, 400, 624);
    pv_release_2d(ctx, 0, 0);
    assert(step(0).event == PV_EVT_LAND_SOFT);
    command(PV_CMD_REDUCE);
    pv_drag(ctx, 400, 424);
    pv_release_2d(ctx, 640, -640);
    const PvFrameEx fall = step(499);
    const PvFrameEx land = step(1);
    assert(fall.event == PV_EVT_AIR_FALL && fall.base.x == 400 && fall.physical == (uint32_t)atoi(argv[4]));
    assert(land.event == PV_EVT_LAND && land.base.x == 400 && land.physical == (uint32_t)atoi(argv[5]));
    assert(step(350).event == PV_EVT_POSE_BASE);
    invitation(0, 2800, 500, timeout_ms);
    pv_close(ctx);
    pv_pack_close(pack);
    return 0;
}
