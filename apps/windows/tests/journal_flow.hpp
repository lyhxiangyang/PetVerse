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
    void absent(std::initializer_list<Command> codes) const {
        for (auto code : codes)
            require(!GetDlgItem(app.panel_.window(), id(code)), "collapsed journal still owns a control");
    }
    void checkLabel(int code, const wchar_t* expected) const {
        const auto label = GetDlgItem(app.panel_.window(), code);
        require(label && test::caption(label) == expected && !(GetWindowLongPtrW(label, GWL_STYLE) & WS_TABSTOP),
                "missing or inaccessible journal explanation");
        const auto dc = app.panel_.background_.dc();
        const auto previous = SelectObject(dc, app.panel_.editFont_);
        SIZE size{};
        RECT box{};
        const bool measured = GetTextExtentPoint32W(dc, expected, lstrlenW(expected), &size) &&
                              GetClientRect(label, &box);
        SelectObject(dc, previous);
        require(measured && size.cx <= box.right && size.cy <= box.bottom, "journal explanation clipped");
    }
    void page(JournalPage expected) const {
        const auto panel = app.panel_.window();
        const auto focus = app.panel_.focus_;
        require(app.panel_.journalPage_ == expected && focus && IsChild(panel, focus) &&
                IsWindowEnabled(focus) && !GetFocus(), "detached journal focus");
        for (int retired = 80; retired <= 83; ++retired)
            require(!GetDlgItem(panel, retired) && !journalCommand(static_cast<Command>(retired)) &&
                    !managementCommand(static_cast<unsigned>(retired), false), "retired behaviour shortcut");
        if (expected == JournalPage::Collection) {
            absent({Command::Remember, Command::CollectionPage});
            require(!GetDlgItem(panel, 174) && !GetDlgItem(panel, 175), "consent copy on collection");
            require(child(Command::MemoryPage) && child(Command::Explore), "collection actions");
        } else {
            absent({Command::MemoryPage, Command::Explore});
            require(child(Command::CollectionPage) && child(Command::Remember), "memory navigation");
            checkLabel(174, L"本机记录互动次数、偏好更正和纪念进度。");
            checkLabel(175, L"不开启也能陪伴。停用会清除记忆，保留收藏。");
        }
        if (expected != JournalPage::Memory) {
            absent({Command::Share,Command::Automatic,Command::Calm,Command::Playful,Command::Forget});
            require(!GetDlgItem(panel, 176), "collapsed observation still readable");
        }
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
        page(JournalPage::Collection);
    }
    void trip(bool save) {
        app.command(app.epoch_, Command::Find);
        open();
        require(app.desk_.state().options == PV_DESK_DEFAULT && IsWindowEnabled(child(Command::Explore)),
                "opening collection changed defaults");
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
        constexpr int shelves[]{170,177,178};
        const std::array<unsigned,3> count{s.stars,s.leaves,s.letters};
        for (unsigned n = 1; n <= 3; ++n) {
            const auto name = app.core_.deskText(app.epoch_, 0, PV_DESK_ITEM_NAME, n);
            const auto collection = test::caption(GetDlgItem(app.panel_.window(), shelves[n-1]));
            require(!name.empty() && collection == name + L" × " + std::to_wstring(count[n-1]),
                    "missing collection caption");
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
        key(Command::MemoryPage, VK_RETURN);
        page(JournalPage::Consent);
        if (save) saveWindow(app.panel_.window(), folder / (stem + "-consent.png"),
                             folder / (stem + "-consent-dark.png"));
        const auto checked = [&](Command code) {
            return SendMessageW(child(code), BM_GETCHECK, 0, 0) == BST_CHECKED;
        };
        require(!checked(Command::Remember), "journal consent default");
        key(Command::Remember, VK_TAB);
        require(app.panel_.focus_ == child(Command::CollectionPage), "tab reached a hidden consent control");
        key(Command::CollectionPage, VK_SPACE);
        page(JournalPage::Collection);
        require(app.panel_.focus_ == child(Command::MemoryPage), "collection return focus");
        key(Command::MemoryPage, VK_SPACE);
        app.journalAction(Command::Share);
        app.journalAction(Command::Playful);
        unchanged(ordinary,0,0);
        key(Command::Remember, VK_SPACE);
        page(JournalPage::Memory);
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
        // A committed single click releases its feedback and obtains a
        // new usable sample without sending TALK or requiring another tap.
        for (int n = 0; n < 30; ++n) {
            input.tick(100);
            SendMessageW(app.pet_, WM_TIMER, app.timerId(effectTimer), 0);
            app.check();
            if (!app.feedback_ && app.desk_.sampled() && (app.desk_.state().flags & PV_DESK_SAFE)) break;
        }
        require(!app.feedback_ && app.desk_.sampled() && !app.desk_.expired(app.awake()) &&
                (app.desk_.state().flags & PV_DESK_SAFE) && !app.gesture_.waiting() &&
                !app.panel_.window() && !app.deskPrompt_.window(), "single click did not resume safe sampling");
        unchanged(remember,1,0);
        open();
        key(Command::MemoryPage, VK_RETURN);
        page(JournalPage::Memory);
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
        key(Command::MemoryPage, VK_RETURN);
        key(Command::Forget, VK_RETURN);
        key(Command::Dismiss, VK_ESCAPE);
        unchanged(both,1,PV_DESK_PLAY);
        open();
        key(Command::MemoryPage, VK_RETURN);
        key(Command::Share, VK_SPACE);
        key(Command::Forget, VK_SPACE);
        require(test::caption(child(Command::Automatic)) == L"确认清除" &&
                test::caption(child(Command::Forget)) == L"取消", "unconfirmed forgetting");
        checkLabel(172, L"清除互动次数、偏好更正和纪念进度，保留开关与收藏。");
        key(Command::Automatic, VK_SPACE);
        unchanged(remember,0,0);
        key(Command::Share, VK_RETURN);
        key(Command::Calm, VK_RETURN);
        const auto old = child(Command::Share);
        key(Command::Remember, VK_SPACE);
        unchanged(ordinary,0,0);
        page(JournalPage::Consent);
        require(!checked(Command::Remember) && app.panel_.focus_ == child(Command::Remember),
                "revocation did not collapse memory");
        SendMessageW(app.panel_.window(), WM_COMMAND, MAKEWPARAM(id(Command::Share), BN_CLICKED),
                     reinterpret_cast<LPARAM>(old));
        unchanged(ordinary,0,0);
        key(Command::CollectionPage, VK_RETURN);
        page(JournalPage::Collection);
        unchanged(ordinary,0,0);
        SendMessageW(app.pet_, WM_POWERBROADCAST, PBT_APMSUSPEND, 0);
        require(!app.panel_.window() && !app.desk_.sampled(), "journal survived suspend");
        SendMessageW(app.pet_, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
        app.check();
        unchanged(ordinary,0,0);
        require(!app.panel_.window() && !app.prompt_.window() && !GetFocus() && !app.testSignals_.reads,
                "journal resumed without invitation");
    }
};
