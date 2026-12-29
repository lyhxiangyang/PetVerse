/* Artwork checks, using only a synthetic area, clock and ledge.
 * Read the already verified manifest on stdin. No profile or desktop access. */
#include "../../libs/contracts/pet_core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error "Artwork replay requires assertions"
#endif

static void *ctx;

static PvFrameEx step(uint32_t ms) {
    PvFrameEx f, still;
    assert(pv_step_v2(ctx, ms, &f) == 0);
    assert(pv_step_v2(ctx, 0, &still) == 0);
    assert(f.event == still.event && f.input_stamp == still.input_stamp);
    assert(f.physical == still.physical && f.base.next_ms == still.base.next_ms);
    return f;
}

static void beat(uint32_t ms, uint32_t event, uint32_t action, uint32_t logical, uint32_t physical) {
    const PvFrameEx f = step(ms);
    assert(f.event == event && f.base.action == action && f.clip + 1 == action);
    assert(f.base.tile == logical && f.physical == physical);
    assert(f.zone_set == 0);
}

static void touch(double u, double v, int effect) {
    const PvFrameEx f = step(0);
    const uint64_t ticket = pv_probe_touch_v2(ctx, &f, u, v);
    assert(ticket && pv_commit_touch(ctx, ticket) == effect);
    assert(pv_commit_touch(ctx, ticket) < 0);
}

static void throw_and_catch(void) {
    pv_drag(ctx, 400, 624);
    pv_release_2d(ctx, 0, -640);
    beat(0, PV_EVT_THROW_UP, 29, 34, 34);
    beat(44, PV_EVT_THROW_UP, 29, 36, 36);
    beat(42, PV_EVT_THROW_UP, 29, 39, 39);
    beat(42, PV_EVT_THROW_UP, 29, 33, 33);
    assert(step(42).event == PV_EVT_AIR_RISE);
    assert(step(0).base.y < 624);
    pv_drag(ctx, 400, 450);
    beat(0, PV_EVT_DRAG_CATCH, 27, 32, 32);
    beat(50, PV_EVT_DRAG_CATCH, 27, 30, 30);
    beat(60, PV_EVT_DRAG_CATCH, 27, 28, 28);
    assert(step(50).event == PV_EVT_DRAG_HOLD);
    assert(step(1039).event == PV_EVT_DRAG_HOLD);
    beat(1, PV_EVT_DRAG_WAIT, 28, 186, 181);
    beat(55, PV_EVT_DRAG_WAIT, 28, 187, 182);
    beat(65, PV_EVT_DRAG_WAIT, 28, 188, 183);
    assert(step(60).event == PV_EVT_DRAG_HOLD);
}

static void landings(void) {
    pv_drag(ctx, 400, 574);
    pv_release_2d(ctx, 0, 0);
    assert(step(249).event == PV_EVT_AIR_FALL);
    beat(1, PV_EVT_LAND_HARD, 30, 43, 43);
    beat(89, PV_EVT_LAND_HARD, 30, 44, 44);
    beat(40, PV_EVT_LAND_HARD, 30, 45, 45);
    assert(step(54).flags & PV_FLAG_TRANSITION);
    assert(step(167).event == PV_EVT_POSE_BASE);

    pv_drag(ctx, 400, 624);
    pv_release_2d(ctx, 0, 0);
    beat(0, PV_EVT_LAND_SOFT, 31, 44, 44);
    beat(75, PV_EVT_LAND_SOFT, 31, 45, 45);
    assert(step(108).flags & PV_FLAG_TRANSITION);
    assert(step(167).event == PV_EVT_POSE_BASE);

    const PvWindow ledge = {99, 100, 400, 730, 690};
    pv_windows(ctx, &ledge, 1);
    pv_drag(ctx, 400, 306.25);
    pv_release_2d(ctx, 0, 0);
    step(350);
    assert(pv_support(ctx) == 99);
    pv_windows(ctx, NULL, 0);
    beat(0, PV_EVT_LEDGE_LOST, 32, 190, 185);
    beat(60, PV_EVT_LEDGE_LOST, 32, 192, 187);
    beat(60, PV_EVT_LEDGE_LOST, 32, 34, 34);
    assert(step(47).event == PV_EVT_AIR_GLIDE);
}

static void single_cell(void) {
    const PvFrameEx idle = step(0);
    assert(idle.event == PV_EVT_POSE_BASE && idle.base.next_ms == 0);
    assert(!pv_probe_touch_v2(ctx, &idle, .5, .5));
    pv_drag(ctx, 400, 500);
    beat(0, PV_EVT_DRAG_HOLD, 1, 0, 0);
    pv_release_2d(ctx, 0, 0);
    beat(50, PV_EVT_AIR_FALL, 1, 0, 0);
    assert(step(1000).base.next_ms == 0);
}

static void zones(void) {
    touch(.5, .25, PV_EFFECT_SPARK);
    beat(0, PV_EVT_TOUCH_PART, 3, 2, 2);
    beat(80, PV_EVT_TOUCH_PART, 3, 1, 1);
    beat(120, PV_EVT_TOUCH_PART, 3, 2, 2);
    beat(120, PV_EVT_TOUCH_PART, 3, 0, 0);
    assert(step(80).event == PV_EVT_POSE_BASE);
    touch(.5, .50, PV_EFFECT_HEART);
    beat(0, PV_EVT_TOUCH_PAT, 2, 1, 1);
    assert(step(700).event == PV_EVT_POSE_BASE);
    touch(.5, .75, PV_EFFECT_NONE);
    beat(0, PV_EVT_TOUCH_PART, 3, 2, 2);
    assert(step(400).event == PV_EVT_POSE_BASE);
}

int main(int argc, char **argv) {
    static uint8_t data[PV_PACK_MAX_JSON + 1];
    const size_t len = fread(data, 1, sizeof data, stdin);
    PvPackInfo info;
    PvPack *pack = NULL;
    uint32_t capability = 0;
    assert(argc == 2 && !ferror(stdin) && len <= PV_PACK_MAX_JSON);
    assert(pv_version() == PV_ABI_VERSION && pv_pack_api_version() == PV_PACK_API_VERSION);
    assert(pv_life_api_version() == PV_LIFE_API_VERSION && pv_echo_api_version() == PV_ECHO_API_VERSION);
    assert(pv_pack_create(data, (uint32_t)len, &pack, &info, NULL, 0) == 0);
    assert(info.schema == 5 && pv_pack_is_bundled(pack) == (uint32_t)(strcmp(argv[1], "star") == 0));
    assert(pv_pack_capability(pack, PV_EVT_AIR_RISE, &capability) == 0);
    assert(pv_open_pack_ex(":memory:", pack, PV_OPEN_PREVIEW, &ctx) == 0);
    pv_pack_close(pack);
    pv_bounds(ctx, 0, 0, 1000, 720);
    assert(pv_life_sync(ctx, 1735689600000LL, 480, 0) == 0);
    assert(pv_adopt(ctx, "") == 0);
    step(700);
    if (strcmp(argv[1], "single") == 0) {
        assert(capability == PV_CAP_SAFE_POSE && info.menu_count == 0);
        single_cell();
    } else if (strcmp(argv[1], "zones") == 0) {
        assert(capability == PV_CAP_SAFE_POSE && info.menu_count == 1);
        zones();
    } else {
        assert(strcmp(argv[1], "star") == 0 && capability == PV_CAP_DEFAULT);
        assert(info.clip_count == 43 && info.logical_count == 226 && info.physical_count == 220 && info.menu_count == 6);
        touch(.32, .72, PV_EFFECT_HEART);
        step(900);
        touch(.43, .42, PV_EFFECT_SPARK);
        step(1500);
        throw_and_catch();
        landings();
    }
    pv_close(ctx);
    return 0;
}
