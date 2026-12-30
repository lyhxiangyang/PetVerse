// Hidden Win32 replay. Only the shell's blocking return is supplied by
// KeyboardTest. All menus, panels, button notifications and routes are live.
struct ManagementTest {
    fs::path root, extra;
    std::ofstream trace;
    std::vector<std::string> items, packs;
    unsigned menuSamples = 0, helpSamples = 0, approvals = 0;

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
                title.find(keyboardHint) != std::wstring::npos &&
                title.find(panel.guide()) != std::wstring::npos &&
                title.find(L"右键菜单") == std::wstring::npos, "missing guide or obsolete instruction");
        if (primary) {
            require(app.assets_.tips.enabled == 7 && title.find(app.assets_.tips.text()) < title.find(keyboardName) &&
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
};
