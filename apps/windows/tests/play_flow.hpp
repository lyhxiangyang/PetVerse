// Included by self_test.cpp. Native messages target only this hidden instance.
struct PlayTest {
    App& app;
    const fs::path& folder;
    bool rain;
    WindowSnapshot list;
    Point grab{};

    PlayTest(App& instance, const fs::path& output, bool qingya) : app(instance), folder(output), rain(qingya) {
        app.testWindows_ = &list;
    }
    ~PlayTest() { app.testWindows_ = nullptr; }

    const Frame& frame() const { return app.frame_; }
    std::uint64_t support() const { return app.core_.support(); }
    unsigned reads() const { return app.testReads_; }
    Time delay() const { return app.nextWake(app.now()); }
    PvLifeSnapshot life() const { return app.core_.life(); }
    void command(Command code) { app.command(app.epoch_, code); app.check(); }
    void tick(Time elapsed) {
        app.testTime_ += elapsed;
        SendMessageW(app.pet_, WM_TIMER, app.timerId(tickTimer), 0);
        app.check();
    }
    void painted() const {
        const auto& f = frame();
        const auto side = app.sprite_.width();
        require(!IsWindowVisible(app.pet_) && !app.tray_ && side == static_cast<int>(f.size),
                "play pet size or visibility");
        std::vector<Pixel> expected(side * side);
        rasterize(app.assets_.atlas, f.physical, expected.data(), side, f.facing_left != 0, false);
        require(!std::memcmp(expected.data(), app.sprite_.pixels(), expected.size() * sizeof(Pixel)),
                "play stale pixels or double mirror");
    }
    Point grip() const {
        const auto side = app.sprite_.width();
        for (int y = side / 4; y < side; ++y) {
            for (int i = 0; i < side; ++i) {
                const int x = (side / 3 + i) % side;
                if (app.sprite_.pixels()[y * side + x].a > 220) return {x, y};
            }
        }
        throw std::runtime_error("no play grip");
    }
    void pointer(UINT msg, int x, int y) {
        SendMessageW(app.pet_, msg, msg == WM_LBUTTONUP ? 0 : MK_LBUTTON, MAKELPARAM(x, y));
        app.check();
    }
    void begin(int x, int y) {
        grab = grip();
        pointer(WM_LBUTTONDOWN, grab.x, grab.y);
        require(app.gesture_.held() && !app.gesture_.dragging(), "play press");
        move(x, y, 200, false);
        require(app.gesture_.dragging() && frame().has(PV_FLAG_HELD), "play drag");
    }
    void move(int x, int y, Time elapsed, bool up) {
        app.testTime_ += elapsed;
        pointer(up ? WM_LBUTTONUP : WM_MOUSEMOVE, x + grab.x - app.origin_.x, y + grab.y - app.origin_.y);
        require(app.gesture_.dragging() != up && app.lastTick_ == app.testTime_, "drag clock");
    }
    void cancelDrag() {
        SendMessageW(app.pet_, WM_CAPTURECHANGED, 0, 0);
        app.check();
        require(!app.gesture_.held(), "retained capture after drag");
    }

    PvEchoState state() const {
        const auto& drum = app.drum_;
        PvEchoState s{};
        require(app.core_.echo(app.epoch_, 0, PV_ECHO_STATE, s) == PV_PACK_OK &&
                (s.token != 0) == (drum.window() != nullptr) && (!s.token ||
                 (s.token == drum.state_.token && s.phase == drum.state_.phase &&
                  s.input_count == drum.state_.input_count && s.replay_count == drum.state_.replay_count &&
                  s.flags == drum.state_.flags && app.epoch_ == drum.epoch_ && !IsWindowVisible(drum.window()) &&
                  !app.canPresent() && !app.prompt_.window() && !app.panel_.window() && delay() &&
                  app.timer_.remaining(app.now()) == delay())), "play core, timer or surface desynchronized");
        return s;
    }
    void open() {
        app.beginMenu();
        const auto root = app.menu();
        wchar_t entry[64]{};
        const auto count = GetMenuStringW(root, id(Command::Echo), entry, 64, MF_BYCOMMAND);
        const auto flags = GetMenuState(root, id(Command::Echo), MF_BYCOMMAND);
        DestroyMenu(root);
        require(count && std::wstring(entry) == L"学节奏…(&B)" && !(flags & (MF_GRAYED | MF_DISABLED)) &&
                app.endMenu(app.menuEpoch_, app.menuSerial_, id(Command::Echo)), "echo menu unavailable");
        app.check();
        const auto& drum = app.drum_;
        require(state().token && drum.focus_ == drum.pad_ && test::caption(drum.window_) == L"学节奏" &&
                test::caption(drum.pad_).find(L"空格") != std::wstring::npos &&
                test::caption(drum.close_) == L"关闭学节奏" &&
                test::caption(drum.status_).find(L"已敲 0") != std::wstring::npos &&
                (GetWindowLongPtrW(app.pet_, GWL_EXSTYLE) & WS_EX_NOACTIVATE), "echo focus or names");
    }
    bool tap(Time elapsed) {
        const auto token = state().token;
        app.testTime_ += elapsed;
        const bool accepted = app.echoInput(app.epoch_, token, PV_ECHO_TAP);
        app.check();
        require(app.lastTick_ == app.testTime_, "tap did not settle awake time");
        return accepted;
    }
    void close() {
        SendMessageW(app.drum_.window(), WM_CLOSE, 0, 0);
        app.check();
        require(!state().token && app.lastTick_ == app.testTime_, "close retained echo or skipped step");
    }
    bool rejectStale(Ticket expired) {
        const auto live = state().token;
        const auto epoch = app.epoch_;
        PvEchoState discarded{};
        return !app.echoInput(epoch, expired, PV_ECHO_CLOSE) && !app.echoInput(epoch + 1, live, PV_ECHO_TAP) &&
               !app.echoInput(epoch, expired, PV_ECHO_TAP) && !app.echoInput(epoch + 1, live, PV_ECHO_CLOSE) &&
               app.core_.echo(epoch, expired, PV_ECHO_TAP, discarded) == PV_PACK_REJECTED &&
               !discarded.token && !discarded.phase && !discarded.flags &&
               app.core_.echo(epoch + 1, live, PV_ECHO_CLOSE, discarded) == PV_STALE_EPOCH &&
               state().token == live && !state().input_count;
    }
    void image(bool replay) {
        const auto s = state();
        require(replay ? (s.phase == PV_ECHO_REPLAYING && s.input_count == 3 && s.replay_count == 2) :
                         (s.phase == PV_ECHO_LISTENING && s.input_count == 2 && !s.replay_count),
                "incorrect play capture phase");
        const auto name = std::wstring(rain ? L"qingya" : L"star") + (replay ? L"-replay.png" : L"-input.png");
        saveWindow(app.drum_.window(), folder / name, {}, {}, rain);
        app.check();
    }

    bool keyboard() {
        auto& drum = app.drum_;
        command(Command::Find);
        SendMessageW(app.pet_, WM_RBUTTONDOWN, MK_RBUTTON, 0);
        open();
        const auto token = state().token;
        require(!app.echoInput(app.epoch_, 0, PV_ECHO_OPEN) && state().token == token, "duplicate drum");
        const auto key = [&](UINT message, WPARAM code, LPARAM flags = 0) {
            SendMessageW(drum.focus_, message, code, flags);
            app.check();
        };
        drum.key(drum.pad_, WM_KEYDOWN, VK_SPACE, 0, true);
        key(WM_KEYUP, VK_SPACE);
        require(!state().input_count, "modified key became a beat");
        key(WM_KEYDOWN, VK_SPACE);
        require(state().input_count == 1 && drum.pressed_, "keyboard press");
        app.testTime_ += 301;
        key(WM_KEYDOWN, VK_SPACE, LPARAM{1} << 30);
        key(WM_CHAR, VK_SPACE);
        key(WM_KEYUP, VK_SPACE);
        require(state().input_count == 1 && !drum.pressed_, "held or synthetic double press");
        key(WM_KEYDOWN, VK_TAB);
        require(drum.focus_ == drum.close_ && state().token == token, "Tab closed drum");
        key(WM_KEYDOWN, VK_TAB);
        require(drum.focus_ == drum.pad_, "Tab missed pad");
        SendMessageW(drum.pad_, BM_CLICK, 0, 0);
        app.check();
        require(state().input_count == 2 && test::caption(drum.status_).find(L"已敲 2") != std::wstring::npos,
                "native accessible press or capture release");
        app.testTime_ += 700;
        key(WM_KEYDOWN, VK_SPACE);
        key(WM_KEYUP, VK_SPACE);
        tick(300);
        SendMessageW(drum.pad_, BM_CLICK, 0, 0);
        require(state().phase == PV_ECHO_REPLAYING && state().replay_count == 1, "replay misclick closed drum");
        tick(301);
        require(state().replay_count == 2, "misclick changed playback");
        key(WM_KEYDOWN, VK_ESCAPE);
        return !state().token;
    }

    bool cancellation(int size) {
        auto& drum = app.drum_;
        for (const auto msg : {WM_IME_STARTCOMPOSITION, WM_CAPTURECHANGED, WM_CANCELMODE,
                               WM_KILLFOCUS, WM_ACTIVATE, WM_CLOSE}) {
            open();
            require(tap(0), "cancel setup");
            const auto target = msg == WM_ACTIVATE || msg == WM_CLOSE ? drum.window_ : drum.pad_;
            SendMessageW(target, msg, 0, 0);
            app.check();
            require(!state().token, "focus, capture, close or IME left a drum");
        }
        open();
        SendMessageW(drum.close_, BM_CLICK, 0, 0);
        require(!state().token, "native close button");
        open();
        SendMessageW(app.pet_, WM_DISPLAYCHANGE, 0, 0);
        app.check();
        require(!state().token, "display change retained drum");
        open();
        SendMessageW(app.pet_, WM_WTSSESSION_CHANGE, WTS_SESSION_LOCK, 0);
        require(!drum.window() && !delay(), "lock retained drum or wake");
        app.testTime_ += 60000;
        SendMessageW(app.pet_, WM_WTSSESSION_CHANGE, WTS_SESSION_UNLOCK, 0);
        app.check();
        require(!state().token && app.lastTick_ == app.testTime_, "replayed after unlock");
        command(Command::Find);
        open();
        command(Command::Pause);
        require(!state().token && !app.echoInput(app.epoch_, 0, PV_ECHO_OPEN), "paused drum");
        command(Command::Resume);
        command(Command::Open);
        require(!app.echoInput(app.epoch_, 0, PV_ECHO_OPEN) && app.panel_.view() == View::Chat,
                "drum replaced chat");
        command(Command::Close);
        command(Command::Find);
        open();
        const auto token = state().token;
        require(!app.hit(app.origin_), "opaque pet corner");
        pointer(WM_LBUTTONDOWN, 0, 0);
        require(state().token == token && !app.gesture_.held(), "transparent pet closed drum");
        const auto point = grip();
        pointer(WM_LBUTTONDOWN, point.x, point.y);
        const auto ticket = app.gesture_.ticket();
        require(!state().token && ticket && app.gesture_.held(), "pet click lost ticket on CLOSE");
        pointer(WM_LBUTTONUP, point.x, point.y);
        app.testTime_ += 501;
        require(app.resolveClick() && !app.gesture_.waiting() &&
                app.core_.commit(ticket) == PV_PACK_REJECTED, "pet click did not commit exactly once");
        command(Command::Find);
        open();
        const auto first = grip();
        for (int i = 0; i < 2; ++i) {
            pointer(WM_LBUTTONDOWN, first.x, first.y);
            pointer(WM_LBUTTONUP, first.x, first.y);
            app.testTime_ += 30;
        }
        require(!state().token && app.panel_.view() == View::Chat, "drum swallowed double-click");
        command(Command::Close);
        command(Command::Find);
        open();
        list = test::platform();
        begin(380, 420 - size + 5);
        require(!state().token, "drag did not close drum");
        move(380, 420 - size + 5, 80, true);
        tick(350);
        require(support() == test::ledgeId, "echo ledge setup");
        open();
        list = test::platform(60);
        tick(200);
        require(state().token && frame().x == 440 && frame().event != PV_EVT_RIDE_RIGHT,
                "echo lost support or began a ride");
        list = {};
        require(!tap(180) && !state().token && !support() && frame().has(PV_FLAG_AIRBORNE),
                "stale ledge accepted tap");
        command(Command::Find);
        open();
        app.testTime_ += 12000;
        return !tap(0) && !state().token && !app.prompt_.window() && !app.panel_.window();
    }

    struct Evidence {
        std::array<test::PlayChecks, 4> sets{};
        std::bitset<4> keyboard, cancel;
        std::bitset<actionCount> actions;
        unsigned api = 0, events = 0;
        std::set<int> sizes;
        std::vector<std::string> packs;
        void report(std::ostream& out) const {
            const auto all = [&](bool test::PlayChecks::*field) {
                return std::all_of(sets.begin(), sets.end(), [field](const auto& item) { return item.*field; });
            };
            require(api == 1 && events == 98 && sizes == std::set<int>{96, 104} &&
                    packs == std::vector<std::string>{"starmoon", "qingya"} && keyboard.all() && cancel.all() &&
                    std::all_of(sets.begin(), sets.end(), [](const auto& item) { return item.complete(); }),
                    "missing play evidence");
            out << R"(,"play":{"api":)" << api << R"(,"events":)" << events
                << R"(,"sizes":[)" << *sizes.begin() << ',' << *sizes.rbegin()
                << R"(],"packs":[")" << packs[0] << R"(",")" << packs[1] << R"("],"ride":)" << all(&test::PlayChecks::ride)
                << R"(,"brake":)" << all(&test::PlayChecks::brake) << R"(,"catch":)" << all(&test::PlayChecks::caught)
                << R"(,"place":)" << all(&test::PlayChecks::place) << R"(,"swing":)" << all(&test::PlayChecks::swing)
                << R"(,"release":)" << all(&test::PlayChecks::release) << R"(,"echo":)" << all(&test::PlayChecks::echo)
                << R"(,"keyboard":)" << keyboard.all() << R"(,"cancel":)" << cancel.all()
                << R"(,"reduced":)" << all(&test::PlayChecks::reduced) << R"(,"stale":)" << all(&test::PlayChecks::stale)
                << '}';
        }
    };

    static Evidence run(const fs::path& profiles, const fs::path& folder) {
        fs::create_directories(folder);
        Evidence evidence;
        unsigned index = 0;
        for (const auto& pack : bundledPacks) {
            Companion pet(executableDir() / pack.folder, pack.id);
            auto& core = pet.core;
            const auto packId = utf8(core.text(PV_TEXT_ID));
            const bool rain = packId == bundledPacks[1].id;
            require(packId == pack.id && (rain || packId == bundledPacks[0].id), "play pack identity");
            const auto& info = core.info();
            require(core.text(PV_TEXT_VERSION) == (rain ? L"1.5.0" : L"0.14.0"), "play version");
            require(info.clip_count == (rain ? 97U : 86U), "play clip count");
            require(info.logical_count == (rain ? 224U : 262U) && info.rows == 16U && info.columns == (rain ? 14U : 16U) &&
                    info.physical_count == (rain ? 224U : 256U), "play atlas geometry");
            for (unsigned i = 0; i < info.physical_count; ++i)
                require(core.used(i) == (i < (rain ? 220U : 256U)), "bundled play grid");
            evidence.api = core.echoVersion();
            evidence.events = test::playEventCount([&](unsigned code) { return core.capability(code); });
            evidence.packs.push_back(utf8(pack.folder));
            for (const int size : {96, 104}) {
                const auto path = profiles / (std::wstring(pack.folder) + L"-play-" + std::to_wstring(size) + L".sqlite3");
                core.open(path, PV_OPEN_SINGLE);
                require(core.sync({1704067200000LL, 480}, 0) && core.namePet(0, false, L"") == PV_PACK_OK,
                        "play adoption");
                App app(core, pet.assets, true);
                app.start();
                PlayTest test(app, folder, rain);
                test.command(size == 96 ? Command::Small : Command::Large);
                evidence.sets[index] = test::playScenes(test, size, rain);
                evidence.actions |= evidence.sets[index].star;
                evidence.sizes.insert(static_cast<int>(test.frame().size));
                evidence.keyboard.set(index, test.keyboard());
                evidence.cancel.set(index, test.cancellation(size));
                test.open();
                app.quit();
                require(app.exitSaved_ && !app.drum_.window(), "exit did not retire drum");
                app.check();
                ++index;
            }
        }
        return evidence;
    }
};
