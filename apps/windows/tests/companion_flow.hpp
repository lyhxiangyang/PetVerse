// Included by self_test.cpp in namespace pv. Exercise native menu objects,
// child controls and binding guards with synthetic data and no desktop input.
void SelfTest::companionMenu(Command command, const char* target, bool sameNames) {
    const auto current = app.core_.identity();
    app.beginMenu();
    const auto binding = app.menuEpoch_;
    std::unique_ptr<std::remove_pointer_t<HMENU>, decltype(&DestroyMenu)> root(app.menu(), DestroyMenu);
    HMENU list = nullptr;
    for (int pos = 0; pos < GetMenuItemCount(root.get()); ++pos) {
        const auto sub = GetSubMenu(root.get(), pos);
        if (!sub || GetMenuItemID(sub, 0) != static_cast<unsigned>(id(Command::Identity))) continue;
        wchar_t label[64]{};
        GetMenuStringW(root.get(), static_cast<UINT>(pos), label, 64, MF_BYPOSITION);
        require(!list && std::wstring(label) == L"我的伙伴(&M)", "companion menu title");
        list = sub;
    }
    require(list && binding == current.epoch && !app.roster_.empty() &&
            GetMenuItemCount(list) == 3 + static_cast<int>(app.roster_.size()) &&
            GetMenuItemID(list, 1) == static_cast<unsigned>(id(Command::Another)), "missing companion commands");
    unsigned choice = target ? 0u : static_cast<unsigned>(id(command));
    std::set<std::wstring> labels;
    unsigned checked = 0;
    for (unsigned i = 0; i < app.roster_.size(); ++i) {
        const auto& row = app.roster_[i];
        const auto item = GetMenuItemID(list, static_cast<int>(3 + i));
        const auto state = GetMenuState(list, item, MF_BYCOMMAND);
        const bool active = !std::strcmp(row.instance_id, current.instance_id);
        wchar_t raw[160]{};
        GetMenuStringW(list, item, raw, 160, MF_BYCOMMAND);
        const std::wstring label(raw);
        require(item == companionBase + i && !(state & (MF_GRAYED | MF_DISABLED)) &&
                !!(state & MF_CHECKED) == active && labels.insert(label).second &&
                label.find(wide(row.instance_id, 36)) == std::wstring::npos &&
                label.find(wide(row.pack_id, 36)) == std::wstring::npos, "companion menu entry");
        if (sameNames) require(label.find(L"星&&月") != std::wstring::npos, "same name labels");
        if (active) ++checked;
        if (target && !std::strcmp(target, row.instance_id)) choice = item;
    }
    require(checked == 1 && (!sameNames || labels.size() == 2) && choice &&
            !(GetMenuState(list, choice, MF_BYCOMMAND) & (MF_GRAYED | MF_DISABLED)), "companion choice");
    root.reset();
    require(app.endMenu(binding, app.menuSerial_, choice), "companion menu dispatch");
    observe();
}

static constexpr Monitor cardSizes[]{
    {nullptr, {-340, -450, 0, 0}, {192}, {}}, {nullptr, {0, 0, 1024, 768}, {96}, {}},
    {nullptr, {0, 0, 1280, 960}, {144}, {}}, {nullptr, {0, 0, 1920, 1200}, {192}, {}}};

void SelfTest::identityCard(const PvIdentity& identity, bool captureCard) {
    auto& card = app.panel_;
    companionMenu(Command::Identity);
    require(card.view() == View::Identity && card.epoch_ == identity.epoch &&
            test::caption(card.window()).find(app.core_.name()) != std::wstring::npos &&
            test::caption(card.instanceId_) == wide(identity.instance_id, 36) &&
            test::caption(card.packId_) == wide(identity.pack_id, 36), "wrong identity displayed");
    for (const auto& screen : cardSizes) {
        card.position(screen, {}, 0);
        require(card.nameFits_ && card.background_.width() < screen.work.width() &&
                card.background_.height() < screen.work.height(), "identity card fit");
        for (const auto field : {card.instanceId_, card.packId_}) {
            const auto style = GetWindowLongPtrW(field, GWL_STYLE);
            const auto label = GetWindow(field, GW_HWNDPREV);
            require((style & WS_TABSTOP) && (style & ES_READONLY) &&
                    test::caption(label).find(field == card.instanceId_ ? L"伙伴编号" : L"角色包编号") == 0,
                    "inaccessible identity field");
            const auto data = test::caption(field);
            auto dc = card.background_.dc();
            const auto prior = SelectObject(dc, card.editFont_);
            SIZE content{};
            RECT bounds{};
            require(GetTextExtentPoint32W(dc, data.c_str(), 36, &content) &&
                    GetClientRect(field, &bounds) && content.cx <= bounds.right && content.cy <= bounds.bottom,
                    "number clipped");
            SelectObject(dc, prior);
            MSG keyPress{};
            keyPress.hwnd = field;
            keyPress.message = WM_KEYDOWN;
            keyPress.wParam = VK_RETURN;
            require(card.translate(keyPress) && SendMessageW(field, EM_GETSEL, 0, 0) == MAKELONG(0, 36),
                    "identity keyboard selection");
            SendMessageW(field, EM_SETSEL, 2, 5);
            require(SendMessageW(field, EM_GETSEL, 0, 0) == MAKELONG(2, 5), "partial number selection");
            SendMessageW(field, WM_CHAR, 1, 0);
            require(SendMessageW(field, EM_GETSEL, 0, 0) == MAKELONG(0, 36), "identity select all");
            keyPress.wParam = VK_TAB;
            require(card.translate(keyPress), "identity navigation");
        }
    }
    if (captureCard) {
        // Replace even the temporary random UUIDs. No clipboard writes.
        require(SetWindowTextW(card.instanceId_, L"020d270b-321a-4b52-8af2-011122223333") &&
                SetWindowTextW(card.packId_, L"4ae5e3a1-a8d3-48a4-b96c-044455556666"), "mock identity");
        const auto path = output / L"companions";
        savePanel(card, path / L"identity.png", path / L"dark/identity.png", path / L"light/identity.png");
    }
    key(VK_ESCAPE);
    require(card.view() == View::Hidden && !card.packId_ && !card.instanceId_, "identity dismissal");
}

void SelfTest::newForm() {
    const auto before = app.core_.identity();
    const auto traits = life();
    const auto original = app.core_.name();
    auto& card = app.panel_;
    companionMenu(Command::Another);
    require(card.view() == View::Another && card.edit() && card.nickname().empty() &&
            test::caption(card.window()).find(L"保留") != std::wstring::npos &&
            test::caption(card.window()).find(L"切回") != std::wstring::npos, "another explanation");
    SetWindowTextW(card.edit(), std::wstring(25, L'星').c_str());
    click(Command::ConfirmAnother);
    require(card.hasError() && card.view() == View::Another, "invalid second name accepted");
    SetWindowTextW(card.edit(), L"星月");
    SendMessageW(card.edit(), WM_IME_STARTCOMPOSITION, 0, 0);
    for (const UINT code : {VK_ESCAPE, VK_RETURN, VK_TAB}) {
        MSG message{};
        message.hwnd = card.edit();
        message.message = WM_KEYDOWN;
        message.wParam = code;
        require(!card.translate(message), "IME shortcut was intercepted");
    }
    click(Command::ConfirmAnother);
    require(card.view() == View::Another, "IME committed adoption");
    SendMessageW(card.edit(), WM_IME_ENDCOMPOSITION, 0, 0);
    for (const auto& screen : cardSizes) {
        card.position(screen, {}, 0);
        require(card.background_.width() < screen.work.width() &&
                card.background_.height() < screen.work.height(), "another form fit");
        test::Dialogue::controls(card.window());
    }
    const auto path = output / L"companions";
    savePanel(card, path / L"new.png", path / L"dark/new.png", path / L"light/new.png");
    key(VK_ESCAPE);
    require(card.view() == View::Hidden && test::matches(before, app.core_.identity()) &&
            before.epoch == app.epoch_ && app.core_.companions().size() == 1 &&
            app.core_.name() == original && test::traits(traits, life()) &&
            life().reward_left_ms == traits.reward_left_ms, "cancel changed companion");
}

void SelfTest::effects() {
    for (unsigned index = 0; index < 2; ++index) {
        command(Command::Sit);
        waitFor(15);
        const auto side = app.sprite_.width();
        const auto point = test::front[index].local(side, frame().facing_left != 0);
        require(app.hit({app.origin_.x + point.x, app.origin_.y + point.y}), "contact alpha");
        const auto ticket = app.core_.probe(frame(), point, side);
        require(ticket && app.touch(ticket) &&
                app.feedback_ == (index ? PV_EFFECT_SPARK : PV_EFFECT_HEART), "contact effect");
        app.testTime_ += 150;
        send(WM_TIMER, app.timerId(effectTimer));
        test::effectImage(app.sparkle_, output / L"companions/effects" / (index ? L"spark.png" : L"heart.png"));
        app.stopFeedback();
    }
}

test::CompanionEvidence SelfTest::companions(Core& core, Assets& assets, const fs::path& root,
                                             const fs::path& output, Evidence& proof) {
    test::CompanionEvidence result{};
    result.schema = core.info().schema;
    for (const auto branch : {L"effects", L"light", L"dark"})
        fs::create_directories(output / L"companions" / branch);
    core.open(L":memory:");
    {
        App instance(core, assets, true);
        instance.start();
        SelfTest t{instance, output, proof};
        t.click(Command::Adopt);
        t.waitFor(15);
        t.effects();
    }
    const auto file = root / L"companions.sqlite3";
    const std::wstring firstName(24, L'星');
    constexpr auto secondName = L"蓝月";
    PvIdentity a{}, b{};
    PvLifeSnapshot one{}, two{};
    const auto withA = [&] (SelfTest& t, bool elapsed) {
        const auto now = t.life();
        require(test::matches(a, core.identity()) && t.frame().paused && t.frame().reduced &&
                t.frame().size == 104 && core.proactive().options == PV_PRO_ON &&
                test::traits(one, now) && now.calm_habit == one.calm_habit &&
                !(now.flags & test::reunion) && now.reward_left_ms == (elapsed ? 0u : one.reward_left_ms),
                "first companion preferences, traits or cooldown");
    };
    const auto withB = [&] (SelfTest& t) {
        const auto now = t.life();
        require(test::matches(b, core.identity()) && !t.frame().paused && !t.frame().reduced &&
                t.frame().size == 96 && !core.proactive().options && test::traits(two, now) &&
                !now.calm_habit && !now.reward_left_ms && !(now.flags & test::reunion),
                "second companion preferences, traits or cooldown");
    };
    core.open(file);
    {
        App instance(core, assets, true);
        instance.start();
        SelfTest t{instance, output, proof};
        auto& card = instance.panel_;
        SetWindowTextW(card.edit(), L"星&月");
        t.click(Command::Adopt);
        t.waitFor(15);
        a = core.identity();
        require(a.epoch && test::uuidV4(a.instance_id) && test::uuidV4(a.pack_id) &&
                std::strcmp(a.pack_id, a.instance_id) && core.name() == L"星&月", "first identity");
        t.newForm();
        t.command(Command::Pause);
        t.command(Command::Reduce);
        t.command(Command::Large);
        t.command(Command::Speak);
        t.directPat();
        require(!instance.feedback_, "reduced click showed an effect");
        t.command(Command::Sit);
        t.waitFor(15);
        one = t.life();
        require(one.calm_habit == 1 && one.reward_left_ms == 5000, "first contact reward");
        withA(t, false);
        const auto old = t.frame();
        const auto side = instance.sprite_.width();
        const auto ticket = core.probe(old, {side / 2, side / 4}, side);
        const auto oldTimer = instance.timerId(tickTimer);
        const auto oldIcon = instance.trayId();
        require(ticket && old.stamp, "pre-switch input");
        instance.preferenceNotices_.record(Command::Small, PV_STORE_BUSY);
        t.companionMenu(Command::Another);
        SetWindowTextW(card.edit(), L"星&月");
        t.key(VK_RETURN);
        b = core.identity();
        result.distinct = test::uuidV4(b.instance_id) && std::strcmp(a.instance_id, b.instance_id) &&
                          std::strcmp(b.instance_id, b.pack_id) && b.epoch && a.epoch != b.epoch;
        result.same = !std::strcmp(a.pack_id, b.pack_id);
        require(result.same && result.distinct && core.name() == L"星&月" &&
                card.view() == View::Hidden && !instance.feedback_ && !instance.prompt_.window() &&
                !instance.gesture_.held() && !instance.gesture_.waiting() && !core.support() &&
                !instance.preferenceNotices_.message(),
                "new identity or presentation");
        two = t.life();
        withB(t);
        t.companionMenu(Command::Identity, nullptr, true);
        t.click(Command::Close);
        t.command(Command::Rename);
        SetWindowTextW(card.edit(), secondName);
        t.send(panelMessage, id(Command::Save), static_cast<LPARAM>(a.epoch));
        require(card.view() == View::Rename && core.name() == L"星&月", "stale panel saved");
        t.click(Command::Save);
        require(core.name() == secondName, "second rename");
        t.command(Command::Examples);
        require(instance.prompt_.preview(), "current example missing");
        instance.promptAction(a.epoch, 0, PromptAction::Close);
        require(instance.prompt_.preview(), "old example closed new prompt");
        instance.promptAction(b.epoch, 0, PromptAction::Close);
        require(!instance.prompt_.window(), "current example callback");
        t.command(Command::Identity);
        t.send(trayMessage, 0, MAKELPARAM(NIN_SELECT, oldIcon));
        require(instance.trayId() != oldIcon && card.view() == View::Identity, "stale tray action");
        t.click(Command::Close);
        t.send(WM_TIMER, oldTimer);
        t.send(foregroundMessage, static_cast<WPARAM>(a.epoch));
        require(oldTimer != instance.timerId(tickTimer) && !instance.endMenu(a.epoch, instance.menuSerial_, id(Command::Pause)) &&
                !instance.endMenu(a.epoch, instance.menuSerial_, performanceBase) && !t.frame().paused &&
                core.namePet(a.epoch, true, L"旧昵称") == PV_STALE_EPOCH &&
                core.configureSpeech(a.epoch, PV_PRO_ON) == PV_STALE_EPOCH &&
                core.event(a.epoch, Command::Pause) == PV_STALE_EPOCH &&
                !core.perform(a.epoch, 0) && !core.reply(a.epoch, 0) &&
                core.select(a.epoch, a.instance_id) == PV_STALE_EPOCH &&
                core.another(a.epoch, L"旧领养") == PV_STALE_EPOCH &&
                core.name() == secondName && core.companions().size() == 2,
                "stale command reached second companion");
        instance.beginMenu();
        require(!instance.endMenu(a.epoch, instance.menuSerial_, id(Command::Pause)) && instance.inMenu_ &&
                !instance.endMenu(b.epoch, instance.menuSerial_, 0) && !instance.inMenu_, "stale menu replaced current one");
        t.command(Command::Open);
        const auto welcome = core.speech(PV_SPEECH_WELCOME);
        require(card.view() == View::Chat && card.text() == welcome.text &&
                card.bubble() == welcome.bubble && welcome.bubble == PV_BUBBLE_CLOUD &&
                assets.help == core.speech(PV_SPEECH_HELP).text &&
                assets.compact == core.speech(PV_SPEECH_COMPACT_HELP).text, "framework welcome and help");
        std::set<std::wstring> unique;
        for (unsigned group = 0; group < 3; ++group) {
            const auto code = static_cast<Command>(id(Command::Greet) + group);
            require(test::caption(GetDlgItem(card.window(), id(code))) ==
                    core.speech(PV_SPEECH_CHAT_LABEL, group).text, "framework choices");
            for (unsigned n = 0; n < 4; ++n) {
                t.click(code);
                require(card.textFits_ && !card.text().empty() && card.text() != welcome.text &&
                        card.text().find(secondName) == std::wstring::npos && unique.insert(card.text()).second,
                        "framework replies");
            }
        }
        result.speech = unique.size() == 12;
        t.key(VK_ESCAPE);
        withB(t);
        t.command(Command::Sit);
        t.waitFor(15);
        const auto pendingTimer = instance.timerId(clickTimer);
        const Point head{instance.origin_.x + instance.sprite_.width() / 2,
                         instance.origin_.y + instance.sprite_.height() / 4};
        t.pointer(WM_LBUTTONDOWN, head, 1);
        t.pointer(WM_LBUTTONUP, head, 10);
        const auto pending = instance.gesture_.ticket();
        require(pending && instance.gesture_.waiting(), "missing pending touch before selection");
        t.companionMenu(Command::Identity, a.instance_id);
        t.send(WM_TIMER, pendingTimer);
        require(!instance.gesture_.waiting() && !instance.gesture_.ticket() && !instance.feedback_ &&
                pendingTimer != instance.timerId(clickTimer) && core.commit(pending) < 0,
                "pending touch crossed companion selection");
        withA(t, false);
        t.command(Command::Sit);
        t.waitFor(15);
        const auto returned = core.identity();
        require(returned.epoch != a.epoch && returned.epoch != b.epoch &&
                old.physical == t.frame().physical && old.stamp != t.frame().stamp &&
                !core.probe(old, {side / 2, side / 4}, side) && !core.intent(old, PV_INTENT_PAT) &&
                core.commit(ticket) < 0 && !instance.endMenu(a.epoch, instance.menuSerial_, id(Command::Resume)) &&
                core.name() == L"星&月", "old input or same-pixel frame reused");
        const auto live = core.probe(t.frame(), {side / 2, side / 4}, side);
        require(live && live != ticket, "current matching pixels did not accept input");
        core.cancel(live);
        result.stale = true;
        t.command(Command::Rename);
        SetWindowTextW(card.edit(), firstName.c_str());
        t.key(VK_RETURN);
        require(core.name() == firstName, "first rename");
        t.identityCard(returned, false);
        t.companionMenu(Command::Identity, b.instance_id);
        withB(t);
        require(core.name() == secondName, "second rename lost");
        t.identityCard(core.identity(), true);
        result.switched = true;
    }
    core.close();
    result.version = test::fileVersion(file);
    core.open(L":memory:", PV_OPEN_PREVIEW);
    {
        App preview(core, assets, true, true);
        preview.start();
        SelfTest t{preview, output, proof};
        t.command(Command::Speak);
        t.command(Command::Examples);
        const auto state = core.proactive();
        result.preview = preview.prompt_.preview() && !state.options && !state.saved_options &&
                         !state.token && !state.next_ms && !(state.flags & (PV_PRO_SAMPLE | PV_PRO_AVAILABLE)) &&
                         !preview.testSignals_.gates && !preview.testSignals_.reads && !preview.testSignals_.readers &&
                         !test::matches(a, core.identity()) && !test::matches(b, core.identity());
        require(result.preview, "preview sampled or saved settings");
    }
    constexpr auto later = 35 * 60 * 1000;
    core.open(file);
    {
        App instance(core, assets, true);
        instance.start();
        SelfTest t{instance, output, proof};
        withB(t);
        result.reopened = core.name() == secondName && core.companions().size() == 2;
        instance.testCalendar_.unixMs += later;
        t.companionMenu(Command::Identity, a.instance_id);
        withA(t, true);
        require(core.name() == firstName, "first persisted name");
    }
    core.open(file);
    {
        App instance(core, assets, true);
        instance.testCalendar_.unixMs += later;
        instance.start();
        SelfTest t{instance, output, proof};
        withA(t, true);
        result.isolated = core.name() == firstName && core.companions().size() == 2;
    }
    core.close();
    return result;
}
