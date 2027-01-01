/* Synthetic geometry, direct C/C++ consumers, no private controls. */
CHECK_LAYOUT(sizeof(PvDesktopRect) == 32, "desktop rect");
CHECK_LAYOUT(sizeof(PvDesktopInput) == 128, "desktop input");
CHECK_LAYOUT(offsetof(PvDesktopInput, editor) == 32, "editor");
CHECK_LAYOUT(offsetof(PvDesktopInput, candidate) == 96, "candidate");
CHECK_LAYOUT(sizeof(PvDesktopState) == 88, "desktop state");
CHECK_LAYOUT(offsetof(PvDesktopState, event) == 24, "visible event");
CHECK_LAYOUT(offsetof(PvDesktopState, calm) == 56, "observations");
CHECK_LAYOUT(offsetof(PvDesktopState, reserved1) == 84, "reserved tail");

static PvDesktopState desktop_sample(void *s, uint32_t ms) {
    PvDesktopState d;
    PvDesktopInput i;
    memset(&i, 0, sizeof i);
    i.flags = PV_DESK_FRESH | PV_DESK_READY;
    i.gate = PV_PRO_CLEAR;
    const uint64_t e = epoch(s);
    do {
        const uint32_t dt = ms > 200 ? 200 : ms;
        step_ex(s, dt);
        ms -= dt;
        assert(!pv_desktop(s, e, PV_DESK_SAMPLE, &i, NULL, 0, &d));
        assert(!(d.flags & PV_DESK_EXACT) && step_ex(s, 0).event == d.event);
    } while (ms);
    return d;
}

static void desktop_single(const char *path, const PvPack *pack) {
    void *s = open_session(path, pack, PV_OPEN_SINGLE);
    const uint64_t e = epoch(s);
    assert(!pv_life_sync(s, now_ms+2000, 0, 0));
    assert(!pv_proactive_set(s, e, 0));
    command(s, PV_CMD_NORMAL);
    pv_bounds(s, 0, 0, 1200, 800);
    command(s, PV_CMD_RECOVER);
    PvDesktopState d;
    assert(!pv_desktop(s, e, PV_DESK_ENABLE, NULL, NULL, 0, &d));
    desktop_sample(s, 0);
    d = desktop_sample(s, 1800);
    assert(d.scene == PV_DESK_NEAR && (d.flags & PV_DESK_CONTEXT) && !d.token);
    assert(!pv_desktop(s, e, PV_DESK_TALK, NULL, NULL, 0, &d));
    assert(d.phase == PV_DESK_QUESTION && (d.flags & PV_DESK_CHOICES) && d.token);
    char buf[PV_DESK_TEXT_CAPACITY];
    for (unsigned f = PV_DESK_LINE; f <= PV_DESK_LABEL_B; ++f)
        assert(pv_desktop_text(s, e, d.token, f, 0, buf, sizeof buf));
    PvDesktopInput answer;
    memset(&answer, 0, sizeof answer);
    answer.token = d.token;
    assert(!pv_desktop(s, e, PV_DESK_FIRST, &answer, NULL, 0, &d));
    assert(d.phase == PV_DESK_REPLY && !(d.flags & PV_DESK_CHOICES) && d.token != answer.token);
    const uint64_t reply = d.token;
    assert(!pv_desktop_text(s, e, reply, PV_DESK_LABEL_A, 0, buf, sizeof buf));
    assert(pv_desktop(s, e, PV_DESK_SECOND, &answer, NULL, 0, &d) == PV_PACK_REJECTED);
    assert(!pv_desktop(s, e, PV_DESK_STATE, NULL, NULL, 0, &d) && d.token == reply);
    assert(!pv_desktop(s, e, PV_DESK_RESET, NULL, NULL, 0, &d));
    assert(!d.token && !(d.flags & (PV_DESK_CONTEXT | PV_DESK_CHOICES | PV_DESK_SAFE)));
    pv_close(s);
}

static void test_desktop(void) {
    assert(PV_DESKTOP_API_VERSION == 1 && pv_desktop_api_version() == 1);
    void *s = open_session(":memory:", bundle, PV_OPEN_PREVIEW);
    assert(!pv_life_sync(s, now_ms, 0, 0));
    assert(!pv_adopt(s, ""));
    pv_bounds(s, -1200, 0, 0, 800);
    command(s, PV_CMD_RECOVER);
    PvDesktopState d;
    PvDesktopInput i;
    memset(&i, 0, sizeof i);
    const uint64_t e = epoch(s);
    assert(pv_desktop(s, e+1, PV_DESK_FIXTURE, NULL, NULL, 0, &d) == PV_STALE_EPOCH);
    assert(!d.flags && !d.token);
    assert(pv_desktop(s, e, PV_DESK_ENABLE, NULL, NULL, 0, &d) == PV_PACK_REJECTED);
    assert(!pv_desktop(s, e, PV_DESK_FIXTURE, NULL, NULL, 0, &d));
    assert(d.options == PV_DESK_DEFAULT && d.flags == PV_DESK_ENABLED);
    i.flags = PV_DESK_FRESH | PV_DESK_READY;
    i.gate = PV_PRO_CLEAR;
    assert(!pv_desktop(s, e, PV_DESK_SAMPLE, &i, NULL, 0, &d));
    assert(d.flags == (PV_DESK_ENABLED | PV_DESK_SAFE) && d.next_ms == 250);
    step_ex(s, 500);
    assert(!pv_desktop(s, e, PV_DESK_STATE, NULL, NULL, 0, &d) && !(d.flags & PV_DESK_SAFE));
    i.flags |= PV_DESK_RISK;
    assert(!pv_desktop(s, e, PV_DESK_SAMPLE, &i, NULL, 0, &d));
    assert(d.flags & PV_DESK_HIDE);
    assert(!step_ex(s, 0).flags);
    i.flags &= ~PV_DESK_RISK;
    assert(!pv_desktop(s, e, PV_DESK_SAMPLE, &i, NULL, 0, &d));
    assert(!(d.flags & PV_DESK_HIDE) && step_ex(s, 0).flags);
    char name[PV_DESK_TEXT_CAPACITY];
    assert(pv_desktop_text(s, e, 0, PV_DESK_ITEM_NAME, PV_DESK_STAR, name, sizeof name) == strlen("小星星"));
    assert(!strcmp(name,"小星星"));
    assert(!pv_desktop_text(s, e, 0, PV_DESK_ITEM_NAME, PV_DESK_STAR, name, 2) && !*name);
    pv_close(s);
}
