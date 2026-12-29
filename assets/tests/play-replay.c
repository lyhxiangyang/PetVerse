/* Emit only visible changes for the JS atlas comparison. Synthetic milliseconds,
 * one fictitious window, original manifest bytes on stdin, memory preview only. */
#include "../../libs/contracts/pet_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#ifdef NDEBUG
#error "Play replay requires assertions"
#endif

static void *ctx;
static uint64_t epoch;

static PvFrameEx step(uint32_t ms) {
    PvFrameEx f;
    assert(pv_step_v2(ctx, ms, &f) == 0);
    return f;
}

static PvEchoState echo(uint32_t op, uint64_t token) {
    PvEchoState s;
    assert(pv_echo(ctx, epoch, token, op, &s) == 0);
    return s;
}

/* Sample without trusting next_ms. No wake advertised inside a span may
 * skip a tile change, including a join that borrows a placement tile. */
static void trace(uint32_t event, uint32_t duration, uint32_t flip) {
    PvFrameEx f = step(0);
    uint32_t wake = 0, tile = PV_PACK_NONE, physical = PV_PACK_NONE;
    const uint32_t clip = f.clip;
    for (uint32_t t = 0; t < duration; ++t) {
        assert(f.event == event && f.clip == clip && f.base.action == clip + 1);
        assert(!f.zone_set && f.base.facing_left == flip);
        const int joining = event == PV_EVT_LAND_PLACE_LEDGE || event == PV_EVT_LAND_CATCH_LEDGE;
        assert(!!(f.flags & PV_FLAG_TRANSITION) == (joining && t >= 183));
        if (event >= PV_EVT_ECHO_FIRST && event <= PV_EVT_ECHO_THIRD) {
            const PvEchoState s = echo(PV_ECHO_STATE, 0);
            assert(s.phase == PV_ECHO_REPLAYING && s.replay_count == event - PV_EVT_ECHO_FIRST + 1);
        }
        if (tile != f.base.tile || physical != f.physical) {
            assert(wake <= t);
            tile = f.base.tile;
            physical = f.physical;
            printf("%u %u %u %u %u\n", event, t, clip, tile, physical);
        }
        assert(f.base.next_ms && f.base.next_ms <= duration - t);
        if (wake < t + f.base.next_ms) wake = t + f.base.next_ms;
        f = step(1);
    }
}

static void play(uint32_t size, uint32_t catch_ms) {
    PvWindow w = {7, 100, 360, 900, 650};
    pv_windows(ctx, &w, 1);
    pv_drag(ctx, 400, w.top - size * 250.0 / 256 + 2);
    pv_release_2d(ctx, 0, 0);
    const uint32_t original = step(0).base.facing_left;
    trace(PV_EVT_LAND_PLACE_LEDGE, 350, original);
    assert(pv_support(ctx) == w.id && step(0).event == PV_EVT_POSE_BASE);

    w.left += 60;
    w.right += 60;
    pv_windows(ctx, &w, 1);
    trace(PV_EVT_RIDE_RIGHT, 320, 0);
    w.top -= 50;
    w.bottom -= 50;
    pv_windows(ctx, &w, 1);
    trace(PV_EVT_RIDE_UP, 320, original);
    w.top += 50;
    w.bottom += 50;
    pv_windows(ctx, &w, 1);
    trace(PV_EVT_RIDE_DOWN, 320, original);
    w.left -= 60;
    w.right -= 60;
    pv_windows(ctx, &w, 1);
    trace(PV_EVT_RIDE_LEFT, 320, 1);
    pv_windows(ctx, &w, 1);
    trace(PV_EVT_RIDE_STOP, 240, 1);
    assert(step(0).base.facing_left == original);

    pv_drag(ctx, 400, 140);
    for (uint32_t i = 0; i < 3; ++i) {
        step(200);
        pv_drag(ctx, i == 1 ? 400 : 460, 140);
    }
    trace(PV_EVT_DRAG_SWING, 460, original);
    assert(step(0).event == PV_EVT_DRAG_HOLD);
    pv_release_2d(ctx, 0, 0);
    assert(step(40).flags & PV_FLAG_AIRBORNE);
    pv_drag(ctx, 420, 110);
    trace(PV_EVT_DRAG_CATCH, catch_ms, original);
    assert(step(0).event == PV_EVT_DRAG_HOLD);
    step(1200 - catch_ms);
    trace(PV_EVT_DRAG_WAIT, 180, original);
    pv_release_2d(ctx, 0, 0);
    for (uint32_t i = 0; i < 2000 && !pv_support(ctx); ++i) step(1);
    assert(pv_support(ctx) == w.id);
    trace(PV_EVT_LAND_CATCH_LEDGE, 350, original);
    assert(step(0).event == PV_EVT_POSE_BASE);

    const uint32_t a = size == 96 ? 300 : 180, b = size == 96 ? 700 : 1500;
    const uint64_t token = echo(PV_ECHO_OPEN, 0).token;
    assert(echo(PV_ECHO_TAP, token).input_count == 1);
    step(a);
    assert(echo(PV_ECHO_TAP, token).input_count == 2);
    step(b);
    assert(echo(PV_ECHO_TAP, token).phase == PV_ECHO_PAUSING);
    step(300);
    trace(PV_EVT_ECHO_FIRST, a, original);
    trace(PV_EVT_ECHO_SECOND, b, original);
    trace(PV_EVT_ECHO_THIRD, 180, original);
    assert(echo(PV_ECHO_STATE, 0).phase == PV_ECHO_READY && step(0).event == PV_EVT_POSE_BASE);
    assert(echo(PV_ECHO_CLOSE, token).phase == PV_ECHO_CLOSED);
}

int main(int argc, char **argv) {
    static uint8_t data[PV_PACK_MAX_JSON + 1];
#ifdef _WIN32
    /* Bundled identity covers the original bytes, including line endings. */
    assert(_setmode(_fileno(stdin), _O_BINARY) != -1);
#endif
    const size_t len = fread(data, 1, sizeof data, stdin);
    PvPackInfo info;
    PvPack *pack = NULL;
    PvIdentity id = {0};
    assert(argc == 3 && !ferror(stdin) && len <= PV_PACK_MAX_JSON);
    assert(pv_version() == PV_ABI_VERSION && pv_pack_api_version() == PV_PACK_API_VERSION);
    assert(pv_life_api_version() == PV_LIFE_API_VERSION && pv_echo_api_version() == PV_ECHO_API_VERSION);
    assert(!pv_pack_create(data, (uint32_t)len, &pack, &info, NULL, 0));
    assert(pv_pack_is_bundled(pack) == 1);
    assert(!pv_open_pack_ex(":memory:", pack, PV_OPEN_PREVIEW, &ctx));
    pv_pack_close(pack);
    pv_bounds(ctx, 0, 0, 1100, 720);
    assert(!pv_life_sync(ctx, 1735689600000LL, 480, 0));
    assert(!pv_adopt(ctx, ""));
    assert(!pv_identity(ctx, &id));
    assert(id.epoch != 0);
    epoch = id.epoch;
    assert(!pv_command(ctx, epoch, PV_CMD_RECOVER));
    const uint32_t size = (uint32_t)atoi(argv[1]);
    assert(!pv_command(ctx, epoch, size == 96 ? PV_CMD_SIZE_96 : PV_CMD_SIZE_104));
    assert(step(0).base.size == size);
    play(size, (uint32_t)atoi(argv[2]));
    pv_close(ctx);
    return 0;
}
