// Included by self_test.cpp. Both context menus use beginMenu/menu/endMenu.
// A right press first interrupts hover. The tray enters the shared path directly.
Epoch SelfTest::openContact(Command expected, bool rightPress) {
    if (rightPress) send(WM_RBUTTONDOWN, MK_RBUTTON);
    app.beginMenu();
    std::unique_ptr<std::remove_pointer_t<HMENU>, decltype(&DestroyMenu)> menu(app.menu(), DestroyMenu);
    const bool accepting = expected == Command::Accept;
    const auto other = accepting ? Command::Pat : Command::Accept;
    const auto text = app.core_.speech(accepting ? PV_SPEECH_ACCEPT_LABEL : PV_SPEECH_PAT_LABEL).text;
    wchar_t label[96]{};
    require(GetMenuStringW(menu.get(), id(expected), label, 96, MF_BYCOMMAND) > 0 &&
            label == text + L"(&P)" && GetMenuState(menu.get(), id(other), MF_BYCOMMAND) == UINT(-1) &&
            !(GetMenuState(menu.get(), id(expected), MF_BYCOMMAND) & (MF_DISABLED | MF_GRAYED)) &&
            GetMenuState(menu.get(), id(Command::Sit), MF_BYCOMMAND) != UINT(-1) &&
            !delay() && app.menuEpoch_ == app.epoch_, "wrong contact menu item");
    return app.menuEpoch_;
}

void SelfTest::menuTouches() {
    area(test::work);
    const auto finish = [&](Epoch origin, Command choice, bool accepted) {
        const auto before = life();
        require(app.endMenu(origin, app.menuSerial_, id(choice)) == accepted && !app.inMenu_ &&
                !app.menuTouch_.intent && !app.feedback_ && !app.gesture_.ticket(),
                "contact menu dispatch or cleanup");
        observe();
        const auto after = life();
        if (accepted && choice == Command::Accept) {
            require(frame().event == PV_EVT_INVITE_HIT && after.play_habit == before.play_habit + 1 &&
                    after.mood == before.mood + 5 && after.reward_left_ms == 5000, "menu high-five");
        } else {
            require(frame().has(PV_FLAG_PAT) == accepted && frame().event != PV_EVT_INVITE_HIT &&
                    after.mood == before.mood && after.play_habit == before.play_habit &&
                    after.calm_habit == before.calm_habit && after.reward_left_ms == before.reward_left_ms,
                    "stale or ordinary menu touch changed rewards");
        }
    };
    // A long menu wait alone consumes no invitation time, in either direction.
    for (const auto code : {Command::Accept, Command::Pat}) {
        perform(test::shows[0]);
        tick(code == Command::Accept ? 417 : 320);
        const auto epoch = openContact(code, code == Command::Accept);
        const auto offered = frame();
        tick(5000);
        app.serviceTimer();
        require(frame().stamp == offered.stamp && frame().tile == offered.tile &&
                frame().flags == offered.flags && !delay(), "menu advanced the invitation");
        finish(epoch, code, true);
        tick(5000);
    }

    // A work-area change withdraws a raised paw in this same session.
    perform(test::shows[0]);
    tick(417);
    const auto originalEpoch = openContact(Command::Accept, false);
    const auto raised = frame();
    app.screen_.work.right -= 24;
    send(WM_DISPLAYCHANGE);
    require(frame().stamp != raised.stamp && frame().has(PV_FLAG_CAN_PAT), "display did not withdraw offer");
    finish(originalEpoch, Command::Accept, false);

    // Model an independent change, not a timer tick. Natural boundaries can
    // alter CAN_ACCEPT while the input stamp remains unchanged.
    perform(test::shows[0]);
    tick(320);
    for (const auto code : {Command::Pat, Command::Accept}) {
        const auto epoch = openContact(code, false);
        const auto before = frame();
        app.core_.step(code == Command::Pat ? 97 : 3000);
        app.step();
        require(before.stamp == frame().stamp &&
                frame().has(code == Command::Pat ? PV_FLAG_CAN_ACCEPT : PV_FLAG_CAN_PAT),
                "missing same-stamp invitation boundary");
        finish(epoch, code, false);
    }

    // The same visible tile can have a new binding. Rejection must leave
    // chat open. A fresh item commits before chat dismissal changes the stamp.
    command(Command::Open);
    waitFor(15);
    const auto pat = openContact(Command::Pat, true);
    const auto seated = frame();
    app.screen_.work = test::work;
    send(WM_DISPLAYCHANGE);
    require(frame().physical == seated.physical && frame().stamp != seated.stamp &&
            frame().has(PV_FLAG_CAN_PAT), "missing same-pose stamp change");
    finish(pat, Command::Pat, false);
    require(app.panel_.view() == View::Chat && !app.dispatch(pat, id(Command::Pat)),
            "stale menu dismissed chat or replayed");
    finish(openContact(Command::Pat, false), Command::Pat, true);
    require(!app.panel_.window(), "valid chat pat did not dismiss");

    WindowSnapshot list;
    app.testWindows_ = &list;
    list.add(test::ledgeId, test::ledge, test::work, test::scale);
    command(Command::Find);
    drop(test::dropX, -448);
    tick(350);
    require(support() == test::ledgeId, "menu test ledge");
    const auto moving = openContact(Command::Pat, false);
    const auto x = frame().x;
    list = {};
    list.add(test::ledgeId, {-1170, -585, -135, -117}, test::work, test::scale);
    finish(moving, Command::Pat, true);
    require(support() == test::ledgeId && frame().x == x + 80, "passive translation rejected");
    perform(test::shows[0]);
    tick(417);
    const auto lost = openContact(Command::Accept, true);
    list = {};
    list.add(test::ledgeId + 1, {-1170, -585, -135, -117}, test::work, test::scale);
    finish(lost, Command::Accept, false);
    require(!support() && frame().has(PV_FLAG_AIRBORNE), "menu retained a replaced support");
    app.testWindows_ = nullptr;
    command(Command::Find);
}

void SelfTest::saveNotices(const fs::path& file) {
    const auto notice = [&] {
        std::unique_ptr<std::remove_pointer_t<HMENU>, decltype(&DestroyMenu)> root(app.menu(), DestroyMenu);
        for (int i = 0; i < GetMenuItemCount(root.get()); ++i) {
            wchar_t label[96]{};
            const auto pos = static_cast<UINT>(i);
            GetMenuStringW(root.get(), pos, label, 96, MF_BYPOSITION);
            if (std::wstring(label).find(L"偏好未保存") == std::wstring::npos) continue;
            require(GetMenuState(root.get(), pos, MF_BYPOSITION) & (MF_DISABLED | MF_GRAYED),
                    "selectable preference warning");
            return std::wstring(label);
        }
        return std::wstring();
    };
    auto& card = app.panel_;
    auto& core = app.core_;
    const auto name = core.name();
    const auto checkName = [&](const wchar_t* message) {
        require(card.view() == View::Rename && card.hasError() && card.nickname() == L"改名草稿" &&
                test::caption(card.window()).find(message) != std::wstring::npos && core.name() == name,
                "rename warning, draft or stored name");
    };
    require(notice().empty() && !frame().paused && frame().size == 96 && !frame().reduced,
            "initial preference state");
    command(Command::Rename);
    SetWindowTextW(card.edit(), L"改名草稿");
    // Exercise the actual controls even on hosts without winsqlite3. The
    // independent native_store and stream tests require real write locks.
    card.invalid(PV_STORE_BUSY);
    checkName(L"档案正忙，未保存，请稍后重试");
    SetWindowTextW(card.edit(), name.c_str());
    require(!card.hasError() && test::caption(card.window()) == L"修改昵称", "stale nickname warning");
    click(Command::Save);
    require(!card.window() && !card.hasError(), "retry retained nickname warning");
    app.preferenceNotices_.record(Command::Large, PV_STORE_BUSY);
    command(Command::Pause);
    require(frame().paused && notice() == L"档案正忙，偏好未保存，请稍后重试",
            "unrelated preference hid busy warning");
    command(Command::Large);
    require(frame().size == 104 && notice().empty(), "preference retry retained warning");
    command(Command::Small);
    command(Command::Resume);

    if (test::FixtureDatabase writer; writer.available()) {
        writer.open(file);
        writer.run("BEGIN IMMEDIATE;");
        command(Command::Rename);
        SetWindowTextW(card.edit(), L"改名草稿");
        click(Command::Save);
        checkName(L"档案正忙，未保存，请稍后重试");
        key(VK_ESCAPE);
        command(Command::Reduce);
        require(!frame().reduced && notice() == L"档案正忙，偏好未保存，请稍后重试",
                "real writer busy warning");
        writer.run("ROLLBACK;");
        writer.close();
        command(Command::Reduce);
        require(frame().reduced && notice().empty(), "real writer retry");
        command(Command::Normal);
    }

    // Advance only the persisted binding. The first session still has its
    // original epoch, so the storage error has to reach the actual UI.
    const auto folder = executableDir();
    Core other(folder / L"pet_core.dll");
    other.configure(folder / L"starmoon" / L"manifest.json");
    other.open(file);
    require(other.sync(app.calendar(), 0) && other.identity().epoch == app.epoch_ &&
            other.another(app.epoch_, L"另一位") == PV_PACK_OK, "second session selection");
    command(Command::Rename);
    SetWindowTextW(card.edit(), L"改名草稿");
    click(Command::Save);
    checkName(L"档案已更改，未保存，请重启应用");
    key(VK_ESCAPE);
    app.beginMenu();
    require(app.endMenu(app.menuEpoch_, app.menuSerial_, id(Command::Pause)), "stale preference dispatch");
    observe();
    require(!frame().paused && notice() == L"档案已更改，偏好未保存，请重启应用" &&
            other.name() == L"另一位" && !other.step().paused, "stale preference or cross-profile write");
}
