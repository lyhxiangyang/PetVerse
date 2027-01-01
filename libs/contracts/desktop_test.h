/* Synthetic geometry, direct C/C++ consumers, no private controls. */
CHECK_LAYOUT(sizeof(PvDesktopRect) == 32, "desktop rect");
CHECK_LAYOUT(sizeof(PvDesktopInput) == 128, "desktop input");
CHECK_LAYOUT(offsetof(PvDesktopInput, editor) == 32, "editor");
CHECK_LAYOUT(offsetof(PvDesktopInput, candidate) == 96, "candidate");
CHECK_LAYOUT(sizeof(PvDesktopState) == 88, "desktop state");
CHECK_LAYOUT(offsetof(PvDesktopState, event) == 24, "visible event");
CHECK_LAYOUT(offsetof(PvDesktopState, calm) == 56, "observations");
CHECK_LAYOUT(offsetof(PvDesktopState, reserved1) == 84, "reserved tail");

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
