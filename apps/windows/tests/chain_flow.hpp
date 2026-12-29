// Included by self_test.cpp. Only the application's own hidden test DIBs and
// message handlers are used. A simulated SHOWN is not a desktop measurement.
struct ChainTest : PlayTest {
    using PlayTest::PlayTest;
    int side() const { return app.sprite_.width(); }
    Ticket shown() const { return app.chain_.visible(); }
    PvChainState hint() const { return app.chain_.state(app.core_); }
    void elapse(Time dt) {
        app.testTime_ += dt;
        app.testCalendar_.unixMs += dt;
    }
    void tick(Time dt) {
        app.testCalendar_.unixMs += dt;
        PlayTest::tick(dt);
    }
    void timer() {
        SendMessageW(app.pet_, WM_TIMER, app.timerId(clickTimer), 0);
        app.check();
    }
    void setup(bool flip, Command setting) {
        // Use the real floor physics to set the facing and manual hold.
        app.core_.drag(420, 720 - frame().size);
        app.core_.release({flip ? -320. : 320., 0});
        app.step();
        tick(800);
        if (setting != Command::Normal) command(setting);
        require(frame().facing_left == unsigned(flip) && frame().event == PV_EVT_POSE_BASE &&
                life().quiet_left_ms && !shown() && !app.marker_, "chain orientation or idle layer");
    }
    void hoverAt(Point point) {
        SendMessageW(app.pet_, WM_MOUSEMOVE, 0, MAKELPARAM(point.x, point.y));
        app.check();
    }
    void click(Point point) {
        pointer(WM_LBUTTONDOWN, point.x, point.y);
        const auto ticket = app.gesture_.ticket();
        require(app.gesture_.held() && ticket && !shown() && !hint().token &&
                (!app.marker_ || !IsWindowVisible(app.marker_)), "press lost or retained marker");
        pointer(WM_LBUTTONUP, point.x, point.y);
        tick(500);
        timer();
        require(app.gesture_.waiting() && app.gesture_.ticket() == ticket && !shown(),
                "early single or changed chain ticket");
        elapse(1);
        timer();
        require(!app.gesture_.waiting() && !app.gesture_.ticket() &&
                app.core_.commit(ticket) == PV_PACK_REJECTED, "chain click not consumed exactly once");
    }
    bool body(Point p) const {
        const Point absolute{p.x + app.origin_.x, p.y + app.origin_.y};
        const auto hit = SendMessageW(app.pet_, WM_NCHITTEST, 0, MAKELPARAM(absolute.x, absolute.y));
        require(hit == (app.hit(absolute) ? HTCLIENT : HTTRANSPARENT), "wrong native chain hit");
        return hit == HTCLIENT;
    }
    void checkPixels(Point target) {
        constexpr LONG_PTR styles = WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TOOLWINDOW;
        const auto stamp = shown();
        require(app.marker_ && !IsWindowVisible(app.marker_) && !IsWindowVisible(app.pet_) &&
                (GetWindowLongPtrW(app.marker_, GWL_EXSTYLE) & styles) == styles &&
                SendMessageW(app.pet_, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE &&
                app.markerArt_.width() == side() && app.markerArt_.height() == side() &&
                body(target) && !body({0,0}), "marker focus, alpha or hit isolation");
        std::vector<Pixel> expected(side() * side());
        rasterize(app.assets_.atlas, frame().physical, expected.data(), side(), frame().facing_left != 0, false);
        require(!std::memcmp(expected.data(), app.sprite_.pixels(), expected.size() * sizeof(Pixel)),
                "marker contaminated the input layer");
        test::checkMarker(expected.data(), app.markerArt_.pixels(), side(), app.screen_.scale, hint());
        Point clear{0,0};
        bool soft = false;
        for (int y = 0; y < side(); ++y) for (int x = 0; x < side(); ++x) {
            const int index = y * side() + x;
            const auto pixel = expected[index];
            if (!pixel.a && app.markerArt_.pixels()[index].a) clear = {x, y};
            if (!soft && pixel.a >= 8 && pixel.a < 255) soft = body({x, y});
        }
        require(soft && !body(clear), "soft ink lost or marker captured clear pixel");
        pointer(WM_LBUTTONDOWN, clear.x, clear.y);
        require(!app.gesture_.held() && shown() == stamp && hint().token == stamp,
                "transparent down cancelled hint");
    }
    void capture(const test::ChainCase& c, bool marker) const {
        const auto file = folder / (std::string(rain ? "qingya-" : "star-") + c.label() +
                                    (marker ? "-hint.png" : "-end.png"));
        require(!fs::exists(file) && !frame().facing_left && side() == 104 &&
                (marker ? shown() && hint().phase == PV_CHAIN_PHASE_SHOWN :
                          !shown() && frame().event == c.event() && frame().physical == c.key),
                "wrong native chain evidence frame");
        Surface image(side(), side());
        for (int i = 0; i < side() * side(); ++i) {
            const auto pet = app.sprite_.pixels()[i];
            image.pixels()[i] = marker ? chain_art::over(app.markerArt_.pixels()[i], pet) : pet;
        }
        savePng(image, file, true, rain);
    }
    void away() {
        app.setSource(&Visibility::asleep, true);
        require(!delay() && !shown() && !frame().next_ms && (life().flags & PV_LIFE_SILENT),
                "chain woke while asleep");
        app.testCalendar_.unixMs += test::fourHours;
        app.setSource(&Visibility::asleep, false);
        app.check();
    }
    void checkSilent() const {
        const auto speech = app.core_.proactive();
        require(!speech.token && !speech.options && !speech.saved_options && !app.prompt_.window() &&
                !app.testSignals_.reads && !app.testSignals_.gates && !app.testSignals_.readers &&
                !app.tray_ && !IsWindowVisible(app.pet_) && !IsWindowVisible(app.marker_),
                "chain triggered proactive sampling or UI");
    }
    void boundaries(const test::ChainCase& c, test::ChainChecks& result);
    void doubleClick(const test::ChainCase& c, bool drag);
    void inactive(const test::ChainCase& c);
    void shifted(const test::ChainCase& c, bool lost);

    using Evidence = test::ChainEvidence;
    static Evidence run(const fs::path& profiles, const fs::path& output, const RoamTest::Results& roam);
};

void ChainTest::inactive(const test::ChainCase& c) {
    command(Command::Pause);
    command(Command::Reduce);
    require(!app.marker_ && !app.chain_.watching() && !delay() && !app.timer_.active() && !reads(),
            "idle chain timer or sampling");
    elapse(360000);
    app.serviceTimer();
    require(!app.marker_ && !delay() && !reads(), "no-input chain wake");
    test::startChain(*this, c);
    const auto initial = shown();
    elapse(5999);
    app.serviceTimer();
    require(initial == shown() && delay() == 1, "early static hint expiry");
    elapse(1);
    app.serviceTimer();
    require(!shown() && !hint().token && !delay() && !app.timer_.active() && !reads(),
            "static chain did not return to sleep");
}

void ChainTest::boundaries(const test::ChainCase& c, test::ChainChecks& result) {
    for (const UINT msg : {WM_KILLFOCUS, WM_ACTIVATEAPP, WM_CANCELMODE, WM_CAPTURECHANGED,
                           WM_DISPLAYCHANGE, WM_DPICHANGED, WM_TIMECHANGE, WM_SETTINGCHANGE}) {
        command(Command::Find);
        tick(5000);
        command(Command::Find);
        test::startChain(*this, c);
        SendMessageW(app.pet_, msg, 0, 0);
        app.check();
        require(!shown() && !hint().token && !app.gesture_.ticket(), "chain survived host interruption");
    }
    for (const auto code : {Command::Pause, Command::Reduce, Command::Small, Command::Help}) {
        tick(5000);
        command(Command::Find);
        test::startChain(*this, c);
        command(code);
        require(!shown() && !hint().token, "chain survived setting or help");
        if (code == Command::Help) command(Command::Dismiss);
    }
    tick(5000);
    command(Command::Find);
    test::startChain(*this, c);
    const auto token = shown();
    app.beginMenu();
    const auto serial = app.menuSerial_;
    require(!shown() && !hint().token && !delay() && !app.endMenu(app.epoch_, serial, 0), "menu stale hint");
    tick(5000);
    command(Command::Find);
    test::startChain(*this, c);
    const auto replacement = shown();
    app.chain_.dismiss(app.core_, token);
    require(!app.endMenu(app.epoch_, serial, 0) && shown() == replacement && hint().token == replacement,
            "stale dismissal cancelled new chain");
    away();
    require(!shown() && !hint().token, "resume restored marker");
    result.interrupt = true;
}

void ChainTest::doubleClick(const test::ChainCase& c, bool drag) {
    test::startChain(*this, c);
    const auto p = test::chainPoint(side(), frame().facing_left != 0, c.targetX, c.targetY);
    const auto mood = life().mood;
    pointer(WM_LBUTTONDOWN, p.x, p.y);
    pointer(WM_LBUTTONUP, p.x, p.y);
    elapse(500);
    timer();
    pointer(WM_LBUTTONDOWN, p.x, p.y);
    require(app.gesture_.second() && !app.gesture_.ticket(), "chain double-click boundary");
    if (drag) {
        pointer(WM_MOUSEMOVE, p.x + 12, p.y);
        require(app.gesture_.dragging(), "double drag not captured");
        cancelDrag();
    } else {
        pointer(WM_LBUTTONUP, p.x, p.y);
        require(app.panel_.view() == View::Chat && !IsWindowVisible(app.panel_.window()), "double click lost chat");
    }
    elapse(1000);
    timer();
    require(!shown() && !hint().token && !app.gesture_.waiting() &&
            frame().event != c.event() && life().mood == mood, "chat or drag earned chain");
}

void ChainTest::shifted(const test::ChainCase& c, bool lost) {
    list = test::platform();
    begin(300, 425 - static_cast<int>(frame().size));
    move(300, 425 - static_cast<int>(frame().size), 100, true);
    tick(600);
    require(support() == test::ledgeId, "chain ledge placement");
    test::startChain(*this, c);
    list = lost ? WindowSnapshot{} : test::platform(12);
    tick(200);
    require(!shown() && !hint().token && ((support() == 0) == lost), "chain followed changed support");
}

ChainTest::Evidence ChainTest::run(const fs::path& profiles, const fs::path& output, const RoamTest::Results& roam) {
    fs::create_directories(output);
    require(fs::is_empty(output), "nonempty chain output");
    Evidence proof;
    proof.answers = roam.answers;
    unsigned index = 0, files = 0;
    for (const auto& pack : bundledPacks) {
        Companion pet(executableDir() / pack.folder, pack.id);
        auto& core = pet.core;
        const bool wet = utf8(core.text(PV_TEXT_ID)) == bundledPacks[1].id;
        proof.api = core.chainVersion();
        proof.events = test::eventCount([&](unsigned code) { return core.capability(code); });
        proof.packs.push_back(utf8(pack.folder));
        const auto next = [&] { return profiles / (L"chain-" + std::to_wstring(++files) + L".sqlite3"); };
        const auto resource = static_cast<WORD>(wet ? 7 : 4);
        for (const int size : {96, 104}) {
            auto& checks = proof.checks.at(index++);
            const auto select = size == 96 ? Command::Small : Command::Large;
            const auto runFixture = [&](auto scenario, unsigned dpi = 96) {
                test::fixedProfile(core, next(), resource);
                App instance(core, pet.assets, true);
                const Scale scale{dpi};
                instance.screen_ = {nullptr, {0,0,scale.pixels(1000),scale.pixels(720)}, scale,
                                    {0,0,scale.pixels(1000),scale.pixels(760)}};
                instance.testTime_ = 0xfffff100ULL;
                instance.testCalendar_ = {1704099600000LL, 0};
                ChainTest d(instance, output, wet);
                instance.start();
                d.command(select);
                d.command(Command::Find);
                require(instance.chain_.enabled() && !instance.chain_.watching() &&
                        d.frame().size == size && d.side() == scale.pixels(size) && !d.shown() &&
                        instance.assets_.help.find(wet ? L"嫩芽" : L"羽毛") != std::wstring::npos &&
                        instance.assets_.compact.find(wet ? L"水圈" : L"星星") != std::wstring::npos,
                        "missing chain opt-in, size or help");
                proof.sizes.insert(static_cast<int>(d.frame().size));
                scenario(d);
                d.checkSilent();
                checks.privacy = true;
                instance.check();
            };
            for (const auto& c : test::chainCases) if (c.rain == wet) {
                for (const auto dpi : {96u,144u}) for (const bool flip : {false,true}) {
                    for (const auto setting : {Command::Normal,Command::Pause,Command::Reduce}) {
                        runFixture([&](ChainTest& d) {
                            d.setup(flip, setting);
                            test::finishChain(d, c, checks, dpi == 96 && size == 104 &&
                                              !flip && setting == Command::Reduce);
                        }, dpi);
                    }
                }
                for (const auto age : {4999u,5000u})
                    runFixture([&](ChainTest& d) { test::chainReward(d, c, checks, age); });
            }
            const auto& c = test::chainCases[wet ? 2 : 0];
            for (const auto age : {6000u,6001u}) for (bool queued : {true,false})
                runFixture([&](ChainTest& d) { test::lateChain(d, c, checks, age, queued); });
            for (const bool flag : {false,true}) {
                runFixture([&](ChainTest& d) { d.doubleClick(c, flag); });
                runFixture([&](ChainTest& d) { d.shifted(c, flag); });
            }
            runFixture([&](ChainTest& d) { d.inactive(c); });
            runFixture([&](ChainTest& d) { d.boundaries(c, checks); });
            runFixture([&](ChainTest& d) { test::chainReunions(d, checks, wet); });
            proof.actions |= checks.actions;

            // A reload restores the same local pet and cooldown. A hint or
            // unconfirmed press must never come back from the profile.
            const auto file = next();
            test::fixedProfile(core, file, resource);
            const auto identity = core.identity();
            PvLifeSnapshot before{};
            Ticket stale = 0;
            Calendar clock{1704099600000LL, 0};
            for (const bool reopen : {false,true}) {
                if (reopen) core.open(file, PV_OPEN_SINGLE);
                App instance(core, pet.assets, true);
                instance.testCalendar_ = clock;
                ChainTest d(instance, output, wet);
                instance.start();
                if (!reopen) {
                    d.command(select);
                    d.command(Command::Find);
                    test::startChain(d, c);
                    stale = d.shown();
                    if (size == 104) {
                        const auto p = test::chainPoint(d.side(), d.frame().facing_left != 0, c.targetX, c.targetY);
                        d.pointer(WM_LBUTTONDOWN, p.x, p.y);
                        d.pointer(WM_LBUTTONUP, p.x, p.y);
                        stale = instance.gesture_.ticket();
                    }
                    before = d.life();
                    clock = instance.testCalendar_;
                    require(stale && before.reward_left_ms, "no unfinished chain before exit");
                } else {
                    const auto after = d.life();
                    PvChainState out{};
                    require(test::matches(identity, core.identity()) && test::traits(before, after) &&
                            after.reward_left_ms == before.reward_left_ms && after.calm_habit == before.calm_habit &&
                            after.play_habit == before.play_habit && after.mood == before.mood &&
                            !d.shown() && !d.hint().token && !instance.marker_ &&
                            core.commit(stale) == PV_PACK_REJECTED &&
                            core.chain(instance.epoch_, stale, PV_CHAIN_DISMISS, nullptr, out) == PV_PACK_REJECTED &&
                            !out.token, "reload changed profile or replayed chain");
                }
                instance.quit();
                instance.check();
            }
        }
    }
    return proof;
}
