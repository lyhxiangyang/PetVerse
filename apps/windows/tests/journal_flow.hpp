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
};
