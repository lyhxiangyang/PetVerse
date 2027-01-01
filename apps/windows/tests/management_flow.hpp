// Hidden Win32 replay. Only the shell's blocking return is supplied by
// KeyboardTest. All menus, panels, button notifications and routes are live.
struct ManagementTest {
    fs::path root, extra;
    std::ofstream trace;
    std::vector<std::string> items, packs;
    unsigned menuSamples = 0, helpSamples = 0;
    unsigned resumed = 0, trayFinds = 0, previews = 0, protectedMenus = 0, rejected = 0;
    unsigned focused = 0, activated = 0, cancelled = 0, stale = 0, boundaries = 0;
    unsigned manualZero = 0, limited = 0, noAdoption = 0, bank = 0;

    explicit ManagementTest(const fs::path& output)
        : root(output / L"management"), extra(output / L"management-extra") {
        require(fs::create_directory(root) && fs::create_directory(extra), "management output reused");
        trace.open(extra / L"replay.txt");
        require(trace.good(), "management trace");
        trace << std::unitbuf << std::boolalpha;
    }
    static void key(App& app, WPARAM code, bool reverse = false) {
        MSG msg{};
        msg.hwnd = app.panel_.focus_;
        msg.message = WM_KEYDOWN;
        msg.wParam = code;
        require(msg.hwnd && app.panel_.translate(msg, reverse), "unhandled focused panel key");
        app.check();
    }
    static HWND button(HWND parent, Command code, const wchar_t* name) {
        const auto child = GetDlgItem(parent, id(code));
        wchar_t cls[32]{};
        require(child && GetClassNameW(child, cls, 32) && !_wcsicmp(cls, L"BUTTON") &&
                IsWindowEnabled(child) && test::caption(child) == name &&
                (GetWindowLongPtrW(child, GWL_STYLE) & (WS_VISIBLE | WS_TABSTOP)) == (WS_VISIBLE | WS_TABSTOP),
                "control class, name or keyboard reachability");
        return child;
    }
    void art(App& app, const std::string& name, bool primary) {
        auto& panel = app.panel_;
        const auto win = panel.window();
        const auto title = test::caption(win);
        const auto keyboard = button(win, Command::Keyboard, keyboardName);
        const auto close = button(win, Command::Close, L"合上图鉴");
        const auto dismiss = button(win, Command::Dismiss, L"关闭");
        trace << name << " accessible title " << utf8(title) << '\n';
        require(panel.view() == View::Help && !IsWindowVisible(win) &&
                title.find(L"键盘操作…用键盘聊天、触碰或玩耍。键盘不能指定触摸部位。") != std::wstring::npos &&
                (title.find(L"它举手时，键盘操作里可能出现『回应击掌』。") != std::wstring::npos) ==
                    app.hasInvite() &&
                title.find(panel.guide()) != std::wstring::npos &&
                title.find(L"右键菜单") == std::wstring::npos, "missing guide or obsolete instruction");
        if (primary) {
            require(app.hasInvite() && app.assets_.tips.enabled == 7 && title.find(app.assets_.tips.text()) < title.find(keyboardName) &&
                    title.find(L"不用回应，它也会自己玩完。") < title.find(keyboardName) &&
                    title.find(L"等它举起手，再单击回应。") != std::wstring::npos &&
                    title.find(L"窗沿也能接住它。") != std::wstring::npos &&
                    title.find(L"包内表演") == std::wstring::npos, "formal help capability mismatch");
        }
        for (const auto dpi : {96u, 144u, 120u, 192u, 0u}) {
            if (!primary && dpi && dpi != 96 && dpi != 144) continue;
            const auto work = dpi ? Area{0,0,1400,1100} : Area{0,0,380,400};
            panel.position({nullptr, work, {dpi ? dpi : 192u}}, {}, 0);
            const auto scale = panel.scale_;
            const auto main = primary && (dpi == 96 || dpi == 144);
            const auto path = (main ? root : extra) /
                (name + "-" + (dpi ? std::to_string(dpi * 100 / 96) : "narrow") + ".png");
            RECT r{};
            require(GetWindowRect(win, &r) && r.left >= 0 && r.top >= 0 && r.right <= work.right &&
                    r.bottom <= work.bottom && r.right - r.left == scale.pixels(524) &&
                    r.bottom - r.top == scale.pixels(426) && (!dpi || scale.dpi == dpi), "book clipping");
            trace << path.filename().string() << " WM_PRINTCLIENT + children + HWND region "
                  << r.right - r.left << 'x' << r.bottom - r.top << " dpi=" << scale.dpi
                  << " font=" << utf8(panel.typeface_) << " reader=" << !!panel.reading_;
            test::Dialogue::controls(win);
            RECT bookmark{scale.pixels(404), scale.pixels(3), scale.pixels(434), scale.pixels(77)};
            for (const auto child : {close, keyboard, dismiss}) {
                RECT box{}, overlap{};
                require(GetWindowRect(child, &box), "help button box");
                MapWindowPoints(nullptr, win, reinterpret_cast<POINT*>(&box), 2);
                require(!IntersectRect(&overlap, &bookmark, &box), "control over bookmark");
                trace << ' ' << utf8(test::caption(child)) << "=(" << box.left << ',' << box.top
                      << ',' << box.right << ',' << box.bottom << ')';
            }
            trace << '\n';
            savePanel(panel, path);
            require(!dpi || (panel.textFits_ && !panel.reading_), "first page overflow");
        }
        panel.position(app.screen_, app.origin_, app.sprite_.width());
        require(!panel.reading_ && panel.focus_ == close, "default help focus");
    }
    void manage(App& app, unsigned choice, bool tray) {
        const auto samples = app.testPlaySamples_;
        KeyboardTest::manage(app, choice, tray);
        menuSamples += app.testPlaySamples_ - samples;
        require(!menuSamples && !app.jumpOffer_.token && !app.keys_.window, "management sampled play");
    }
    void guides(const fs::path& profiles) {
        for (const auto& pack : bundledPacks) {
            Companion pet(executableDir() / pack.folder, pack.id);
            const bool rain = &pack == &bundledPacks[1];
            packs.push_back(utf8(pack.folder));
            test::fixedProfile(pet.core, profiles / (packs.back() + "-guide.sqlite3"), rain ? 7 : 4);
            App app(pet.core, pet.assets, true);
            app.testCalendar_ = {1704099600000LL, 0};
            app.start();
            const auto reads = app.testReads_;
            manage(app, id(Command::Help), rain);
            const auto samples = app.testPlaySamples_;
            art(app, rain ? "qingya" : "star", true);
            key(app, VK_ESCAPE);
            helpSamples += app.testPlaySamples_ - samples;
            trace << "read-only menu=" << menuSamples << " help=" << helpSamples
                  << " tables=" << app.testReads_ - reads << " OPEN=" << app.testOpens_ << '\n';
            require(!app.panel_.window() && !app.inMenu_ && !app.keys_.window && !helpSamples &&
                    app.testReads_ == reads && !app.testOpens_, "reading help made an offer");
        }
    }

    // Read actual native fields separately: GetMenuState's submenu count is
    // not part of the flags. Do not normalize punctuation or localized text.
    struct Entry {
        MENUITEMINFOW info{};
        std::wstring title;
        bool separator() const { return (info.fType & MFT_SEPARATOR) != 0; }
        bool disabled() const { return (info.fState & MFS_DISABLED) != 0; }
    };
    Entry read(HMENU list, int index) {
        Entry entry;
        auto& i = entry.info;
        wchar_t label[256]{};
        i.cbSize = sizeof(i);
        i.fMask = MIIM_STRING | MIIM_ID | MIIM_STATE | MIIM_FTYPE | MIIM_SUBMENU;
        i.dwTypeData = label;
        i.cch = static_cast<UINT>(std::size(label));
        require(GetMenuItemInfoW(list, static_cast<UINT>(index), TRUE, &i) && !(i.fState & MFS_DEFAULT),
                "missing menu item or implicit default");
        entry.title = label;
        i.dwTypeData = nullptr;
        trace << " [" << index << "] " << utf8(entry.title) << " id=" << (i.hSubMenu ? 0 : i.wID)
              << " sub=" << !!i.hSubMenu << " flags=" << i.fState << " separator=" << entry.separator() << '\n';
        return entry;
    }
    void settings(App& app, HMENU list) {
        const bool notice = app.preferenceNotices_.message() != nullptr;
        const bool example = !app.preview_ || app.assets_.previewExamples;
        require(list && GetMenuItemCount(list) == 4 + static_cast<int>(example) + static_cast<int>(notice),
                "wrong settings nesting");
        const Command options[]{Command::Small, Command::Large, Command::Dismiss,
                                app.frame_.reduced ? Command::Normal : Command::Reduce};
        for (int j = 0; j < 4; ++j) {
            const auto row = read(list, j);
            require(!row.info.hSubMenu && (j == 2 ? row.separator() :
                    !row.disabled() && row.info.wID == static_cast<UINT>(id(options[j]))),
                    "wrong management setting");
        }
        if (notice) {
            const auto note = read(list, GetMenuItemCount(list) - 1);
            require(note.disabled() && !note.info.wID && note.title == app.preferenceNotices_.message(),
                    "save error escaped settings or became an action");
        }
        if (!example) return;
        const auto branch = read(list, 4);
        const auto sub = branch.info.hSubMenu;
        require(sub && !branch.disabled() && branch.title == L"主动交流(&D)", "missing speech menu");
        std::vector<unsigned> codes;
        for (int j = 0; j < GetMenuItemCount(sub); ++j) {
            const auto row = read(sub, j);
            require(!row.info.hSubMenu, "unexpected nested speech action");
            if (row.separator()) continue;
            if (!row.info.wID) { require(row.disabled(), "selectable notice"); continue; }
            codes.push_back(row.info.wID);
            if (row.info.wID == static_cast<UINT>(id(Command::Examples))) {
                require(row.disabled() == app.visibility_.hidden(), "hidden example allowed or visible disabled");
            }
        }
        const std::vector<unsigned> allowed = app.preview_ ?
            std::vector<unsigned>{id(Command::Examples)} :
            std::vector<unsigned>{id(Command::Speak), id(Command::IdleTime), id(Command::Goodnight),
                                  id(Command::Mute), id(Command::Examples)};
        require(codes == allowed, "speech permissions or extra action");
    }
    void snapshot(App& app, bool tray) {
        manage(app, 0, tray);
        const auto menu = app.testLastMenu_.get();
        const auto preview = app.preview_, hidden = app.visibility_.hidden();
        trace << "menu source=" << (tray ? "tray" : "body") << " preview=" << preview << " hidden=" << hidden
              << " paused=" << !!app.frame_.paused << " generation=" << app.menuSerial_ << '\n';
        require(menu && IsMenu(menu) && GetMenuItemCount(menu) == (preview ? 7 : 8) &&
                GetMenuDefaultItem(menu, FALSE, GMDI_USEDISABLED) == static_cast<UINT>(-1),
                "menu count or default item");
        const wchar_t* labels[]{L"查看身份卡…", L"改名…", L"设置", app.frame_.paused ? L"恢复自主活动" : L"暂停自主活动",
                                L"手势帮助", L"找回桌宠", L"", preview ? L"结束预览" : L"退出 PetVerse"};
        const Command actions[]{Command::Identity, Command::Rename, Command::Dismiss,
                                app.frame_.paused ? Command::Resume : Command::Pause,
                                Command::Help, Command::Find, Command::Dismiss, Command::Exit};
        std::vector<std::string> titles;
        std::set<wchar_t> mnemonics;
        for (int j = preview ? 1 : 0; j < 8; ++j) {
            const auto e = read(menu, j - static_cast<int>(preview));
            require(e.separator() == (j == 6), "management separator misplaced");
            if (e.separator()) continue;
            const auto n = e.title.size();
            require(n > 4 && e.title.substr(n - 4, 2) == L"(&" && e.title.back() == L')' &&
                    mnemonics.insert(e.title[n - 2]).second, "duplicate or malformed accelerator");
            const auto name = e.title.substr(0, n - 4);
            require(name == labels[j] && e.disabled() == (hidden && (j == 0 || j == 1 || j == 4)),
                    "wrong management title or disabled state");
            if (j == 2) settings(app, e.info.hSubMenu);
            else require(!e.info.hSubMenu && e.info.wID == static_cast<UINT>(id(actions[j])),
                         "wrong action or unexpected submenu");
            titles.push_back(utf8(name));
        }
        if (!preview && !hidden && !app.frame_.paused) {
            if (items.empty()) items = titles;
            require(items == titles, "tray, body or pack menu drift");
        }
    }
    void visibility(App& app, PlayTest& d) {
        const auto p = d.grip();
        const auto point = MAKELPARAM(app.origin_.x + p.x, app.origin_.y + p.y);
        app.testForeground_ = {app.screen_.bounds, true, false, false, true};
        if (app.preview_) SendMessageW(app.pet_, shellMessage, ABN_FULLSCREENAPP, TRUE);
        app.refreshVisibility();
        snapshot(app, true);
        require(app.visibility_.hidden() && SendMessageW(app.pet_, WM_NCHITTEST, 0, point) == HTTRANSPARENT,
                "hidden pet hit");
        const auto version = app.menuSerial_;
        SendMessageW(app.pet_, WM_RBUTTONDOWN, MK_RBUTTON, 0);
        SendMessageW(app.pet_, WM_CONTEXTMENU, 0, 0);
        require(!app.contextPress_ && version == app.menuSerial_, "hidden body menu");
        for (const auto cmd : {Command::Identity, Command::Rename, Command::Help, Command::Examples, Command::Find}) {
            manage(app, id(cmd), true);
            require(!app.panel_.window() && !app.prompt_.window() && app.visibility_.hidden(),
                    "hidden selection opened a panel or bypassed protection");
        }
        SendMessageW(app.pet_, WM_POWERBROADCAST, PBT_APMSUSPEND, 0);
        const auto sleeping = app.menuSerial_;
        SendMessageW(app.pet_, trayMessage, 0, MAKELPARAM(WM_CONTEXTMENU, app.trayId()));
        require(!app.menu() && sleeping == app.menuSerial_, "sleep opened menu");
        SendMessageW(app.pet_, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
        app.testForeground_ = {{}, false, false, false, true};
        if (app.preview_) SendMessageW(app.pet_, shellMessage, ABN_FULLSCREENAPP, FALSE);
        app.refreshVisibility();
        app.check();
        require(!app.visibility_.hidden(), "failed to resume");
        ++protectedMenus;
    }
    void menuCases(App& app, PlayTest& d) {
        manage(app, id(Command::Find), true);
        snapshot(app, true);
        snapshot(app, false);
        manage(app, id(Command::Pause), false);
        require(app.frame_.paused, "pause not routed");
        snapshot(app, true);
        manage(app, id(Command::Resume), true);
        require(!app.frame_.paused, "resume not routed");
        ++resumed;
        if (!app.preview_) {
            app.preferenceNotices_.record(Command::Large, PV_STORE_BUSY);
            snapshot(app, false);
            app.preferenceNotices_.record(Command::Large, PV_PACK_OK);
        }
        visibility(app, d);
        for (const auto source : {NIN_SELECT, NIN_KEYSELECT}) {
            manage(app, id(Command::Help), false);
            require(app.panel_.view() == View::Help, "find source");
            const auto serial = app.menuSerial_;
            SendMessageW(app.pet_, trayMessage, 0, MAKELPARAM(source, app.trayId() + 1));
            require(app.panel_.view() == View::Help, "stale tray id");
            SendMessageW(app.pet_, trayMessage, 0, MAKELPARAM(source, app.trayId()));
            require(!app.panel_.window() && app.menuSerial_ == serial && !app.keys_.window &&
                    app.frame_.event == PV_EVT_POSE_BASE && !app.gesture_.ticket(), "tray find changed semantics");
            ++trayFinds;
        }
        const auto count = app.testPlaySamples_;
        const unsigned retired[]{id(Command::Open), id(Command::Pat), id(Command::Accept),
            id(Command::Sit), id(Command::Stand), id(Command::Walk), id(Command::Run), id(Command::Keyboard),
            id(Command::Blow), id(Command::Echo), id(Command::JumpLeft), id(Command::JumpRight),
            id(Command::Save), id(Command::Another), performanceBase, performanceBase + 1, companionBase};
        for (const auto choice : retired) {
            manage(app, choice, (choice & 1) != 0);
            require(!app.keys_.window && !app.prompt_.window() && !app.panel_.window() && !app.blow_.window() &&
                    !app.drum_.window() && app.frame_.event == PV_EVT_POSE_BASE && !app.gesture_.ticket() &&
                    !app.testOpens_ && app.testPlaySamples_ == count, "retired management action");
            ++rejected;
        }
        app.beginMenu();
        const auto serial = app.menuSerial_;
        require(!app.endMenu(app.epoch_, serial - 1, id(Command::Help)) &&
                !app.endKeyboard(app.epoch_, serial, id(Command::Open)), "cross-kind tracking");
        SendMessageW(app.pet_, WM_ACTIVATEAPP, FALSE, 100);
        require(!app.endMenu(app.epoch_, serial, id(Command::Help)) && !app.panel_.window() && !app.inMenu_,
                "deactivated menu fired");
        trace << "PASS pause resume hidden sleep find stale-id old-actions=" << std::size(retired) << '\n';
    }

    static void clear(const App& app) {
        app.check();
        require(!app.inMenu_ && !app.keys_.window && !app.menuHandoff_ && !app.jumpOffer_.token &&
                !app.panel_.window() && !app.menuTouch_.intent && !app.gesture_.ticket(),
                "incomplete keyboard cancellation");
    }
    static LRESULT CALLBACK leaveDuringClose(HWND window, UINT msg, WPARAM wp, LPARAM lp,
                                             UINT_PTR tag, DWORD_PTR ref) {
        if (msg == WM_DESTROY) {
            auto& app = *reinterpret_cast<App*>(ref);
            SendMessageW(app.pet_, WM_ACTIVATEAPP, FALSE, 100);
        }
        if (msg == WM_NCDESTROY) RemoveWindowSubclass(window, leaveDuringClose, tag);
        return DefSubclassProc(window, msg, wp, lp);
    }
    void keyboard(App& app, LedgeTest& d) {
        for (auto code : {VK_RETURN, VK_SPACE}) {
            manage(app, id(Command::Help), code == VK_RETURN);
            const auto generation = app.menuSerial_;
            auto& panel = app.panel_;
            const auto help = panel.window();
            const auto entry = button(help, Command::Keyboard, keyboardName);
            const auto close = button(help, Command::Close, L"合上图鉴");
            require(panel.focus_ == close, "initial focus");
            key(app, VK_TAB);
            require(panel.focus_ == entry, "Tab skipped keyboard action");
            key(app, VK_TAB, true);
            require(panel.focus_ == close, "Shift+Tab skipped close");
            key(app, VK_TAB);
            SendMessageW(app.pet_, panelMessage, id(Command::Keyboard), panel.generation_);
            SendMessageW(help, WM_COMMAND, MAKEWPARAM(id(Command::Keyboard), BN_CLICKED),
                         reinterpret_cast<LPARAM>(close));
            require(panel.window() == help && !app.keys_.window, "forged panel command");
            key(app, code);
            const auto win = app.keys_.window;
            const auto first = button(win, Command::Open, L"本地互动");
            const auto pat = button(win, Command::Pat, L"摸一摸");
            require(!IsWindow(help) && !panel.window() && panel.view() == View::Hidden &&
                    app.keys_.serial == generation + 1 && app.keys_.focus == first && app.keyboardLive() &&
                    app.inMenu_ && !app.roamReady_ && !app.keys_.manual, "help-to-keyboard focus transfer");
            require(button(win, Command::Blow, L"吹泡泡…") && button(win, Command::Echo, L"学节奏…") &&
                    test::caption(GetDlgItem(win, performanceBase)) == L"击掌" &&
                    !IsWindowEnabled(GetDlgItem(win, id(Command::JumpLeft))) &&
                    !IsWindowEnabled(GetDlgItem(win, id(Command::JumpRight))), "wrong keyboard scope");
            for (const auto old : {Command::Walk, Command::Run, Command::Sit, Command::Stand, Command::Rename,
                                   Command::Identity, Command::Help, Command::Accept})
                require(!GetDlgItem(win, id(old)), "retired or management action on keyboard list");
            SendMessageW(first, WM_KEYDOWN, VK_DOWN, 0);
            require(app.keys_.focus == pat, "Down did not move focus");
            SendMessageW(win, WM_COMMAND, MAKEWPARAM(id(Command::Pat), BN_CLICKED), reinterpret_cast<LPARAM>(close));
            SendMessageW(app.pet_, panelMessage, id(Command::Help), panel.generation_);
            require(app.keyboardLive() && app.keys_.focus == pat, "old help event leaked");
            ++focused;
            if (code == VK_RETURN) {
                SendMessageW(pat, WM_KEYDOWN, VK_RETURN, 0);
                clear(app);
                require(app.frame_.has(PV_FLAG_PAT), "Return did not execute focused pat");
                manage(app, id(Command::Find), false);
            } else {
                SendMessageW(pat, WM_KEYDOWN, VK_UP, 0);
                require(app.keys_.focus == first, "Up did not return focus");
                SendMessageW(first, WM_KEYDOWN, VK_SPACE, 0);
                app.check();
                require(!app.keys_.window && !app.inMenu_ && app.panel_.view() == View::Chat,
                        "chat opened before end of keyboard session");
                SendMessageW(app.panel_.window(), WM_CLOSE, 0, 0);
                clear(app);
            }
            ++activated;
        }
        trace << "PASS Close Tab Keyboard Shift-Tab Close Tab Enter/Space Down Up Enter/Space\n";
        for (const bool external : {false, true}) {
            manage(app, id(Command::Help), true);
            const auto serial = app.menuSerial_;
            if (external)
                require(SetWindowSubclass(app.panel_.window(), leaveDuringClose, 2,
                        reinterpret_cast<DWORD_PTR>(&app)), "loss-of-activation test hook");
            else app.testCaptured_ = true;
            key(app, VK_TAB);
            key(app, VK_RETURN);
            app.testCaptured_ = false;
            clear(app);
            require(app.menuSerial_ == serial && !app.testOpens_, "lost foreground or capture waited for eligibility");
        }
        const auto original = KeyboardTest::open(app);
        const auto oldSerial = app.keys_.serial;
        SendMessageW(app.keys_.focus, WM_KEYDOWN, VK_ESCAPE, 0);
        clear(app);
        const auto current = KeyboardTest::open(app);
        const auto serial = app.keys_.serial;
        require(!IsWindow(original) && serial != oldSerial &&
                !app.endMenu(app.epoch_, serial, id(Command::Help)) &&
                !app.endKeyboard(app.epoch_ + 1, serial, id(Command::Open)) &&
                !app.endKeyboard(app.epoch_, oldSerial, id(Command::Pat)) &&
                !app.endKeyboard(app.epoch_, oldSerial, 0) && app.keys_.window == current, "stale callback");
        app.testTime_ += 11999;
        SendMessageW(current, WM_TIMER, oldSerial, 0);
        SendMessageW(current, WM_TIMER, serial, 0);
        require(app.keyboardLive() && app.keys_.window == current && app.testTime_ > 0xffffffffULL,
                "11999 ms keyboard lease or tick wrap");
        SendMessageW(app.keys_.focus, WM_KEYDOWN, VK_RETURN, 0);
        require(app.panel_.view() == View::Chat && !app.inMenu_, "11999 ms selection refused");
        SendMessageW(app.panel_.window(), WM_CLOSE, 0, 0);
        for (const int route : {0, 1, 2}) {
            const auto win = KeyboardTest::open(app);
            const auto generation = app.keys_.serial;
            app.testTime_ += 12000;
            SendMessageW(win, WM_TIMER, serial, 0);
            require(app.inMenu_ && app.keys_.window == win && !app.keyboardLive(), "stale timer cancelled new list");
            if (route == 0) SendMessageW(win, WM_TIMER, generation, 0);
            if (route == 1) SendMessageW(app.keys_.focus, WM_KEYDOWN, VK_RETURN, 0);
            if (route == 2) app.serviceTimer();
            clear(app);
            require(!app.endKeyboard(app.epoch_, generation, id(Command::Open)), "expired action accepted");
        }
        ++stale;
        trace << "PASS 11999 accepted, 12000 rejected by timer, key and service; late generation isolated\n";
        for (const UINT event : {WM_ACTIVATEAPP, WM_KILLFOCUS, WM_CAPTURECHANGED, WM_CANCELMODE,
                                 WM_DISPLAYCHANGE, WM_DPICHANGED, WM_CONTEXTMENU, WM_POWERBROADCAST,
                                 WM_CLOSE, WM_LBUTTONDOWN}) {
            const auto win = KeyboardTest::open(app);
            const auto target = event == WM_ACTIVATEAPP || event == WM_CLOSE ? win :
                                event == WM_KILLFOCUS || event == WM_CAPTURECHANGED ? app.keys_.focus : app.pet_;
            SendMessageW(target, event, event == WM_POWERBROADCAST ? PBT_APMSUSPEND : 0, 0);
            clear(app);
            if (event == WM_POWERBROADCAST)
                SendMessageW(app.pet_, WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC, 0);
            trace << "cancel message=" << event << " generation=" << app.menuSerial_ << '\n';
        }
        KeyboardTest::open(app);
        app.testForeground_ = {app.screen_.bounds, true, false, false, true};
        app.refreshVisibility();
        clear(app);
        require(app.visibility_.hidden(), "fullscreen kept keyboard");
        app.testForeground_ = {{}, false, false, false, true};
        app.refreshVisibility();
        for (const bool pending : {false, true}) {
            manage(app, id(Command::Help), true);
            key(app, VK_TAB);
            const auto press = d.grip();
            d.pointer(WM_LBUTTONDOWN, press.x, press.y);
            if (pending) d.pointer(WM_LBUTTONUP, press.x, press.y);
            require(pending ? app.gesture_.waiting() : app.gesture_.held(), "required busy press");
            const auto serialBefore = app.menuSerial_;
            if (app.panel_.window()) key(app, VK_RETURN);
            require(!app.inMenu_ && !app.keys_.window && app.menuSerial_ == serialBefore, "accepted busy handoff");
            SendMessageW(app.pet_, WM_CANCELMODE, 0, 0);
            if (app.panel_.window()) SendMessageW(app.panel_.window(), WM_CLOSE, 0, 0);
            clear(app);
        }
        ++cancelled;
    }

    void invitations(App& app, LedgeTest& d) {
        const auto start = d.rain ? 360u : 417u, end = d.rain ? 3360u : 3300u;
        for (auto at : {start - 1, start, end - 1, end}) {
            manage(app, id(Command::Find), true);
            KeyboardTest::open(app);
            KeyboardTest::perform(app, performanceBase);
            d.tick(at);
            const bool raised = at >= start && at < end;
            d.painted();
            require(app.frame_.has(PV_FLAG_CAN_ACCEPT) == raised, "authored invite boundary");
            trace << "body ms=" << at << " physical=" << app.frame_.physical << " raised=" << raised;
            const auto p = d.grip();
            const auto generation = app.menuSerial_;
            d.pointer(WM_LBUTTONDOWN, p.x, p.y);
            d.pointer(WM_LBUTTONUP, p.x, p.y);
            app.testTime_ += app.testLimits_.doubleMs + 1;
            SendMessageW(app.pet_, WM_TIMER, app.timerId(clickTimer), 0);
            app.check();
            trace << " result=" << app.frame_.event << " stamp=" << app.frame_.stamp << '\n';
            require((app.frame_.event == PV_EVT_INVITE_HIT) == raised && !app.gesture_.waiting() &&
                    !app.gesture_.ticket() && generation == app.menuSerial_ && !app.panel_.window(),
                    "body tap became wrong intent or opened a list");
            ++boundaries;
        }
        for (const bool expired : {false, true}) {
            manage(app, id(Command::Find), true);
            KeyboardTest::open(app);
            KeyboardTest::perform(app, performanceBase);
            d.tick(start);
            const auto window = KeyboardTest::open(app, false);
            const auto accept = button(window, Command::Accept, L"回应击掌");
            require(!GetDlgItem(window, id(Command::Pat)), "pat and high-five simultaneously");
            if (expired) {
                app.core_.step(end - start);
                app.step();
                require(!app.frame_.has(PV_FLAG_CAN_ACCEPT), "missing expired frame");
            }
            SendMessageW(accept, BM_CLICK, 0, 0);
            clear(app);
            require((app.frame_.event == PV_EVT_INVITE_HIT) != expired && !app.frame_.has(PV_FLAG_PAT),
                    "keyboard acceptance missed or fell through to pat");
            ++boundaries;
        }
    }
    void onBank(App& app, LedgeTest& d) {
        manage(app, id(Command::Find), true);
        test::atBank(d, false);
        test::ledgeWait(d, 800);
        const auto before = d.reads(), opens = app.testOpens_, samples = app.testPlaySamples_;
        app.windows_.invalidate();
        app.step();
        const auto baseline = d.reads() - before;
        const auto start = d.reads();
        snapshot(app, false);
        const auto plain = d.reads() - start;
        manage(app, id(Command::Help), true);
        const auto during = app.testPlaySamples_;
        key(app, VK_ESCAPE);
        const auto help = d.reads() - start - plain;
        helpSamples += app.testPlaySamples_ - during;
        trace << "bank support-only=" << baseline << " management=" << plain << " help=" << help
              << " OPEN=" << app.testOpens_ - opens << " play reads=" << app.testPlaySamples_ - samples << '\n';
        require(baseline == 1 && plain == baseline && help == baseline && d.support() == test::ledgeId &&
                !d.status().token && samples == app.testPlaySamples_ && app.testOpens_ == opens,
                "management skipped support check or acquired directions");
        const auto fresh = d.offer();
        require(fresh.token && fresh.directions == PV_LEDGE_DIR_RIGHT && app.testOpens_ == opens + 1 &&
                app.testPlaySamples_ == samples + 1, "keyboard did not survey bank after close");
        const auto generation = app.menuSerial_;
        SendMessageW(app.pet_, WM_ACTIVATEAPP, FALSE, 100);
        clear(app);
        require(!d.status().token && d.support() == test::ledgeId &&
                !app.endKeyboard(app.epoch_, generation, id(Command::JumpRight)), "cancelled jump replayed");
        const auto second = d.offer();
        const auto picks = app.testPicks_;
        require(second.token && second.token != fresh.token, "cancelled jump reused");
        SendMessageW(button(app.keys_.window, Command::JumpRight, L"向右跳"), BM_CLICK, 0, 0);
        app.check();
        trace << "explicit OPEN=" << app.testOpens_ - opens << " choose=" << app.testPicks_ - picks
              << " play reads=" << app.testPlaySamples_ - samples << " event=" << app.frame_.event << '\n';
        require(!app.inMenu_ && !app.keys_.window && app.testOpens_ == opens + 2 &&
                app.testPicks_ == picks + 1 && app.testPlaySamples_ == samples + 3 &&
                app.frame_.event == PV_EVT_CROSS_READY, "fresh keyboard direction not rechecked");
        SendMessageW(app.pet_, WM_KEYDOWN, VK_ESCAPE, 0);
        require(!d.status().token, "Esc retained preparation");
        ++bank;
    }
    void author(const fs::path& folder, const fs::path& saved, bool rain) {
        const auto original = AdoptionTest::bytes(saved);
        {
            auto pet = openPreview(folder);
            App app(pet->core, pet->assets, true, true);
            PlayTest d(app, extra, rain);
            app.start();
            menuCases(app, d);
            require(app.core_.transient() && app.core_.mode() == PV_OPEN_PREVIEW, "persistent preview");
            manage(app, id(Command::Rename), true);
            const auto window = app.panel_.window();
            require(app.panel_.view() == View::Rename && test::caption(window).find(previewRename) != std::wstring::npos &&
                    app.panel_.textFits_, "preview rename lacks temporary notice");
            savePanel(app.panel_, extra / (rain ? L"rain-rename.png" : L"star-rename.png"));
            require(SetWindowTextW(app.panel_.edit(), L"临时名字"), "preview rename field");
            key(app, VK_RETURN);
            require(!app.panel_.window() && app.core_.name() == L"临时名字", "preview rename refused");
            manage(app, id(Command::Help), true);
            const auto title = test::caption(app.panel_.window());
            require(title.find(L"可在设置中看主动交流示例。") != std::wstring::npos &&
                    title.find(L"可在键盘操作中查看包内表演。") != std::wstring::npos &&
                    title.find(L"向左跳") == std::wstring::npos, "preview clues");
            art(app, rain ? "qingya-preview" : "star-preview", false);
            key(app, VK_ESCAPE);
            const auto win = KeyboardTest::open(app);
            const auto list = KeyboardTest::items(app);
            require(app.keys_.first == 1 && list.size() == app.core_.info().menu_count &&
                    !GetDlgItem(win, id(Command::JumpLeft)) && !GetDlgItem(win, id(Command::JumpRight)),
                    "preview jump or manual indexing");
            for (unsigned i = 1; i < list.size(); ++i)
                require(list[i].title == app.core_.text(PV_TEXT_MENU_LABEL, i), "author name changed");
            KeyboardTest::perform(app, list.back().choice);
            require(app.frame_.event == PV_EVT_MANUAL && !app.testReads_, "preview manual read desktop");
        }
        require(original == AdoptionTest::bytes(saved), "preview changed real-mode synthetic store");
        ++previews;
    }
    void sparse(const fs::path& profiles, bool manual, bool legacy) {
        const auto base = executableDir() / bundledPacks[0].folder;
        const std::string name = manual ? "only-manual" : legacy ? "schema6" : "no-play";
        const auto folder = profiles / name;
        require(fs::create_directory(folder), "sparse fixture folder");
        for (const auto* file : {L"atlas.png", L"portrait.png"}) fs::copy_file(base / file, folder / file);
        auto src = AdoptionTest::bytes(base / L"manifest.json");
        src.resize(src.find("\"cellMap\""));
        src.replace(src.find(bundledPacks[0].id), 36, "6030aed3-ceea-404d-92da-93ac68652895");
        if (legacy) src.replace(src.find("7"), 1, "6");
        src += R"("actions":[{"id":"base","frames":[0],"fps":4,"loop":true})";
        if (manual) src += R"(,{"id":"w","frames":[1,2],"ms":[200,200]})";
        src += R"(],"events":{"pose.base":"base"})";
        if (manual) src += R"(,"manual":[{"name":"挥手","clip":"w"}])";
        src += '}';
        std::ofstream(folder / L"manifest.json", std::ios::binary) << src;
        auto pet = openPreview(folder);
        App app(pet->core, pet->assets, true, true);
        app.start();
        manage(app, id(Command::Find), true);
        manage(app, id(Command::Help), false);
        art(app, name, false);
        const auto title = test::caption(app.panel_.window());
        require(!app.hasInvite() && title.find(L"击掌") == std::wstring::npos &&
                (title.find(L"包内表演") != std::wstring::npos) == manual &&
                title.find(L"吹泡泡") == std::wstring::npos && !app.assets_.tips.enabled, "sparse help advertised game");
        key(app, VK_ESCAPE);
        const auto win = KeyboardTest::open(app);
        require(app.keys_.first == 0 && !GetDlgItem(win, performanceBase) &&
                !GetDlgItem(win, id(Command::Pat)) && !GetDlgItem(win, id(Command::Accept)) &&
                !GetDlgItem(win, id(Command::Echo)) && !GetDlgItem(win, id(Command::Blow)) &&
                !GetDlgItem(win, id(Command::JumpLeft)) && !GetDlgItem(win, id(Command::JumpRight)) &&
                !!app.keys_.manual == manual, "sparse keyboard advertised game");
        if (manual) {
            const auto rows = KeyboardTest::items(app);
            require(rows.size() == 1 && rows[0].choice == performanceBase && rows[0].title == L"挥手",
                    "manual-only index zero");
            KeyboardTest::perform(app, rows[0].choice);
            require(app.frame_.event == PV_EVT_MANUAL && app.frame_.clip == 1, "wrong zero-index performance");
            ++manualZero;
        } else {
            require(!app.endKeyboard(app.epoch_, app.menuSerial_, performanceBase), "fake invitation accepted");
        }
        clear(app);
        require(!app.testReads_ && !app.testOpens_, "preview desktop survey");
        trace << "PASS " << name << " manual=" << manual << " event=" << app.frame_.event << '\n';
        ++limited;
    }

    void matrix(const fs::path& profiles) {
        for (const auto& pack : bundledPacks) {
            const bool rain = &pack == &bundledPacks[1];
            const auto folder = executableDir() / pack.folder;
            const auto saved = profiles / (std::wstring(pack.folder) + L"-management.sqlite3");
            trace << "pack=" << utf8(pack.folder) << '\n';
            {
                Companion pet(folder, pack.id);
                test::fixedProfile(pet.core, saved, rain ? 7 : 4);
                App app(pet.core, pet.assets, true);
                LedgeTest d(app, extra, rain);
                app.testTime_ = 0xfffffff0ULL;
                app.testCalendar_ = {1704099600000LL, 0};
                app.start();
                menuCases(app, d);
                keyboard(app, d);
                invitations(app, d);
                onBank(app, d);
                manage(app, id(Command::Find), false);
                KeyboardTest::open(app);
                SendMessageW(app.pet_, WM_CLOSE, 0, 0);
                clear(app);
                require(app.exitSaved_, "exit leaked keyboard");
            }
            author(folder, saved, rain);
        }
        for (const bool legacy : {false,true}) sparse(profiles, false, legacy);
        sparse(profiles, true, false);
        Companion pet(executableDir() / bundledPacks[0].folder, bundledPacks[0].id);
        pet.core.open(L":memory:");
        App app(pet.core, pet.assets, true);
        app.start();
        SendMessageW(app.pet_, WM_CONTEXTMENU, 0, 0);
        SendMessageW(app.pet_, trayMessage, 0, MAKELPARAM(WM_CONTEXTMENU, app.trayId()));
        require(!app.frame_.adopted && app.panel_.view() == View::Adoption && !app.menu() &&
                !app.inMenu_ && !app.keys_.window && !app.tray_ && !app.menuSerial_, "unadopted management");
        ++noAdoption;
        trace << "PASS no pre-adoption menu. rejected=" << rejected << " menu-samples=" << menuSamples
              << " help-samples=" << helpSamples << '\n';
        require(trace.good(), "management log");
        trace.close();
    }
    void report(std::ostream& out, const LedgeTest::Proof& ledges, const BlowTest::Proof& bubbles,
                const PlayTest::Evidence& play) const {
        const bool jump = bank == 2 && std::all_of(ledges.cases.begin(), ledges.cases.end(),
            [](const auto& entry) { return entry.jump && entry.menu && entry.stale; });
        const bool bubble = bubbles.keys.all() && bubbles.menu.all() && bubbles.focus.all();
        const bool rhythm = play.keyboard.all() && play.cancel.all();
        require(packs == std::vector<std::string>{"starmoon", "qingya"} && items.size() == 7 &&
                !menuSamples && !helpSamples && keyboardLifetime == 12000 && resumed == 4 && trayFinds == 8 &&
                previews == 2 && protectedMenus == 4 && noAdoption && rejected == 68 && activated == 4 &&
                focused == 4 && cancelled == 2 && stale == 2 && limited == 3 && boundaries == 12 && manualZero &&
                jump && bubble && rhythm, "incomplete management proof");
        out << R"(,"management":{"items":[)";
        for (std::size_t i = 0; i < items.size(); ++i) out << (i ? ",\"" : "\"") << items[i] << '"';
        out << R"(],"packs":[")" << packs[0] << R"(",")" << packs[1]
            << R"("],"timeout_ms":)" << keyboardLifetime
            << R"(,"menu_play_samples":)" << menuSamples << R"(,"help_play_samples":)" << helpSamples
            << R"(,"resume":)" << (resumed == 4) << R"(,"tray":)" << (trayFinds == 8)
            << R"(,"preview":)" << (previews == 2) << R"(,"hidden":)" << (protectedMenus == 4 && noAdoption)
            << R"(,"no_play":)" << (rejected == 68) << R"(,"keyboard":)" << (activated == 4)
            << R"(,"focus":)" << (focused == 4) << R"(,"cancel":)" << (cancelled == 2)
            << R"(,"stale":)" << (stale == 2) << R"(,"capability":)" << (limited == 3)
            << R"(,"invite":)" << (boundaries == 12) << R"(,"manual_zero":)" << (manualZero == 1)
            << R"(,"jump":)" << jump << R"(,"bubble":)" << bubble << R"(,"rhythm":)" << rhythm << '}';
    }
};
