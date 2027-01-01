// The same settings route and native controls as the product. Every source
// of input and timing is synthetic, and no HWND is shown or activated.
struct JournalTest {
    App& app;
    PlayTest& input;
    PromptTest& examples;
    fs::path folder;
    std::string stem;

    HWND child(Command code) const {
        auto window = GetDlgItem(app.panel_.window(), id(code));
        require(window && !test::caption(window).empty() &&
                (GetWindowLongPtrW(window, GWL_STYLE) & WS_TABSTOP), "journal accessible child");
        return window;
    }
    void key(Command code, UINT key) {
        MSG message{};
        message.hwnd = child(code);
        message.message = WM_KEYDOWN;
        message.wParam = key;
        require(app.panel_.translate(message), "journal keyboard event");
        app.check();
    }
    void open() {
        examples.menu(Command::Examples);
        examples.checkControls();
        examples.key(PromptAction::Journal, VK_RETURN);
        require(app.panel_.view() == View::Journal && !app.prompt_.window() && !app.deskPrompt_.window() &&
                !app.desk_.sampled() && !IsWindowVisible(app.panel_.window()) && !GetFocus(),
                "wrong settings handoff");
        const auto close = child(Command::Dismiss);
        const auto first = app.panel_.focus_;
        require(first && test::caption(close) == L"关闭", "unreachable journal close");
        // The title bar is owner-drawn on a fixed light surface. Measure
        // the close stroke inside its real target, not a system screenshot.
        RECT bounds{};
        require(GetClientRect(close, &bounds) && bounds.right >= 28 && bounds.bottom >= 28,
                "journal close too small");
        Surface button(bounds.right, bounds.bottom);
        app.panel_.button(close, button.dc(), 0);
        GdiFlush();
        int dark = 0, light = 0;
        for (int i = 0; i < button.width() * button.height(); ++i) {
            const auto& p = button.pixels()[i];
            dark += std::max({p.r,p.g,p.b}) < 112;
            light += std::min({p.r,p.g,p.b}) > 212;
        }
        require(dark > 20 && light > 200, "journal close not legible");
        key(Command::Dismiss, VK_TAB);
        require(app.panel_.focus_ == first, "journal tab order");
        for (auto code : {Command::Nearby, Command::Daily, Command::Environment, Command::Trips})
            require(SendMessageW(child(code), BM_GETCHECK, 0, 0) == BST_CHECKED, "missing journal default");
    }
    void trip(bool save) {
        app.command(app.epoch_, Command::Find);
        open();
        const auto old = child(Command::Explore);
        key(Command::Trips, VK_SPACE);
        require(!IsWindowEnabled(old) && !(app.desk_.state().options & PV_DESK_TRIPS), "explore enabled after opt-out");
        SendMessageW(old, BM_CLICK, 0, 0);
        require(app.panel_.window() && !(app.desk_.state().flags & PV_DESK_PENDING), "disabled explore");
        key(Command::Trips, VK_RETURN);
        key(Command::Explore, VK_RETURN);
        require(!app.panel_.window() && app.desk_.sampled() &&
                (app.desk_.state().flags & PV_DESK_PENDING), "native exploration");
        for (int i = 0; i < 90; ++i) {
            app.testCalendar_.unixMs += 200;
            input.tick(200);
        }
        app.readDesktop();
        const auto s = app.desk_.state();
        require(!(s.flags & PV_DESK_PENDING) && s.stars + s.leaves + s.letters == 1, "native collection");
        open();
        const auto collection = test::caption(GetDlgItem(app.panel_.window(), 170));
        const std::array<unsigned,3> count{s.stars,s.leaves,s.letters};
        for (unsigned n = 1; n <= 3; ++n) {
            const auto name = app.core_.deskText(app.epoch_, 0, PV_DESK_ITEM_NAME, n);
            require(!name.empty() && collection.find(name + L" × " + std::to_wstring(count[n-1])) !=
                    std::wstring::npos, "missing collection caption");
        }
        if (save) saveWindow(app.panel_.window(), folder / (stem + "-collection.png"),
                             folder / (stem + "-collection-dark.png"));
        key(Command::Dismiss, VK_ESCAPE);
        require(!app.panel_.window() && !GetFocus(), "journal Esc");
    }

    void memory(bool save) {
        const auto snapshot = [&] {
            app.readDesktop();
            const auto& s = app.desk_.state();
            return std::array<unsigned,7>{s.options, s.calm, s.play, s.correction, s.stars, s.leaves, s.letters};
        };
        const auto before = snapshot();
        const auto unchanged = [&](unsigned mask, unsigned calm, unsigned correction) {
            const auto state = snapshot();
            require(state == std::array<unsigned,7>{mask,calm,0,correction,before[4],before[5],before[6]},
                    "journal consent or collection changed");
        };
        constexpr auto ordinary = PV_DESK_DEFAULT;
        constexpr auto remember = ordinary | PV_DESK_MEMORY;
        constexpr auto both = remember | PV_DESK_SHARE;
        open();
        const auto checked = [&](Command code) {
            return SendMessageW(child(code), BM_GETCHECK, 0, 0) == BST_CHECKED;
        };
        require(!checked(Command::Remember) && !checked(Command::Share) && !IsWindowEnabled(child(Command::Share)) &&
                !IsWindowEnabled(child(Command::Playful)) &&
                test::caption(GetDlgItem(app.panel_.window(), 175)) == L"停用记忆会清除记录和更正，保留收藏。",
                "journal consent wording or defaults");
        SendMessageW(child(Command::Share), BM_CLICK, 0, 0);
        unchanged(ordinary,0,0);
        key(Command::Remember, VK_SPACE);
        require(checked(Command::Remember) && !checked(Command::Share) && IsWindowEnabled(child(Command::Share)),
                "shared without display permission");
        unchanged(remember,0,0);
        key(Command::Dismiss, VK_ESCAPE);
        unchanged(remember,0,0);
        app.command(app.epoch_, Command::Find);
        const auto at = input.grip();
        input.pointer(WM_LBUTTONDOWN, at.x, at.y);
        input.pointer(WM_LBUTTONUP, at.x, at.y);
        app.testTime_ += app.doubleClickMs() + 1;
        SendMessageW(app.pet_, WM_TIMER, app.timerId(clickTimer), 0);
        app.check();
        unchanged(remember,1,0);
        open();
        key(Command::Share, VK_RETURN);
        key(Command::Playful, VK_SPACE);
        unchanged(both,1,PV_DESK_PLAY);
        require(checked(Command::Share) && test::caption(GetDlgItem(app.panel_.window(), 176)).find(L"更正 玩耍")
                != std::wstring::npos, "incomplete preference caption");
        if (save) saveWindow(app.panel_.window(), folder / (stem + "-memory.png"),
                             folder / (stem + "-memory-dark.png"));
        SendMessageW(child(Command::Dismiss), BM_CLICK, 0, 0);
        app.check();
        require(!app.panel_.window(), "close left journal open");
        unchanged(both,1,PV_DESK_PLAY);
        open();
        key(Command::Forget, VK_RETURN);
        key(Command::Dismiss, VK_ESCAPE);
        unchanged(both,1,PV_DESK_PLAY);
        open();
        key(Command::Share, VK_SPACE);
        key(Command::Forget, VK_SPACE);
        require(test::caption(child(Command::Automatic)) == L"确认清除" &&
                test::caption(child(Command::Forget)) == L"取消", "unconfirmed forgetting");
        key(Command::Automatic, VK_SPACE);
        unchanged(remember,0,0);
        key(Command::Share, VK_RETURN);
        key(Command::Calm, VK_RETURN);
        key(Command::Remember, VK_SPACE);
        unchanged(ordinary,0,0);
        require(!checked(Command::Share) && !IsWindowEnabled(child(Command::Share)) &&
                !checked(Command::Remember), "revocation did not update journal");
        SendMessageW(app.pet_, WM_POWERBROADCAST, PBT_APMSUSPEND, 0);
        require(!app.panel_.window() && !app.desk_.sampled(), "journal survived suspend");
        SendMessageW(app.pet_, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
        app.check();
        unchanged(ordinary,0,0);
        require(!app.panel_.window() && !app.prompt_.window() && !GetFocus() && !app.testSignals_.reads,
                "journal resumed without invitation");
    }
};
