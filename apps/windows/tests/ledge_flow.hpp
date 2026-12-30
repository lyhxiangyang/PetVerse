// Included by self_test.cpp. Do not enter the shell menu loop in a test.
// Build and inspect the actual HMENU, then give its checked return value to
// the same completion path that consumes TPM_RETURNCMD.
struct LedgeTest : RoamTest {
    using RoamTest::RoamTest;
    Ticket serial = 0;
    PvLedgeState status() const { return app.ledge_.state(app.core_); }
    unsigned corners() const { return app.testCorners_; }
    unsigned verifies() const { return app.testVerifies_; }
    std::array<unsigned, 2> pair(unsigned code) const {
        std::array<unsigned, 2> cells{};
        require(!app.core_.ledgePair(code, cells.data()), "native ledge pair");
        return cells;
    }
    std::vector<Pixel> pixels() const {
        painted();
        const int n = app.sprite_.width();
        const auto hit = [&](int x, int y) {
            return SendMessageW(app.pet_, WM_NCHITTEST, 0, MAKELPARAM(app.origin_.x + x, app.origin_.y + y));
        };
        const auto p = grip();
        require(hit(0, 0) == HTTRANSPARENT && hit(p.x, p.y) == HTCLIENT &&
                SendMessageW(app.pet_, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE,
                "ledge transparency, body or activation");
        return {app.sprite_.pixels(), app.sprite_.pixels() + n * n};
    }
    void feature(const char* name, bool left) const {
        if (left || frame().size != 96) return;
        painted();
        const auto file = folder / (std::string(rain ? "qingya-" : "star-") + name + ".png");
        require(!fs::exists(file) && !transition(frame()) && frame().next_ms, "duplicate or transient ledge image");
        savePng(app.sprite_, file, true, rain);
    }

    JumpOffer offer() {
        if (frame().size == 96) SendMessageW(app.pet_, WM_RBUTTONDOWN, MK_RBUTTON, 0);
        app.beginMenu();
        serial = app.menuSerial_;
        const auto proposed = app.jumpOffer_;
        const auto root = app.menu();
        unsigned found = 0, directions = 0;
        for (int pos = 0; pos < GetMenuItemCount(root); ++pos) {
            const auto jumps = GetSubMenu(root, pos);
            if (!jumps || GetMenuItemID(jumps, 0) != static_cast<UINT>(id(Command::JumpLeft))) continue;
            ++found;
            wchar_t label[48]{};
            require(GetMenuStringW(root, static_cast<UINT>(pos), label, 48, MF_BYPOSITION) &&
                    std::wstring(label) == L"一起玩(&J)" && GetMenuItemCount(jumps) == 3 &&
                    GetMenuItemID(jumps, 2) == static_cast<UINT>(id(Command::Blow)),
                    "wrong jump submenu or keyboard accelerator");
            for (int i = 0; i < 2; ++i) {
                const auto choice = GetMenuItemID(jumps, i);
                const auto flags = GetMenuState(jumps, choice, MF_BYCOMMAND);
                require(choice == static_cast<UINT>(id(i ? Command::JumpRight : Command::JumpLeft)) &&
                        GetMenuStringW(jumps, choice, label, 48, MF_BYCOMMAND) &&
                        std::wstring(label) == (i ? L"向右跳(&R)" : L"向左跳(&L)") &&
                        !app.dispatch(app.epoch_, choice), "generic jump command or wrong jump label");
                if (!(flags & (MF_GRAYED | MF_DISABLED))) directions |= jumpDirection(choice);
            }
        }
        const bool echo = GetMenuState(root, id(Command::Echo), MF_BYCOMMAND) != UINT(-1);
        DestroyMenu(root);
        require(found == 1 && echo && proposed.directions == directions && !delay() &&
                !app.roamReady_ && app.inMenu_ && app.menuHandoff_, "native item state or menu timer");
        return proposed;
    }
    bool pick(JumpOffer offered, bool left, Time wait) {
        app.testTime_ += wait;
        app.serviceTimer();
        require(!delay() && !app.roamReady_ && app.jumpOffer_.token == offered.token, "menu advanced");
        const auto choice = id(left ? Command::JumpLeft : Command::JumpRight);
        const bool picked = app.endMenu(app.menuEpoch_, serial, choice);
        app.check();
        return picked;
    }
    void dismissOffer() {
        require(!app.endMenu(app.menuEpoch_, serial, 0) && !app.inMenu_ && !status().token,
                "dismissed offer retained a ticket");
    }

    void staleMenu() {
        test::atBank(*this, false);
        test::ledgeWait(*this, 800);
        const auto first = offer();
        const auto oldSerial = serial;
        dismissOffer();
        const auto second = offer();
        const auto epoch = app.epoch_;
        const auto choice = id(Command::JumpRight);
        require(first.token && second.token && first.token != second.token &&
                !app.endMenu(epoch, oldSerial, choice) && !app.endMenu(epoch + 1, serial, choice) &&
                !app.endMenu(epoch, oldSerial, 0) && app.inMenu_, "old menu ended new popup");
        WindowSnapshot failed;
        failed.fail();
        require(!app.ledge_.open(app.core_, failed, app.testTime_).token && status().token == second.token,
                "delayed OPEN failure revoked a newer offer");
        PvLedgeState rejected{1,1,1,1,1};
        require(app.core_.ledge(epoch, first.token, PV_LEDGE_CANCEL, nullptr, rejected) == PV_PACK_REJECTED &&
                !rejected.token && !rejected.directions && !rejected.phase && !rejected.contact_ms &&
                !rejected.reserved && status().token == second.token, "old cancellation affected new offer");
        require(app.core_.ledge(epoch + 1, second.token, PV_LEDGE_RIGHT, &list, rejected) == PV_STALE_EPOCH &&
                !rejected.token && status().token == second.token, "foreign epoch selected jump");
        app.resetPlay();
        require(status().token == second.token && pick(second, false, 11999) &&
                !app.endMenu(epoch, serial, choice), "menu ticket replay, reset or early expiry");
        SendMessageW(app.pet_, WM_KEYDOWN, VK_ESCAPE, 0);
        require(!status().token && support() == test::ledgeId, "Esc retained preparation");
    }
    void failedFall() {
        list = test::scene(test::high);
        begin(425, 70);
        move(425, 70, 80, true);
        require(!support() && frame().has(PV_FLAG_AIRBORNE) && !frame().has(PV_FLAG_ROAM_AIR),
                "passive fall setup");
        list.fail();
        for (Time t = 0; t < 4000 && frame().has(PV_FLAG_AIRBORNE); t += 16) {
            tick(16);
            require(!support(), "failed passive sample reused a ledge");
        }
        require(app.testFailed_ && frame().y == test::room.bottom - frame().size &&
                !frame().has(PV_FLAG_AIRBORNE), "passive failure did not reach the floor");
    }
    void interruption(unsigned scenario) {
        test::crossAttempt(*this);
        if (scenario < 3) {
            constexpr UINT messages[]{WM_CAPTURECHANGED, WM_KILLFOCUS, WM_DPICHANGED};
            SendMessageW(app.pet_, messages[scenario], 0, 0);
            test::ledgeWait(*this, 600);
            require(!status().token && !frame().has(PV_FLAG_CROSS_AIR), "boundary did not retire jump");
            return;
        }
        if (scenario == 3) {
            const auto p = grip();
            pointer(WM_LBUTTONDOWN, p.x, p.y);
            require(app.gesture_.held() && !status().token, "new press retained preparation");
            cancelDrag();
            return;
        }
        test::ledgeWait(*this, 500);
        require(frame().has(PV_FLAG_CROSS_AIR), "expected airborne takeover");
        if (scenario == 4) {
            const auto p = grip();
            SendMessageW(app.pet_, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y));
            tick(16);
            require(frame().has(PV_FLAG_CROSS_AIR), "pointer fly-by dropped the pet");
            begin(400, 260);
            require(!status().token && frame().event == PV_EVT_DRAG_CATCH, "drag missed cross");
            cancelDrag();
        } else {
            const auto prior = reads();
            app.setSource(&Visibility::asleep, true);
            tick(30000);
            require(!delay() && reads() == prior && !status().token, "hidden crossing sampled or survived");
            list = {};
            app.setSource(&Visibility::asleep, false);
            require(!frame().has(PV_FLAG_CROSS_AIR) && frame().event != PV_EVT_CROSS_LAND,
                    "resume restored a cross ticket");
        }
    }
    void quiet() {
        test::atBank(*this, false);
        test::ledgeWait(*this, 800);
        app.testCaptureMs_ = 100;
        require(offer().token != 0, "100 ms capture refused");
        dismissOffer();
        app.testCaptureMs_ = 101;
        require(!offer().token && support() == test::ledgeId, "slow sample admitted or dropped support");
        dismissOffer();
        app.testCaptureMs_ = 0;
        app.testSignals_.notifications = QUNS_BUSY;
        test::ledgeWait(*this, 9000);
        require(support() == test::ledgeId && !offer().token, "quiet state allowed jump");
        dismissOffer();
        app.testSignals_.notifications = QUNS_ACCEPTS_NOTIFICATIONS;
        app.testSignals_.sessionKnown = false;
        require(!offer().token, "unknown session allowed jump");
        dismissOffer();
        app.testSignals_.sessionKnown = true;
        command(Command::Reduce);
        require(frame().reduced && !offer().token, "reduced enabled jump");
        dismissOffer();
        for (int i = 0; i < 80; ++i) {
            tick(200);
            require(frame().event < PV_EVT_LEDGE_HIDE && !status().token, "reduced ledge motion");
        }
        command(Command::Pause);
        require(frame().paused && !offer().token, "pause enabled jump");
        dismissOffer();
        checkPrivate();
    }

    struct Proof {
        unsigned api = 0, events = 0;
        std::set<int> sizes;
        std::vector<std::string> packs;
        std::array<test::LedgeChecks, 4> cases{};
        std::bitset<actionCount> actions;

        void report(std::ostream& out) const {
            const auto all = [&](bool test::LedgeChecks::*field) {
                return std::all_of(cases.begin(), cases.end(), [field](const auto& c) { return c.*field; });
            };
            const auto pose = [&](unsigned i) {
                return std::all_of(cases.begin(), cases.end(), [i](const auto& c) {
                    return c.poses[0].test(i) && c.poses[1].test(i);
                });
            };
            using C = test::LedgeChecks;
            require(api == 1 && events == 102 && sizes == std::set<int>{96,104} &&
                    packs == std::vector<std::string>{"starmoon","qingya"} &&
                    all(&C::jump) && all(&C::caught) && all(&C::menu) && all(&C::stale) &&
                    all(&C::protectedVisit) && all(&C::quiet) && all(&C::privacy),
                    "incomplete native ledge report");
            for (unsigned i = 0; i < 10; ++i) require(pose(i), "missing ledge facing");
            out << R"(,"ledge":{"api":)" << api << R"(,"events":)" << events
                << R"(,"sizes":[)" << *sizes.begin() << ',' << *sizes.rbegin()
                << R"(],"packs":[")" << packs[0] << R"(",")" << packs[1]
                << R"("],"fish":)" << pose(3) << R"(,"nap":)" << pose(4) << R"(,"nest":)" << pose(5)
                << R"(,"hide":)" << pose(0) << R"(,"reveal":)" << pose(1) << R"(,"balance":)" << pose(2)
                << R"(,"point":)" << pose(6) << R"(,"jump":)" << (all(&C::jump) && pose(7) && pose(8) && pose(9))
                << R"(,"catch":)" << all(&C::caught) << R"(,"menu":)" << all(&C::menu)
                << R"(,"stale":)" << all(&C::stale) << R"(,"protected":)" << all(&C::protectedVisit)
                << R"(,"quiet":)" << all(&C::quiet) << R"(,"privacy":)" << all(&C::privacy) << '}';
        }
    };

    static Proof run(const fs::path& profiles, const fs::path& output) {
        fs::create_directories(output);
        require(fs::is_empty(output), "nonempty ledge output");
        Proof proof;
        unsigned index = 0, files = 0;
        for (const auto& pack : bundledPacks) {
            Companion pet(executableDir() / pack.folder, pack.id);
            auto& core = pet.core;
            const bool isRain = utf8(core.text(PV_TEXT_ID)) == bundledPacks[1].id;
            proof.packs.push_back(utf8(pack.folder));
            proof.api = core.ledgeVersion();
            proof.events = test::eventCount([&](unsigned code) { return core.capability(code); });
            for (const int size : {96, 104}) {
                auto& result = proof.cases.at(index++);
                const auto fixture = [&](auto scenario, bool tiredPet = false) {
                    const auto resource = static_cast<WORD>((isRain ? 7 : 4) + (tiredPet ? 1 : 0));
                    test::fixedProfile(core, profiles / (L"ledge-" + std::to_wstring(++files) + L".sqlite3"), resource);
                    require(core.sync({1704099600000LL, 0}, 0) &&
                            !core.event(core.identity().epoch, size == 96 ? Command::Small : Command::Large),
                            "ledge fixture size");
                    App instance(core, pet.assets, true);
                    instance.testCalendar_ = {1704099600000LL, 0};
                    LedgeTest d(instance, output, isRain);
                    instance.start();
                    require(instance.ledge_.enabled() && instance.roamReady_ && d.frame().size == size,
                            "native ledge binding");
                    proof.sizes.insert(static_cast<int>(d.frame().size));
                    scenario(d);
                    if (instance.inMenu_) d.dismissOffer();
                    d.checkPrivate();
                    instance.check();
                };
                for (const bool left : {false, true}) {
                    for (const auto slot : {3u,4u,5u})
                        fixture([&](auto& d) { test::visit(d, result, left, slot); }, slot == 4);
                    for (const bool both : {false,true})
                        fixture([&](auto& d) { test::shelter(d, result, left, both); });
                    fixture([&](auto& d) { test::jump(d, result, left); });
                }
                for (const bool late : {false,true})
                    fixture([&](auto& d) { test::missedBank(d, result, late); });
                for (const auto change : test::denials) fixture([&](auto& d) { test::denial(d, change); });
                for (const auto gap : {299u,300u,400u,401u})
                    fixture([gap](auto& d) { test::bankAge(d, gap); });
                fixture([](auto& d) { d.staleMenu(); });
                fixture([](auto& d) { d.failedFall(); });
                for (unsigned i = 0; i < 6; ++i) fixture([i](auto& d) { d.interruption(i); });
                result.stale = true;
                fixture([](auto& d) { d.quiet(); });
                result.quiet = true;
                {
                    auto external = openPreview(executableDir() / pack.folder);
                    App instance(external->core, external->assets, true, true);
                    instance.start();
                    LedgeTest d(instance, output, isRain);
                    d.preview(size);
                    require(!instance.ledge_.enabled() && !instance.assets_.crossesWindows &&
                            !instance.testOpens_ && !instance.testPicks_ && !instance.testVerifies_ &&
                            !instance.testCross_ && !instance.testCorners_, "preview ledge access");
                    result.privacy = true;
                }
                proof.actions |= result.actions;
            }
        }
        return proof;
    }
};
