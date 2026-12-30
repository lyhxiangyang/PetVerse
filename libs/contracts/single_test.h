/* Included by abi_test.c. The same calls exercise the static library and DLL. */
CHECK_LAYOUT(PV_OPEN_LOCAL == 1 && PV_OPEN_PREVIEW == 2 && PV_OPEN_SINGLE == 3, "open modes");

static void check_probe(const char *path, int32_t status, const PvIdentity *expected) {
    PvIdentity out, empty;
    memset(&out, 0xff, sizeof out);
    memset(&empty, 0, sizeof empty);
    assert(pv_local_identity(path, &out) == status);
    assert(!memcmp(&out, expected ? expected : &empty, sizeof out));
}

static void check_qingya(void *s, const PvPack *pack) {
    assert(capability(pack, PV_EVT_AIR_GLIDE) == PV_CAP_DIRECT);
    assert(capability(pack, PV_EVT_INVITE_OFFER) == PV_CAP_DIRECT);
    assert(capability(pack, PV_EVT_EDGE_PEEK) == PV_CAP_DIRECT);
    assert(capability(pack, PV_EVT_EDGE_CLIMB) == PV_CAP_DIRECT);
    assert(capability(pack, PV_EVT_EDGE_HANG) == PV_CAP_DIRECT);
    char text[PV_SPEECH_TEXT_CAPACITY];
    uint32_t bubble = UINT32_MAX;
    assert(pv_speech_text(s, PV_SPEECH_HELP, 0, text, sizeof text, &bubble) && !bubble);
    assert(strstr(text, "滑翔") && strstr(text, "等它举起手，再单击回应。") && strstr(text, "主动交流"));
    assert(!strstr(text, "星月") && strstr(text, "探头") && strstr(text, "挂住"));
    assert(strstr(text, "往下爬") && !strstr(text, "预览时"));
    assert(pv_pack_text(pack, PV_TEXT_MENU_LABEL, 1, text, sizeof text) && !strcmp(text, "撑伞"));
    assert(pv_pack_text(pack, PV_TEXT_MENU_LABEL, 6, text, sizeof text) && !strcmp(text, "踩水花"));
    pro_examples(s);
}

static void exercise_single(const char *path, const PvPack *chosen, const PvPack *other,
                            const char *pack_id, const char *default_name) {
    check_probe(path, PV_PACK_OK, NULL);
    void *s = open_session(path, chosen, PV_OPEN_SINGLE);
    const PvIdentity empty = identity(s);
    assert(!empty.epoch && !empty.instance_id[0] && !strcmp(empty.pack_id, pack_id));
    check_probe(path, PV_PACK_OK, NULL);
    void *late = open_session(path, other, PV_OPEN_SINGLE);
    assert(!pv_life_sync(late, now_ms, 0, 0));
    assert(pv_adopt(s, "") == PV_PACK_REJECTED);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, "  "));
    assert(capability(chosen, PV_EVT_INVITE_OFFER) == PV_CAP_DIRECT);
    assert(capability(chosen, PV_EVT_INVITE_HIT) == PV_CAP_DIRECT);
    const uint32_t guides[] = {PV_SPEECH_HELP, PV_SPEECH_COMPACT_HELP};
    char text[PV_SPEECH_TEXT_CAPACITY];
    uint32_t style = UINT32_MAX;
    for (size_t i = 0; i < sizeof guides / sizeof *guides; ++i) {
        assert(pv_speech_text(s, guides[i], 0, text, sizeof text, &style) && !style);
        assert(strstr(text, "等它举起手，再单击回应。") && !strstr(text, "表演"));
    }
    const PvIdentity id = identity(s);
    check_uuid(id.instance_id);
    assert(id.epoch == 1 && !strcmp(id.pack_id, pack_id) && strcmp(id.instance_id, id.pack_id));
    assert(pv_adopt(late, "并发") == PV_STALE_EPOCH && !step_ex(late, 0).base.adopted);
    pv_close(late);
    check_probe(path, PV_PACK_OK, &id);
    char name[PV_NAME_CAPACITY];
    assert(pv_name(s, name, sizeof name) && !strcmp(name, default_name));
    pv_bounds(s, 0, 0, 1000, 720);
    command(s, PV_CMD_RECOVER);
    assert(step_ex(s, 0).base.size == 96 && !pro_state(s).options);
    assert(pro_state(s).flags & PV_PRO_AVAILABLE);
    if (chosen != bundle) check_qingya(s, chosen);
    const PvFrameEx frame = step_ex(s, 0);
    const uint64_t ticket = pv_probe_intent(s, &frame, PV_INTENT_PAT);
    assert(ticket && pv_adopt_new(s, id.epoch, chosen, "") == PV_PACK_REJECTED);
    assert(pv_adopt_new(s, id.epoch, other, "") == PV_PACK_REJECTED);
    assert(pv_select_instance(s, id.epoch, chosen, id.instance_id) == PV_PACK_REJECTED);
    assert(pv_select_instance(s, id.epoch, other, id.instance_id) == PV_PACK_REJECTED);
    assert(pv_commit_touch(s, ticket) >= 0);
    uint32_t count = 0;
    assert(!pv_list_instances(s, NULL, 0, &count) && count == 1);
    assert(!pv_rename(s, id.epoch, "云朵"));
    command(s, PV_CMD_SIZE_104);
    command(s, PV_CMD_REDUCE);
    assert(!pv_proactive_set(s, id.epoch, PV_PRO_ON));
    assert(!pv_life_sync(s, now_ms, 0, PV_HOST_EXIT));
    pv_close(s);

    void *refused = &count;
    assert(pv_open_pack_ex(path, other, PV_OPEN_SINGLE, &refused) == PV_PACK_MISMATCH && !refused);
    assert(pv_open_pack_ex(path, bundle, PV_OPEN_LOCAL, &refused) == PV_STORE_VERSION && !refused);
    assert(pv_open_pack_ex(path, chosen, PV_OPEN_PREVIEW, &refused) == PV_PACK_INVALID_ARG && !refused);
    s = open_session(":memory:", chosen, PV_OPEN_PREVIEW);
    assert(!pv_life_sync(s, now_ms, 0, 0) && !pv_adopt(s, "预览"));
    assert(!pv_rename(s, epoch(s), "仅预览"));
    assert(pv_name(s, name, sizeof name) && !strcmp(name, "仅预览"));
    for (size_t i = 0; i < sizeof guides / sizeof *guides; ++i) {
        assert(pv_speech_text(s, guides[i], 0, text, sizeof text, &style) && !style);
        assert(strstr(text, "可在键盘操作中查看包内表演。") && !strstr(text, "设置"));
    }
    assert(!pro_state(s).options && pv_proactive_set(s, epoch(s), PV_PRO_ON) == PV_PACK_REJECTED);
    pv_close(s);
    check_probe(path, PV_PACK_OK, &id);
    s = open_session(path, chosen, PV_OPEN_SINGLE);
    const PvIdentity restored = identity(s);
    assert(!memcmp(&id, &restored, sizeof id));
    assert(!pv_life_sync(s, now_ms + 1000, 0, 0));
    assert(pv_name(s, name, sizeof name) && !strcmp(name, "云朵"));
    assert(step_ex(s, 0).base.size == 104 && step_ex(s, 0).base.reduced);
    assert(pro_state(s).options == PV_PRO_ON);
    pv_close(s);
}

static void test_single_profiles(const char *local, const char *star, const char *qingya) {
    PvPackInfo info;
    PvPack *foreign = load_manifest("assets/tests/fixtures/grid-a.json", &info);
    PvPack *sprout = load_manifest("assets/qingya/manifest.json", &info);
    assert(info.menu_count == 7);
    assert(!pv_pack_is_bundled(NULL) && !pv_pack_is_bundled(foreign));
    assert(pv_pack_is_bundled(bundle) == 1 && pv_pack_is_bundled(sprout) == 1);
    assert(pv_local_identity(star, NULL) == PV_PACK_INVALID_ARG);
    check_probe(NULL, PV_PACK_INVALID_ARG, NULL);
    check_probe("\xff", PV_PACK_INVALID_ARG, NULL);
    check_probe(":memory:", PV_PACK_INVALID_ARG, NULL);
    check_probe("file:profile", PV_PACK_INVALID_ARG, NULL);
    check_probe(local, PV_STORE_VERSION, NULL);
    void *s = &info;
    assert(pv_open_pack_ex(local, bundle, PV_OPEN_SINGLE, &s) == PV_STORE_VERSION && !s);
    assert(pv_open_pack_ex(star, foreign, PV_OPEN_SINGLE, &s) == PV_PACK_MISMATCH && !s);
    assert(pv_open_pack_ex(qingya, sprout, PV_OPEN_LOCAL, &s) == PV_PACK_MISMATCH && !s);
    assert(pv_open_pack_ex(":memory:", sprout, PV_OPEN_SINGLE, &s) == PV_PACK_INVALID_ARG && !s);
    exercise_single(star, bundle, sprout, "fb6c7cf4-b606-4283-8bf0-b0661dcdba05", "星月");
    exercise_single(qingya, sprout, bundle, "75e07656-3743-44e9-9d76-f0a1153be1d3", "晴芽");
    pv_pack_close(sprout);
    pv_pack_close(foreign);
}
