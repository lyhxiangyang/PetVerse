// Included by self_test.cpp. Only this hidden app and its own controls receive
// input. The autonomous driver uses the production timer and geometry adapter.
struct RoamTest : PlayTest {
    struct Results {
        std::bitset<actionCount> actions;
        std::bitset<4> flight, hop, stay, depart, fallback, stale, blocked, privacy, edges, answers;
        unsigned events = 0;
        std::set<int> sizes;
        std::vector<std::string> packs;

        void report(std::ostream& out) const {
            require(events == 102 && sizes == std::set<int>{96,104} &&
                    packs == std::vector<std::string>{"starmoon", "qingya"} &&
                    flight.all() && hop.all() && stay.all() && depart.all() && fallback.all() &&
                    stale.all() && blocked.all() && privacy.all() && edges.all() && answers.all(),
                    "incomplete native roam coverage");
            out << R"(,"roam":{"api":1,"events":)" << events
                << R"(,"sizes":[)" << *sizes.begin() << ',' << *sizes.rbegin()
                << R"(],"packs":[")" << packs[0] << R"(",")" << packs[1]
                << R"("],"flight":)" << flight.all() << R"(,"hop":)" << hop.all()
                << R"(,"stay":)" << stay.all() << R"(,"depart":)" << depart.all()
                << R"(,"fallback":)" << fallback.all() << R"(,"stale":)" << stale.all()
                << R"(,"blocked":)" << blocked.all() << R"(,"privacy":)" << privacy.all()
                << R"(,"edges":)" << edges.all() << R"(,"answers":)" << answers.all() << '}';
        }
    };
    using PlayTest::PlayTest;
    bool images = false;
    std::bitset<actionCount> seen;
    unsigned ground() const { return app.testGround_; }
    unsigned air() const { return app.testAir_; }
    unsigned late() const { return app.testLate_; }
    void wake(Time dt) {
        app.testTime_ += dt;
        app.testCalendar_.unixMs += dt;
        app.serviceTimer();
        app.check();
        if (!rain) {
            test::checkFrame(frame());
            if (!transition(frame())) seen.set(actionIndex(frame().action));
        }
    }
    void capture(const char* name) const {
        if (!images) return;
        painted();
        const auto file = folder / (std::string(rain ? "qingya-" : "star-") + name + ".png");
        require(!fs::exists(file) && !transition(frame()), "duplicate or transient roam image");
        savePng(app.sprite_, file, true, rain);
    }
    void checkPrivate() const {
        const auto speech = app.core_.proactive();
        require(!app.testSignals_.reads && !app.testSignals_.gates && !app.testSignals_.readers &&
                !speech.options && !speech.saved_options && !speech.token && !app.prompt_.window() &&
                !app.tray_ && !IsWindowVisible(app.pet_), "roaming used speech, idle or visible UI");
    }

    void advance(Time dt) { wake(dt); }
    void idle(bool pause) { app.testSignals_.idleMs = pause ? 30000 : 0; }
    unsigned asking() const {
        const auto state = app.core_.proactive();
        return state.phase == PV_PRO_SHOWING && state.kind == PV_PRO_ASK &&
               state.token && state.token == app.prompt_.ticket() && !app.prompt_.preview() &&
               app.prompt_.visible() ? state.line_id : 0;
    }
    void answer(test::Invitation invitation, bool assist) {
        checkPrivate();
        app.testSignals_.reading = assist;
        SpeechEvidence speech;
        PromptTest prompt{app, folder, speech};
        prompt.menu(Command::Speak);
        prompt.menu(Command::IdleTime);
        test::awaitInvitation(*this, invitation);
        prompt.save({}); // Both actual client paints, including text and child roles.
        require(!app.roamReady_ && (app.prompt_.hold() & PV_PRO_ASSIST) == (assist ? PV_PRO_ASSIST : 0u),
                "invitation availability or accessibility");
        wake(500);
        const auto ticket = app.prompt_.ticket();
        const auto mood = life().mood;
        const auto polls = app.testSignals_.reads;
        const auto before = frame();
        if (assist) prompt.key(PromptAction::Accept, VK_RETURN);
        else prompt.click(PromptAction::Accept);
        const auto reply = app.core_.proactive();
        require(ticket && reply.token && reply.token != ticket && app.prompt_.ticket() == reply.token &&
                reply.phase == PV_PRO_ANSWERED && reply.kind == PV_PRO_REPLY &&
                reply.line_id == invitation.line && reply.remaining_ms == 6000 &&
                life().mood == mood && polls == app.testSignals_.reads &&
                before.x == frame().x && before.y == frame().y && !app.roamReady_,
                "accepted invitation changed evidence or displaced pet");
        prompt.save({});
        app.promptAction(app.epoch_, ticket, PromptAction::Accept);
        require(app.prompt_.ticket() == reply.token, "accepted twice");
        const auto count = app.sprite_.width() * app.sprite_.height();
        const std::vector<Pixel> first(app.sprite_.pixels(), app.sprite_.pixels() + count);
        test::answerFrames(*this, invitation, rain);
        require(!app.chain_.watching() && !app.chain_.visible(), "invitation started a chain");
        require(count == app.sprite_.width() * app.sprite_.height() &&
                std::memcmp(first.data(), app.sprite_.pixels(), first.size() * sizeof(Pixel)),
                "answer did not change the painted sprite");
    }

    void failure(bool slow) {
        test::prepare(*this, test::high);
        if (slow) app.testCaptureMs_ = 101;
        else app.testForeground_ = {};
        for (Time t = 0; t < 620; ) t += test::wake(*this);
        require(ground() == 3 && app.testFailed_ == 1 && !air() && !support() &&
                !frame().has(PV_FLAG_ROAM_AIR), "unknown coverage or slow sample allowed lift");
    }
    void boundaries(unsigned scenario) {
        test::prepare(*this, test::high);
        const auto position = grip();
        if (scenario == 0) {
            pointer(WM_LBUTTONDOWN, position.x, position.y);
            require(app.gesture_.held() && !app.roamReady_, "press lost priority");
            wake(1000);
            pointer(WM_LBUTTONUP, position.x, position.y);
            require(app.gesture_.waiting() && !app.roamReady_, "premature eligibility during click");
            cancelDrag();
        } else if (scenario == 1) {
            app.beginMenu();
            wake(90000);
            require(!app.roamReady_ && !delay(), "menu accumulated roaming time");
            app.endMenu(app.menuEpoch_, app.menuSerial_, 0);
        } else if (scenario == 2) {
            app.setSource(&Visibility::asleep, true);
            app.setSource(&Visibility::locked, true);
            app.testForeground_ = {app.screen_.bounds, true, false, false, true};
            app.setSource(&Visibility::asleep, false);
            wake(90000);
            app.setSource(&Visibility::locked, false);
            require(!delay() && app.visibility_.fullscreen && !app.roamReady_, "premature resume");
            app.testForeground_ = {{}, false, false, false, true};
            app.refreshVisibility();
        } else if (scenario == 3) {
            SendMessageW(app.pet_, WM_MOUSEMOVE, 0, MAKELPARAM(position.x, position.y));
            require(!app.roamReady_, "hover retained preparation");
            wake(1000);
            SendMessageW(app.pet_, WM_MOUSELEAVE, 0, 0);
        } else if (scenario == 4) {
            command(Command::Pause);
            wake(90000);
            require(!app.roamReady_ && frame().paused, "paused roaming");
            command(Command::Resume);
            command(Command::Reduce);
            wake(90000);
            require(!app.roamReady_ && frame().reduced, "reduced roaming");
            command(Command::Normal);
        } else if (scenario == 5) {
            command(Command::Open);
            wake(90000);
            require(!app.roamReady_ && app.panel_.view() == View::Chat, "roaming over chat");
            command(Command::Close);
        } else {
            const UINT msgs[]{WM_DISPLAYCHANGE, WM_DPICHANGED, WM_TIMECHANGE};
            SendMessageW(app.pet_, msgs[scenario - 6], 0, 0);
        }
        wake(1000);
        require(app.roamReady_ && ground() == 2 && !support() && !air() &&
                !frame().has(PV_FLAG_ROAM_AIR) && frame().event != PV_EVT_ROAM_FLY_READY,
                "stale preparation survived a host boundary");
    }

    void takeover(bool drag) {
        test::takeoff(*this, test::high);
        for (Time t = 0; t < 160; ) t += test::wake(*this);
        const auto p = grip();
        SendMessageW(app.pet_, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y));
        test::wake(*this);
        require(frame().has(PV_FLAG_ROAM_AIR) && !app.roamReady_, "hover caused an airborne fall");
        if (drag) {
            begin(400, 250);
            require(frame().event == PV_EVT_DRAG_CATCH && !frame().has(PV_FLAG_ROAM_AIR),
                    "hand did not take over flight");
            cancelDrag();
        } else {
            const auto before = frame();
            const auto count = reads();
            app.setSource(&Visibility::locked, true);
            wake(90000);
            require(!delay() && reads() == count && !frame().has(PV_FLAG_ROAM_AIR),
                    "hidden flight sampled or kept its destination");
            list = {};
            app.setSource(&Visibility::locked, false);
            require(frame().x == before.x && frame().y == before.y && frame().has(PV_FLAG_AIRBORNE),
                    "hidden time became motion");
        }
    }

    void protection(int size) {
        const int y = test::high.top - size + 5;
        list = test::scene(test::high);
        begin(400, y);
        move(400, y, 80, true);
        tick(350);
        require(support() == test::ledgeId && life().quiet_left_ms == 300000, "manual placement clock");
        tick(299999);
        require(support() == test::ledgeId && life().quiet_left_ms == 1, "early manual departure");
        list.fail();
        tick(200);
        require(support() == test::ledgeId && !life().quiet_left_ms && app.testFailed_ == 1,
                "failed observation dislodged manual support");
        list = {};
        tick(200);
        require(!support() && frame().has(PV_FLAG_AIRBORNE), "real loss ignored");
    }

    void blankWindow() {
        // This hidden popup is ours. Query only it, inject its geometry as
        // a fixture, never enumerate the user's desktop in the self-test.
        const auto blank = CreateWindowExW(WS_EX_NOACTIVATE, L"STATIC", nullptr, WS_POPUP,
                                           100, 360, 800, 290, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        RECT r{};
        const bool ok = blank && !IsWindowVisible(blank) && GetWindowRect(blank, &r);
        if (blank) DestroyWindow(blank);
        require(ok && r.left == 100 && r.right == 900 && r.top == 360 && r.bottom == 650,
                "private blank geometry");
        test::takeoff(*this, pixelsOf(r));
        for (Time t = 0; frame().has(PV_FLAG_ROAM_AIR) && t < 4000; ) t += test::wake(*this);
        require(support() == test::ledgeId, "private blank window landing");
    }
    void preview(int size) {
        app.testWindows_ = nullptr;
        command(size == 96 ? Command::Small : Command::Large);
        begin(420, 180);
        move(420, 180, 80, true);
        for (Time t = 0; frame().has(PV_FLAG_AIRBORNE) && t < 4000; ) t += test::wake(*this);
        begin(300, 240);
        cancelDrag();
        wake(60000);
        require(!app.roamReady_ && !reads() && !ground() && !air() && !support(),
                "preview reached real window source");
        checkPrivate();
    }
    static Results run(const fs::path& profiles, const fs::path& folder);
};

RoamTest::Results RoamTest::run(const fs::path& profiles, const fs::path& folder) {
    fs::create_directories(folder);
    require(fs::is_empty(folder), "nonempty roam output");
    Results result;
    unsigned index = 0, files = 0;
    const auto next = [&] { return profiles / (L"roam-" + std::to_wstring(++files) + L".sqlite3"); };
    for (const auto& pack : bundledPacks) {
        Companion pet(executableDir() / pack.folder, pack.id);
        auto& core = pet.core;
        const bool isRain = utf8(core.text(PV_TEXT_ID)) == bundledPacks[1].id;
        result.events = test::eventCount([&](unsigned code) { return core.capability(code); });
        result.packs.push_back(utf8(pack.folder));
        for (const int size : {96, 104}) {
            const auto selectSize = size == 96 ? Command::Small : Command::Large;
            const auto file = next();
            core.open(file, PV_OPEN_SINGLE);
            require(core.sync({1704067200000LL, 480}, 0) && core.namePet(0, false, L"") == PV_PACK_OK,
                    "empty profile adoption");
            const auto identity = core.identity();
            require(!core.event(identity.epoch, selectSize), "new profile size");
            for (const bool reopen : {false, true}) {
                if (reopen) core.open(file, PV_OPEN_SINGLE);
                App instance(core, pet.assets, true);
                RoamTest d(instance, folder, isRain);
                instance.start();
                require(!std::strcmp(identity.instance_id, core.identity().instance_id) &&
                        d.frame().size == size && !d.support() && !d.ground() && instance.roamReady_,
                        "reopen changed identity, size or retained support");
                d.blankWindow();
                d.checkPrivate();
                result.sizes.insert(static_cast<int>(d.frame().size));
                result.actions |= d.seen;
                instance.quit();
                instance.check();
                require(instance.exitSaved_, "roam checkpoint");
            }
            const auto runFixture = [&](auto scenario, unsigned seed = 19, std::int64_t start = 1704067200000LL) {
                const auto resource = static_cast<WORD>((isRain ? 6 : 3) + (seed == 4 ? 0 : seed == 19 ? 1 : 2));
                test::fixedProfile(core, next(), resource);
                App instance(core, pet.assets, true);
                instance.testCalendar_ = {start, 0};
                RoamTest d(instance, folder, isRain);
                instance.start();
                d.command(selectSize);
                require(d.frame().size == size && !d.frame().paused && !d.frame().reduced &&
                        instance.roamReady_, "normal motion unavailable");
                scenario(d);
                result.actions |= d.seen;
                instance.check();
            };
            runFixture([&](RoamTest& d) {
                d.images = size == 96;
                test::journey(d, size == 96 ? test::high : Area{120,360,520,650}, false, size == 104);
                d.checkPrivate();
                result.flight.set(index);
                result.stay.set(index);
                result.depart.set(index);
            });
            runFixture([&](RoamTest& d) { test::journey(d, test::low, true, false); result.hop.set(index); });
            runFixture([&](RoamTest& d) { test::interruptedFlight(d, false); result.fallback.set(index); });
            runFixture([&](RoamTest& d) { test::interruptedFlight(d, true); result.stale.set(index); });
            runFixture([&](RoamTest& d) {
                d.images = size == 96;
                result.actions |= test::contacts(d, isRain, size);
                result.edges.set(index);
            });
            runFixture([](RoamTest& d) { test::noWindows(d); d.checkPrivate(); });
            runFixture([&](RoamTest& d) { d.protection(size); });
            for (unsigned i = 0; i < 7; ++i) runFixture([i](RoamTest& d) { test::rejectedRoute(d, i); });
            for (unsigned i = 0; i < 9; ++i) runFixture([i](RoamTest& d) { d.boundaries(i); });
            for (bool flag : {false, true}) {
                runFixture([flag](RoamTest& d) { d.takeover(flag); });
                runFixture([flag](RoamTest& d) { d.failure(flag); });
            }
            runFixture([](RoamTest& d) { test::tired(d); }, 0);
            result.blocked.set(index);
            {
                auto external = openPreview(executableDir() / pack.folder);
                App instance(external->core, external->assets, true, true);
                instance.start();
                RoamTest d(instance, folder, isRain);
                d.preview(size);
                result.privacy.set(index);
            }
            std::bitset<12> answers;
            for (const auto invitation : test::invitations) {
                runFixture([&](RoamTest& d) {
                    d.answer(invitation, size == 104);
                    answers.set(d.frame().event - PV_EVT_ANSWER_COZY);
                }, invitation.seed, invitation.start());
            }
            result.answers.set(index, answers.all());
            ++index;
        }
    }
    return result;
}
