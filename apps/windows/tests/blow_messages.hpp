// Message-level negative cases. Only the hidden test panel receives these.
void BlowTest::controls(bool capture) {
    auto& p = panel();
    openPanel();
    if (capture) panelImage(L"idle", true);
    const auto start = p.stamp();
    p.key(p.blow_, WM_KEYDOWN, VK_SPACE, 0, true, false);
    key(VK_SPACE, WM_KEYDOWN, LPARAM{1} << 30);
    key(VK_SPACE, WM_SYSKEYDOWN);
    key(VK_SPACE, WM_CHAR);
    releaseBlow();
    require(start.matches(p.stamp()), "pre-held or modified space");
    beginBlow();
    const auto first = p.stamp();
    tick(987);
    if (capture) panelImage(L"blowing");
    key(VK_SPACE, WM_KEYDOWN, LPARAM{1} << 30);
    key(VK_SPACE, WM_CHAR);
    key(VK_TAB);
    p.key(p.blow_, WM_KEYDOWN, VK_TAB, 0, false, true);
    beginBlow();
    fixed();
    send(p.blow_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(13,15));
    send(p.blow_, WM_LBUTTONUP, 0, MAKELPARAM(13,15));
    require(first.matches(p.stamp()) && p.press_.source == BlowSource::Space && p.focus_ == p.blow_ &&
            bubbleState().phase == PV_BUBBLE_BLOWING && first.round == 1, "overlapping input or held Tab");
    releaseBlow();
    const auto wait = p.stamp();
    key(VK_SPACE, WM_CHAR);
    releaseBlow();
    send(p.window_, WM_COMMAND, MAKEWPARAM(401, BN_CLICKED), reinterpret_cast<LPARAM>(p.blow_));
    require(wait.matches(p.stamp()) && bubbleState().phase == PV_BUBBLE_WAIT_WIND &&
            test::caption(p.status_) == L"滚一下，或点送风", "release repeated or wrong wind status");
    if (capture) panelImage(L"wind");
    key(VK_TAB);
    require(p.focus_ == p.wind_, "Tab skipped send wind");
    key(VK_TAB);
    require(p.focus_ == p.close_, "Tab skipped close");
    p.key(p.close_, WM_KEYDOWN, VK_TAB, 0, false, true);
    require(p.focus_ == p.wind_, "reverse Tab missed wind");
    key(VK_SPACE);
    key(VK_SPACE, WM_CHAR);
    releaseBlow();
    require(bubbleState().phase == PV_BUBBLE_LIFTING && p.focus_ == p.blow_ &&
            test::caption(p.status_) == L"接住啦", "keyboard wind or new focus");
    if (capture) panelImage(L"lift");
    tick(test::endings[rain ? 1 : 0][0].duration);
    key(VK_RETURN);
    key(VK_RETURN, WM_KEYDOWN, LPARAM{1} << 30);
    key(VK_RETURN, WM_CHAR);
    key(VK_RETURN, WM_KEYUP);
    require(bubbleState().round == 2 && bubbleState().size_permille == 600 &&
            !app.blowInput(wait, PV_BUBBLE_WIND) && !app.blowInput(wait, PV_BUBBLE_RESET) &&
            !app.blowInput(first, PV_BUBBLE_RELEASE), "fixed, stale reset or stale wind");
    app.testTime_ += 2400;
    wind();
    require(bubbleState().phase == PV_BUBBLE_POPPING && test::caption(p.status_) == L"噗，泡泡破了",
            "expired button became wind");
    if (capture) panelImage(L"pop");
    key(VK_ESCAPE);
    require(!bubbleState().token && !p.focus_, "Esc left panel");
    openPanel();
    const auto pointerDown = [&] { send(p.blow_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(24,20)); };
    pointerDown();
    send(p.blow_, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(0xfffe,14));
    require(!p.inside_ && p.press_.pointer() && bubbleState().phase == PV_BUBBLE_BLOWING, "premature reset");
    send(p.blow_, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(24,20));
    send(p.blow_, WM_LBUTTONUP, 0, MAKELPARAM(24,20));
    require(bubbleState().round == 1 && bubbleState().size_permille == 250 &&
            bubbleState().phase == PV_BUBBLE_WAIT_WIND, "drag return started a new blow");
    send(p.wind_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(17,15));
    send(p.wind_, WM_LBUTTONUP, 0, MAKELPARAM(17,15));
    require(bubbleState().phase == PV_BUBBLE_LIFTING, "pointer wind");
    tick(test::endings[rain ? 1 : 0][0].duration);
    pointerDown();
    send(p.blow_, WM_LBUTTONUP, 0, MAKELPARAM(0xfffe,16));
    require(bubbleState().round == 2 && bubbleState().phase == PV_BUBBLE_IDLE &&
            !bubbleState().size_permille && delay() == 12000, "outside release sent bubble");
    pointerDown();
    send(p.blow_, WM_CAPTURECHANGED);
    send(p.blow_, WM_LBUTTONUP, 0, MAKELPARAM(20,16));
    require(bubbleState().phase == PV_BUBBLE_IDLE && !p.press_.active(), "capture loss sent bubble");
    pointerDown();
    tick(5000);
    send(p.blow_, WM_LBUTTONUP, 0, MAKELPARAM(24,20));
    require(bubbleState().phase == PV_BUBBLE_IDLE && !p.press_.active(), "late pointer up");
    key(VK_TAB);
    require(p.focus_ == p.close_, "Tab visited disabled wind");
    key(VK_RETURN);
    require(!bubbleState().token, "keyboard close");
}

void BlowTest::wheels() {
    auto& p = panel();
    const auto wheel = [&](int delta, Time sent, int offset = 80, UINT message = WM_MOUSEWHEEL) {
        const auto at = p.layout_.origin;
        app.testBlowMessage_ = sent;
        send(p.focus_, message, MAKEWPARAM(0, static_cast<WORD>(delta)), MAKELPARAM(at.x + offset, at.y + 65));
        app.testBlowMessage_.reset();
    };
    openPanel();
    fixed(); // no raw activating event
    const auto first = p.stamp();
    wheel(120, app.now());
    tick(32);
    wheel(120, app.now() - 33);
    wheel(120, app.now() + 1);
    tick(349);
    wheel(120, app.now());
    tick(349);
    wheel(120, app.now());
    require(first.matches(p.stamp()), "future, same-tick, stale or trailing wheel");
    tick(350);
    wheel(-240, app.now());
    require(bubbleState().phase == PV_BUBBLE_LIFTING, "quiet period did not end");
    dismissPanel();
    openPanel();
    beginBlow();
    wheel(15, app.now());
    tick(60);
    releaseBlow();
    tick(80);
    for (int delta : {15, 0, 121, -119, 120}) wheel(delta, app.now());
    require(bubbleState().phase == PV_BUBBLE_WAIT_WIND, "wheel inertia escaped");
    tick(2320);
    require(bubbleState().phase == PV_BUBBLE_POPPING, "inertia prevented pop");
    wheel(15, app.now());
    tick(test::endings[rain ? 1 : 0][1].duration - 50);
    wheel(30, app.now());
    tick(50);
    fixed();
    tick(32);
    wheel(120, app.now());
    require(bubbleState().phase == PV_BUBBLE_WAIT_WIND, "new round inherited wheel");
    wind();
    dismissPanel();
    app.testTime_ = 0xfffffff0ULL;
    // Find cools the autonomous scene before testing queue-clock wrap.
    app.lastTick_ = app.testTime_;
    command(Command::Find);
    openPanel();
    fixed();
    tick(32);
    wheel(120, app.now(), -1);
    wheel(120, app.now(), 80, WM_MOUSEHWHEEL);
    require(bubbleState().phase == PV_BUBBLE_WAIT_WIND && !app.blowInput(first, PV_BUBBLE_WIND),
            "horizontal, off-panel or old token wheel");
    wheel(120, app.now());
    require(bubbleState().phase == PV_BUBBLE_LIFTING, "wrapped wheel rejected");
    dismissPanel();
    openPanel();
    fixed();
    tick(32);
    wheel(-120, app.now());
    require(bubbleState().phase == PV_BUBBLE_LIFTING, "first new step rejected");
    dismissPanel();
}

void BlowTest::contact(bool loseFirst, bool drag, bool twice) {
    command(Command::Find);
    openPanel();
    auto& p = panel();
    fixed();
    wind();
    const int n = app.sprite_.width();
    const Point point{n / 2, n * 3 / 5};
    require(hasInk(app.sprite_.pixels(), n, point.x, point.y), "bubble press on clear pixel");
    const auto shown = frame();
    pointer(WM_LBUTTONDOWN, 0, 0);
    require(bubbleState().phase == PV_BUBBLE_LIFTING && !app.gesture_.held() &&
            SendMessageW(app.pet_, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE, "transparent pet click");
    if (loseFirst) {
        const auto settled = app.lastTick_;
        send(p.focus_, WM_KILLFOCUS, reinterpret_cast<WPARAM>(app.pet_));
        send(app.pet_, WM_ACTIVATEAPP, FALSE);
        app.testTime_ += 32;
        require(app.timer_.due(app.now()), "missing focus-dismiss repaint");
        app.serviceTimer();
        pointer(WM_MOUSEMOVE, point.x, point.y);
        require(app.dismissedBlow_ && app.lastTick_ == settled && !bubbleState().token,
                "focus dispatch consumed a positive tick before probe");
    }
    require(frame().stamp == shown.stamp && frame().physical == shown.physical, "replaced closing pose");
    pointer(WM_LBUTTONDOWN, point.x, point.y);
    const auto ticket = app.gesture_.ticket();
    require(ticket && app.gesture_.held() && !bubbleState().token, "lost pet press on bubble dismissal");
    if (drag) {
        app.testTime_ += 100;
        pointer(WM_MOUSEMOVE, point.x + 40, point.y);
        require(app.gesture_.dragging(), "bubble swallowed drag");
        cancelDrag();
        return;
    }
    pointer(WM_LBUTTONUP, point.x, point.y);
    if (twice) {
        app.testTime_ += 35;
        pointer(WM_LBUTTONDOWN, point.x, point.y);
        pointer(WM_LBUTTONUP, point.x, point.y);
        require(app.panel_.view() == View::Chat, "bubble swallowed double-click");
        command(Command::Close);
    } else {
        app.testTime_ += 501;
        require(app.resolveClick() && app.core_.commit(ticket) == PV_PACK_REJECTED, "lost or replayed click");
    }
}

void BlowTest::lifecycle() {
    auto& p = panel();
    for (UINT msg : {WM_IME_STARTCOMPOSITION, WM_IME_COMPOSITION, WM_IME_KEYDOWN, WM_INPUTLANGCHANGE,
                     WM_KEYDOWN, WM_CANCELMODE, WM_KILLFOCUS,
                     WM_ACTIVATE, WM_ACTIVATEAPP, WM_SHOWWINDOW, WM_CLOSE, WM_DPICHANGED}) {
        openPanel();
        beginBlow();
        const bool child = msg == WM_IME_STARTCOMPOSITION || msg == WM_IME_COMPOSITION ||
                           msg == WM_IME_KEYDOWN || msg == WM_KEYDOWN ||
                           msg == WM_CANCELMODE || msg == WM_KILLFOCUS;
        send(child ? p.blow_ : p.window_, msg, msg == WM_KEYDOWN ? VK_PROCESSKEY : 0,
             msg == WM_IME_COMPOSITION ? GCS_COMPSTR : 0);
        require(!bubbleState().token && !p.press_.active() && !p.focus_, "interruption retained blow");
    }
    openPanel();
    beginBlow();
    send(p.close_, BM_CLICK);
    require(!bubbleState().token && !p.press_.active(), "assistive close during hold");
    openPanel();
    beginBlow();
    send(app.pet_, WM_RBUTTONDOWN, MK_RBUTTON);
    require(!bubbleState().token, "right-click retained bubble");
    openPanel();
    send(app.pet_, WM_DISPLAYCHANGE);
    require(!bubbleState().token, "display change retained bubble");
    for (const auto source : {&Visibility::asleep, &Visibility::locked, &Visibility::displayOff}) {
        command(Command::Find);
        openPanel();
        beginBlow();
        app.setSource(source, true);
        require(!bubbleState().token && !delay(), "hidden panel or timer");
        app.testTime_ += 60000;
        app.setSource(source, false);
        require(!bubbleState().token && !p.press_.active(), "restored cancelled panel");
    }
    command(Command::Find);
    openPanel();
    app.testForeground_ = {app.screen_.bounds, true, false, false, true};
    app.refreshVisibility();
    require(app.visibility_.fullscreen && !p.window() && !delay(), "fullscreen retained panel");
    app.testForeground_ = {{}, false, false, false, true};
    app.refreshVisibility();
    for (bool first : {false,true}) {
        contact(first, false, false);
        contact(first, false, true);
        contact(first, true, false);
    }
    command(Command::Find);
    openPanel();
    fixed();
    wind();
    send(p.window_, WM_ACTIVATE, WA_INACTIVE);
    tick(32);
    require(!app.dismissedBlow_ && !bubbleState().token && frame().event != PV_EVT_BUBBLE_LIFT,
            "dismissed pose stuck without a press");
    command(Command::Find);
    const auto y = 425 - static_cast<int>(frame().size);
    list = test::platform();
    begin(380, y);
    move(380, y, 80, true);
    tick(350);
    require(support() == test::ledgeId, "bubble support setup");
    openPanel();
    beginBlow();
    list = {};
    app.testTime_ += 180;
    releaseBlow();
    require(!support() && !bubbleState().token && frame().has(PV_FLAG_AIRBORNE), "lost support released bubble");
    command(Command::Find);
    openPanel();
    command(Command::Pause);
    require(!bubbleState().token, "pause retained bubble");
    command(Command::Resume);
    command(Command::Find);
    openPanel();
    beginBlow();
    app.quit();
    require(app.exitSaved_ && !p.window() && !p.press_.active(), "exit retained bubble");
}

void BlowTest::scales() {
    for (const unsigned dpi : {96u,144u,192u}) for (const int width : {248, 800}) {
        const Scale scale{dpi};
        app.screen_ = {nullptr, {0,0,scale.pixels(width),scale.pixels(480)}, scale,
                       {0,0,scale.pixels(width),scale.pixels(500)}};
        app.core_.bounds(app.screen_);
        command(Command::Find);
        openPanel();
        require(panel().layout_.width == (width == 248 ? 248 : 304) && panel().scale_.dpi == dpi,
                "bubble compact or scaled layout");
        panelImage(std::wstring(width == 248 ? L"compact-" : L"normal-") + std::to_wstring(dpi), true);
        if (dpi == 96 && width == 248) {
            panel().contrast_ = true;
            panelImage(L"contrast");
        }
        dismissPanel();
    }
}
