// Enter is a single action. It must never acquire the long-press lock or
// turn the next legitimate wheel into inertial scroll while waiting for up.
void BlowTest::enterOnce() {
    auto& p = panel();
    enum class Route { Wheel, Tab, Pointer, PointerLate, Assist, AssistLast, Enter };
    for (auto route : {Route::Wheel, Route::Tab, Route::Pointer, Route::PointerLate,
                       Route::Assist, Route::AssistLast, Route::Enter}) {
        openPanel();
        key(VK_RETURN);
        const auto first = p.stamp();
        const auto state = bubbleState();
        require(state.phase == PV_BUBBLE_WAIT_WIND && state.round == 1 && state.size_permille == 600 &&
                p.focus_ == p.blow_ && !p.press_.active(), "Enter FIXED blocked wind until key-up");
        key(VK_RETURN, WM_KEYDOWN, LPARAM{1} << 30);
        key(VK_RETURN, WM_CHAR);
        require(first.matches(p.stamp()), "Enter repeat changed FIXED");
        tick(route == Route::AssistLast ? 2399u : 32u);
        switch (route) {
        case Route::Wheel: {
            const auto at = p.layout_.origin;
            app.testBlowMessage_ = app.now();
            send(p.focus_, WM_MOUSEWHEEL, MAKEWPARAM(0,120), MAKELPARAM(at.x+80,at.y+70));
            app.testBlowMessage_.reset();
            break;
        }
        case Route::Tab:
        case Route::Enter:
            key(VK_TAB);
            require(p.focus_ == p.wind_, "Tab before Enter up did not focus wind");
            key(VK_RETURN, WM_KEYDOWN, LPARAM{1} << 30);
            key(VK_RETURN, WM_CHAR);
            require(first.matches(p.stamp()), "Enter repeated across focus");
            if (route == Route::Tab) {
                key(VK_SPACE);
                key(VK_SPACE, WM_KEYUP);
            } else {
                key(VK_RETURN, WM_KEYUP);
                require(first.matches(p.stamp()), "Enter up on wind triggered WIND");
                key(VK_RETURN);
            }
            break;
        case Route::Pointer:
        case Route::PointerLate:
            send(p.wind_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(20,20));
            require(p.press_.pointer(), "prior Enter blocked pointer");
            if (route == Route::PointerLate) key(VK_RETURN, WM_KEYUP);
            require(p.press_.pointer() && first.matches(p.stamp()), "Enter up stole pointer capture");
            send(p.wind_, WM_LBUTTONUP, 0, MAKELPARAM(20,20));
            break;
        case Route::Assist:
        case Route::AssistLast:
            // Drop key-up through the last legal instant of this round.
            wind();
            break;
        }
        require(bubbleState().phase == PV_BUBBLE_LIFTING && bubbleState().round == 1 &&
                !p.press_.active() && p.focus_ == p.blow_, "Enter before wind, missed or duplicated");
        tick(test::endings[rain ? 1 : 0][0].duration);
        key(VK_RETURN, WM_KEYDOWN, LPARAM{1} << 30);
        key(VK_RETURN, WM_CHAR);
        require(bubbleState().phase == PV_BUBBLE_READY && bubbleState().round == 1,
                "held Enter repeated after ending");
        beginBlow();
        key(VK_RETURN);
        key(VK_TAB);
        fixed();
        key(VK_RETURN, WM_KEYUP);
        require(p.press_.source == BlowSource::Space && bubbleState().phase == PV_BUBBLE_BLOWING &&
                bubbleState().round == 2, "late Enter up released a new hold");
        releaseBlow();
        require(bubbleState().phase == PV_BUBBLE_WAIT_WIND, "Space lost its release");
        dismissPanel();
    }
    openPanel();
    send(p.blow_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(20,20));
    const auto held = p.stamp();
    key(VK_RETURN);
    key(VK_RETURN, WM_KEYUP);
    key(VK_TAB);
    fixed();
    require(p.press_.pointer() && p.focus_ == p.blow_ && held.matches(p.stamp()) &&
            bubbleState().phase == PV_BUBBLE_BLOWING, "Enter took over a pointer hold");
    send(p.blow_, WM_LBUTTONUP, 0, MAKELPARAM(20,20));
    require(bubbleState().phase == PV_BUBBLE_WAIT_WIND, "pointer lost its release");
    dismissPanel();
}
