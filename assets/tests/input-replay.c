/* Read capabilities and invitations independently of the frame tests. */
#include "replay-scene.h"

static void inspect(uint32_t first, uint32_t last) {
    const uint32_t ranges[][2] = {
        {1000, 1020}, {1101, 1128}, {1201, 1209}, {1301, 1303}, {1401, 1412},
        {1501, 1506}, {1511, 1513}, {1601, 1606}, {1701, 1706}, {1711, 1714}, {1801, 1802}, {1901, 1902}
    };
    uint32_t count = 0;
    assert(first <= last);
    assert((!first && !last) || (first >= PV_EVT_REUNION_CALM && last <= PV_EVT_REUNION_PLAY) ||
           (first >= PV_EVT_ANSWER_COZY && last <= PV_EVT_ANSWER_STRETCH) ||
           (first == PV_EVT_BUBBLE_LIFT && last == PV_EVT_BUBBLE_POP));
    assert(pv_pack_is_bundled(pack) == (uint32_t)!first);
    for (size_t i = 0; i < sizeof ranges / sizeof ranges[0]; ++i) {
        for (uint32_t code = ranges[i][0]; code <= ranges[i][1]; ++code) {
            uint32_t kind = PV_PACK_NONE;
            assert(!pv_pack_capability(pack, code, &kind));
            assert(kind == (code >= first && code <= last ? PV_CAP_NONE : PV_CAP_DIRECT));
            ++count;
        }
    }
    assert(count == 102 && info.schema == 7u);
    for (uint32_t line = 1; line <= 36; ++line) {
        PvProactiveExample e = {0};
        const int32_t result = pv_proactive_preview(ctx, 0, line, &e);
        if (result == PV_PACK_REJECTED) assert(!e.line_id && !e.bubble && !e.kind);
        else assert(!result && e.line_id == line && (e.kind == PV_PRO_SAY || e.kind == PV_PRO_ASK));
        for (uint32_t field = PV_PRO_TEXT; field <= PV_PRO_RESPONSE; ++field) {
            char text[PV_PRO_TEXT_CAPACITY];
            const uint32_t n = pv_proactive_text(ctx, line, field, text, sizeof text);
            assert(!!n == (e.kind == PV_PRO_ASK || (e.kind == PV_PRO_SAY && field == PV_PRO_TEXT)));
        }
        printf("%u %u\n", line, e.kind);
    }
}

/* A probe alone is not proof of a response. Wait through a possible join
 * and require two different non-transition tiles in this one performance. */
static void response(const char *tag, uint32_t event) {
    Trace s = {0};
    s.name = tag;
    uint32_t t = 0, first = PV_PACK_NONE;
    for (; t < 6000; ++t) {
        const PvFrameEx f = step(t ? 1 : 0);
        assert(f.event == event);
        sample(&s, f, t);
        if (f.flags & PV_FLAG_TRANSITION) continue;
        if (first == PV_PACK_NONE) first = f.physical;
        else if (first != f.physical) {
            const PvFrameEx held = step(1);
            assert(held.event == event && held.physical == f.physical && !(held.flags & PV_FLAG_TRANSITION));
            return;
        }
    }
    assert(first != PV_PACK_NONE && t < 6000);
}

/* The built-in first menu entry opens an offer, not a Manual show.
 * Follow both the unanswered and accepted paths using only public input. */
static void invitation(void) {
    Trace offer = {0}, timeout = {0};
    offer.name = "offer";
    timeout.name = "timeout";
    uint32_t open = PV_PACK_NONE, close = PV_PACK_NONE, end = PV_PACK_NONE;
    uint32_t t = 0;
    for (; t < 7000; ++t) {
        const PvFrameEx f = step(t ? 1 : 0);
        if (f.flags & PV_FLAG_CAN_ACCEPT) {
            assert(close == PV_PACK_NONE && f.event == PV_EVT_INVITE_OFFER);
            if (open == PV_PACK_NONE) open = t;
        } else if (open != PV_PACK_NONE && close == PV_PACK_NONE) close = t;
        if (f.event == PV_EVT_INVITE_OFFER) {
            assert(end == PV_PACK_NONE);
            sample(&offer, f, t);
        } else if (f.event == PV_EVT_INVITE_TIMEOUT) {
            if (end == PV_PACK_NONE) end = t;
            sample(&timeout, f, t - end);
        } else {
            assert(f.event == PV_EVT_POSE_BASE);
            break;
        }
    }
    assert(open < close && close <= end && end < t && t < 7000);
    printf("window %u %u %u %u\n", open, close, end, t - end);
    assert(!pv_perform(ctx, epoch, 0));
    const PvFrameEx active = step(open);
    const uint64_t ticket = pv_probe_intent(ctx, &active, PV_INTENT_ACCEPT);
    assert(ticket && pv_commit_touch(ctx, ticket) == PV_EFFECT_NONE);
    assert(pv_commit_touch(ctx, ticket) == PV_PACK_REJECTED);
    response("hit", PV_EVT_INVITE_HIT);
}

static void touch(int argc, char **argv) {
    assert(argc > 4 && !(argc % 2));
    const int sign = atoi(argv[3]);
    const double floor_y = 720. - size;
    for (int i = 4; i < argc; i += 2) {
        pv_drag(ctx, 400, floor_y);
        pv_release_2d(ctx, 450. * sign, 0);
        const PvFrameEx f = step(350);
        assert(f.event == PV_EVT_POSE_BASE && f.zone_set && (f.flags & PV_FLAG_TAPPABLE));
        assert(f.base.facing_left == (uint32_t)(sign < 0));
        const double x = (atoi(argv[i]) + .5) / size, y = (atoi(argv[i + 1]) + .5) / size;
        const uint64_t ticket = pv_probe_touch_v2(ctx, &f, sign < 0 ? 1. - x : x, y);
        assert(ticket);
        const int32_t effect = pv_commit_touch(ctx, ticket);
        assert(effect >= 0 && pv_commit_touch(ctx, ticket) == PV_PACK_REJECTED);
        printf("press %d %u %u %d\n", (i - 4) / 2, f.base.tile, f.physical, effect);
        const uint32_t event = step(0).event;
        assert(event == PV_EVT_TOUCH_PART || event == PV_EVT_TOUCH_PAT);
        response("touch", event);
    }
    for (uint32_t menu = 0; menu < info.menu_count; ++menu) {
        command(PV_CMD_RECOVER);
        assert(!pv_perform(ctx, epoch, menu));
        printf("menu %u\n", menu);
        if (step(0).event == PV_EVT_INVITE_OFFER) {
            assert(!menu);
            invitation();
        } else response("manual", PV_EVT_MANUAL);
    }
    assert(pv_perform(ctx, epoch, info.menu_count) < 0);
}

/* Preserve the 25 s count and keep stepping the SAME passive session. */
static void passive(void) {
    const PvFrameEx still = step(0);
    uint32_t starts = 0;
    PvFrameEx f = still;
    for (uint32_t t = 100; t <= 60000; t += 100) {
        const uint32_t idle = f.flags & PV_FLAG_IDLE;
        f = step(100);
        assert(f.base.x == still.base.x && f.base.y == still.base.y);
        assert(!(f.flags & (PV_FLAG_CAN_WALK | PV_FLAG_CAN_RUN | PV_FLAG_AIRBORNE | PV_FLAG_TRANSITION)));
        if (idle && !(f.flags & PV_FLAG_IDLE)) {
            assert(f.event == PV_EVT_IDLE_LOOK || f.event == PV_EVT_IDLE_PLAY);
            printf("start %u %u %u %u %u %u %u\n", t, f.event, f.base.action, f.base.tile,
                   f.physical, f.base.facing_left, f.flags & PV_FLAG_TRANSITION);
            ++starts;
        }
        if (t == 25000) assert(starts == 2);
        if (t > 25000 && starts == 3) return;
    }
    assert(starts == 3);
}

/* This synthetic grid has only one intent and two legal variants. The
 * second variant alone owns the part. Running each clip as a menu item
 * would miss both rotation bugs and accidental inheritance of its zone. */
static void variants(void) {
    assert(!pv_roam_scene(ctx, epoch, PV_ROAM_READY, NULL, 0));
    uint32_t started = 0, last = PV_PACK_NONE;
    for (uint32_t t = 0; t < 120000; ++t) {
        const PvFrameEx f = step(1);
        assert(!(f.flags & (PV_FLAG_SCENE_DUE | PV_FLAG_ROAM_AIR)));
        if (f.event == PV_EVT_POSE_BASE) {
            last = PV_PACK_NONE;
            continue;
        }
        assert(f.event == PV_EVT_IDLE_LOOK && !(f.flags & PV_FLAG_TRANSITION));
        if (f.clip == last) continue;
        last = f.clip;
        const uint64_t ticket = pv_probe_touch_v2(ctx, &f, .43, .42);
        assert(!!ticket == !!f.zone_set);
        if (ticket) pv_cancel_touch(ctx, ticket);
        printf("variant %u %u %u %u %u %u %u %u\n", t + 1, f.event, f.base.action, f.base.tile,
               f.physical, f.base.facing_left, f.flags & PV_FLAG_TRANSITION, f.zone_set);
        if (++started == 4) return;
    }
    assert(started == 4);
}

int main(int argc, char **argv) {
    assert(argc >= 3);
    start(argv[1]);
    if (!strcmp(argv[2], "touch")) touch(argc, argv);
    else if (!strcmp(argv[2], "variants")) variants();
    else if (!strcmp(argv[2], "passive")) passive();
    else if (!strcmp(argv[2], "bundled")) inspect(0, 0);
    else {
        assert(!strcmp(argv[2], "changed") && (argc == 4 || argc == 5));
        inspect((uint32_t)atoi(argv[3]), (uint32_t)atoi(argv[argc - 1]));
    }
    finish();
    return 0;
}
