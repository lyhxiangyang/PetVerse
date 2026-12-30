/* Legacy actions not exercised by the dedicated contact, roam, ledge,
 * input and play fixtures. The same synthetic SINGLE host also opts in
 * to chains, so a path which never starts one must still be observable. */
#ifndef PETVERSE_DAILY_H
#define PETVERSE_DAILY_H

static void watch(const char *name, uint32_t duration, uint32_t cadence) {
    Trace s = {0};
    s.name = name;
    PvFrameEx f = step(0);
    for (uint32_t t = 0; t < duration;) {
        assert(!hint().phase);
        if (!f.base.next_ms) {
            assert(f.event == PV_EVT_POSE_BASE);
            advance(duration - t);
            break;
        }
        sample(&s, f, t);
        uint32_t dt = delta(f, t, cadence);
        if (dt > duration - t) dt = duration - t;
        t += dt;
        f = advance(dt);
    }
}

static void daily(int left, uint32_t cadence) {
    const double floor_y = 720. - size, body = size * 5. / 6.;
    face(left);
    pv_bounds(ctx, 0., 0., size, 720.);
    command(PV_CMD_SIT);
    watch("idle", 602700, cadence);
    command(PV_CMD_STAND);
    watch("stand", 1800, cadence);
    pv_bounds(ctx, 0., 0., 1000., 720.);
    face(left);
    command(PV_CMD_ENTER);
    watch("hover", 1200, cadence);
    assert(step(0).event == PV_EVT_INVITE_OFFER);
    command(PV_CMD_LEAVE);
    command(PV_CMD_RECOVER);
    face(left);
    command(PV_CMD_OPEN_CHAT);
    watch("chat", 1050, cadence);
    for (uint32_t category = 0; category < 3; ++category) {
        uint32_t bubble = 0;
        char text[PV_SPEECH_TEXT_CAPACITY];
        assert(pv_reply_ex(ctx, epoch, category, text, PV_SPEECH_TEXT_CAPACITY, &bubble));
        assert(bubble && bubble <= PV_BUBBLE_MIST);
        watch("reply", 2100, cadence);
    }
    command(PV_CMD_CLOSE_CHAT);
    face(left);
    pv_drag(ctx, 400., 200.);
    watch("held", 1100, cadence);
    pv_cancel_drag(ctx);
    watch("cancel", 3500, cadence);

    pv_drag(ctx, 450., floor_y);
    pv_release_2d(ctx, 0., 0.);
    watch("soft", 350, cadence);
    pv_drag(ctx, 450., floor_y - body);
    pv_release_2d(ctx, 0., -8. * body);
    watch("apex", 1500, cadence);
    pv_drag(ctx, 450., 8.);
    pv_release_2d(ctx, 0., -8. * body);
    watch("ceiling", 380, cadence);
    pv_drag(ctx, 450., floor_y - 1.2 * body);
    pv_release_2d(ctx, 0., 0.);
    watch("hard", 750, cadence);
    pv_drag(ctx, 450., floor_y - 5. * body);
    pv_release_2d(ctx, 0., 0.);
    watch("glide", 3000, cadence);
    pv_drag(ctx, 450., floor_y - .4 * body);
    pv_release_2d(ctx, (left ? -8. : 8.) * body, 0.);
    watch("throw", 700, cadence);
    command(PV_CMD_WALK);
    watch("walk", 700, cadence);
    command(PV_CMD_RUN);
    watch("run", 750, cadence);

    const PvWindow rows[] = {{2, 100, 330, 440, 600}, {1, 100, 360, 900, 600}};
    pv_drag(ctx, 400., 240.);
    pv_windows(ctx, &rows[1], 1);
    pv_drag(ctx, 400., 363. - size * (double)info.baseline / info.cell);
    pv_release_2d(ctx, 0., 0.);
    advance(350);
    assert(pv_support(ctx) == 1);
    pv_windows(ctx, rows, 2);
    assert(pv_support(ctx) == 1 && step(0).base.x >= 400. + .25 * body);
    watch("adjust", 200, cadence);
    pv_drag(ctx, 390., 230.);
    watch("lift", 210, cadence);
}
#endif
