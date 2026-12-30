// Included by self_test.cpp. The HWNDs remain hidden. Exercise the real
// window procedure, capture cancellation, scheduling and premultiplied DIBs.
struct GroundPlayTest : LedgeTest {
    using LedgeTest::LedgeTest;
    static constexpr Awake start = 0xffff3900ULL;
    bool recording = false;
    unsigned seed = 0;

    PvCompanionState game() const { return app.play_.state(app.core_); }
    Ticket cue() const { return app.play_.cue.token; }
    Ticket claim() const { return app.play_.press.ticket; }
    bool rejected(Ticket ticket) const { return app.core_.commit(ticket) == PV_PACK_REJECTED; }
    Point center() const { return test::chest(frame(), app.sprite_.width()); }
    void elapse(Time dt) {
        app.testTime_ += dt;
        app.testCalendar_.unixMs += dt;
    }
    void tick(Time dt) {
        app.testCalendar_.unixMs += dt;
        PlayTest::tick(dt);
        if (offering(game().phase) || listening(game().phase))
            require(delay() && delay() <= 50, "native offer fell asleep");
    }
    void wake(Time dt) { tick(dt); }
    void down() { const auto p = center(); pointer(WM_LBUTTONDOWN, p.x, p.y); }
    void up() { const auto p = center(); pointer(WM_LBUTTONUP, p.x, p.y); }
    void message(UINT msg, WPARAM wp = 0, LPARAM lp = 0) {
        SendMessageW(app.pet_, msg, wp, lp);
        app.check();
    }
    void watch(unsigned index) {
        const auto p = grip();
        if (index == 1) message(WM_MOUSELEAVE);
        message(WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y));
        require(app.body_.inside() && !app.hover_.inside() && !app.roamReady_ &&
                !frame().has(PV_FLAG_HOVER_PENDING | PV_FLAG_HOVER_GREETING), "hover stole demo");
    }

    void record(const char* label) const {
        if (!recording) return;
        const auto s = game();
        const auto& f = frame();
        const int n = app.sprite_.width();
        const auto dpi = app.screen_.scale.dpi;
        const auto name = std::string(rain ? "qingya-" : "star-") + label + (f.facing_left ? "-left" : "-right");
        const auto extra = folder / L"companion-extra";
        const auto file = extra / (name + "-" + std::to_string(static_cast<int>(f.size)) +
                                   "-" + std::to_string(dpi) + ".png");
        require(n == app.screen_.scale.pixels(f.size) && !IsWindowVisible(app.pet_) &&
                !app.chain_.visible() && !app.prompt_.window() && !app.blow_.window() &&
                !app.drum_.window(), "overlapping host play");
        std::vector<Pixel> raster(static_cast<std::size_t>(n * n));
        rasterize(app.assets_.atlas, f.physical, raster.data(), n, f.facing_left != 0, false);
        require(!std::memcmp(raster.data(), app.sprite_.pixels(), raster.size() * sizeof(Pixel)),
                "cue modified input DIB");
        Surface combined(n, n);
        std::copy(raster.begin(), raster.end(), combined.pixels());
        if (cue()) {
            const auto layer = app.cueWindow_;
            constexpr LONG_PTR styles = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW;
            const auto p = center();
            const auto hit = MAKELPARAM(app.origin_.x + p.x, app.origin_.y + p.y);
            require(layer && !IsWindowVisible(layer) && GetWindow(layer, GW_OWNER) == app.pet_ &&
                    (GetWindowLongPtrW(layer, GWL_EXSTYLE) & styles) == styles &&
                    SendMessageW(layer, WM_NCHITTEST, 0, hit) == HTTRANSPARENT &&
                    SendMessageW(layer, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE &&
                    SendMessageW(app.pet_, WM_NCHITTEST, 0, hit) == HTCLIENT &&
                    SendMessageW(app.pet_, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE &&
                    SendMessageW(app.pet_, WM_NCHITTEST, 0, MAKELPARAM(app.origin_.x, app.origin_.y)) == HTTRANSPARENT &&
                    app.cueArt_.width() == n && app.cueArt_.height() == n, "cue took activation or hit");
            const companion_art::Body body{n, f.size, f.facing_left != 0};
            unsigned ink = 0;
            for (int i = 0; i < n * n; ++i) {
                const auto mark = app.cueArt_.pixels()[i];
                if (!mark.a) continue;
                ++ink;
                require(mark.premultiplied() && raster[i].a >= 8 && body.inside({i % n, i / n}),
                        "cue outside supported circle");
                combined.pixels()[i] = chain_art::over(mark, raster[i]);
            }
            require(ink > 20 && s.token == cue() && f.event == PV_EVT_POSE_BASE, "blank or stale cue");
        }
        if (fs::exists(file)) return;
        savePng(combined, file, true, rain);
        if (cue() && f.size == 104 && dpi == 96) {
            const auto main = folder / L"companion" / (name + ".png");
            require(fs::copy_file(file, main), "duplicate companion image");
        }
        std::ofstream trace(extra / L"frames.csv", std::ios::app);
        trace << utf8(file.filename().wstring()) << ',' << seed << ',' << app.screen_.work.width()
              << ',' << f.size << ',' << dpi << ',' << n << ',' << app.testTime_ - start << ',' << f.event
              << ',' << f.physical << ',' << f.facing_left << ',' << support() << ',' << s.phase << ','
              << s.left_ms << ',' << s.count << ',' << verifies() << ',' << app.testLimits_.doubleMs << '\n';
        require(trace.good(), "companion evidence log");
    }

    void ordinaryPress(Point p) {
        pointer(WM_LBUTTONDOWN, p.x, p.y);
        require(!claim() && !cue() && !game().token && !status().token &&
                app.gesture_.held() && app.gesture_.ticket(), "ordinary displayed press lost");
        pointer(WM_LBUTTONUP, p.x, p.y);
        elapse(app.testLimits_.doubleMs + 1);
        message(WM_TIMER, app.timerId(clickTimer));
        require(!app.gesture_.waiting() && !app.gesture_.ticket(), "ordinary click not delivered");
    }
    void crossInput(bool ready, bool catchAir) {
        test::reachPoint(*this, true);
        if (ready || catchAir) test::verifyBank(*this, true);
        if (catchAir) {
            test::verifyBank(*this, false);
            const auto p = grip();
            message(WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y));
            tick(16);
            require(frame().has(PV_FLAG_CROSS_AIR), "fly-by dropped autonomous flight");
            begin(400, 260);
            require(frame().event == PV_EVT_DRAG_CATCH && !status().token, "catch missed autonomous flight");
            move(400, 260, 80, true);
            for (Time t = 0; frame().has(PV_FLAG_AIRBORNE) && t < 3000;) t += test::wake(*this);
            require(!frame().has(PV_FLAG_CROSS_AIR) && life().quiet_left_ms, "manual drop not protected");
        } else {
            ordinaryPress(grip());
            require(frame().event == PV_EVT_TOUCH_PAT && !app.chain_.visible() &&
                    !frame().has(PV_FLAG_CROSS_AIR), "preflight invented a part or launched");
        }
    }
    void demoInput(unsigned beat, bool hard) {
        test::firstShow(*this, true, true);
        if (beat == 1) test::ledgeWait(*this, 420);
        if (beat == 2) test::ledgeWait(*this, game().left_ms - 1);
        require(game().count == beat + 1 && !cue(), "missed intended demonstration beat");
        watch(beat);
        if (hard) {
            message(WM_KILLFOCUS);
            tick(1200);
            require(!game().token && !cue() && !life().reward_left_ms, "interrupted demo invited");
        } else {
            ordinaryPress(grip());
            require(!game().token && !cue() && !app.gesture_.waiting(), "demo press became a join");
        }
    }
    void slip() {
        test::reachOffer(*this, true, true);
        test::joinOffer(*this, true, 0, 30, 500);
        const auto before = game();
        const companion_art::Body body{app.sprite_.width(), frame().size, frame().facing_left != 0};
        auto p = center();
        while (body.inside({p.x + 1, p.y})) ++p.x;
        pointer(WM_LBUTTONDOWN, p.x, p.y);
        const auto ticket = claim();
        pointer(WM_MOUSEMOVE, p.x + 1, p.y);
        require(ticket && app.play_.press.leftCircle && !app.gesture_.dragging(), "slip dragged the pet");
        elapse(20);
        pointer(WM_LBUTTONUP, p.x, p.y);
        require(game().token == before.token && !game().count && game().left_ms == before.left_ms - 20 &&
                !claim() && rejected(ticket) && !app.gesture_.waiting() && !life().reward_left_ms,
                "outside move counted, queued a click or changed the deadline");
    }
    void doubleClick(bool rhythm, bool outside) {
        test::reachOffer(*this, rhythm, true);
        if (outside) test::joinOffer(*this, true, 0, 10, app.testLimits_.doubleMs);
        const auto p = outside ? grip() : center();
        pointer(WM_LBUTTONDOWN, p.x, p.y);
        require(outside ? !claim() : claim() != 0, "wrong double-click origin");
        pointer(WM_LBUTTONUP, p.x, p.y);
        elapse(app.testLimits_.doubleMs);
        pointer(WM_LBUTTONDOWN, p.x + 2, p.y);
        require(app.gesture_.second() && !claim() && !game().token && !cue(), "double-click stolen");
        pointer(WM_LBUTTONUP, p.x + 2, p.y);
        require(app.panel_.view() == View::Chat && !life().reward_left_ms, "double-click failed to open chat");
    }
    void drag(bool rhythm) {
        test::reachOffer(*this, rhythm, true);
        if (rhythm) test::joinOffer(*this, true, 0, 10, app.testLimits_.doubleMs);
        down();
        const auto p = center();
        const auto ticket = claim();
        pointer(WM_MOUSEMOVE, p.x + 3, p.y);
        require(ticket && ticket == claim() && !app.gesture_.dragging(), "premature drag");
        pointer(WM_MOUSEMOVE, p.x + 4, p.y);
        require(app.gesture_.dragging() && frame().has(PV_FLAG_HELD) && !claim() && !cue() &&
                !game().token && rejected(ticket) && !life().reward_left_ms, "drag lost to play");
        cancelDrag();
    }

    struct Proof {
        unsigned api = 0, events = 0;
        std::set<int> sizes;
        std::vector<std::string> packs;
        std::bitset<4> trip, pat, caught, lift, pop, demo, listen, replay, chat, drag;
        std::bitset<4> timing, stale, interrupt, exclusive, capability, mirror, privacy, reduced;
        void report(std::ostream& out) const {
            require(api == 1 && events == 102 && sizes == std::set<int>{96,104} &&
                    packs == std::vector<std::string>{"starmoon","qingya"} && trip.all() && pat.all() &&
                    caught.all() && lift.all() && pop.all() && demo.all() && listen.all() && replay.all() &&
                    chat.all() && drag.all() && timing.all() && stale.all() && interrupt.all() &&
                    exclusive.all() && capability.all() && mirror.all() && privacy.all() && reduced.all(),
                    "incomplete native companion coverage");
            out << R"(,"companion":{"api":)" << api << R"(,"events":)" << events
                << R"(,"sizes":[)" << *sizes.begin() << ',' << *sizes.rbegin()
                << R"(],"packs":[")" << packs[0] << R"(",")" << packs[1]
                << R"("],"autonomous":)" << (trip.all() && demo.all() && pop.all())
                << R"(,"cross":)" << trip.all() << R"(,"return":)" << trip.all()
                << R"(,"pat":)" << pat.all() << R"(,"catch":)" << caught.all()
                << R"(,"lift":)" << lift.all() << R"(,"pop":)" << pop.all()
                << R"(,"demo":)" << demo.all() << R"(,"listen":)" << listen.all()
                << R"(,"replay":)" << replay.all() << R"(,"double":)" << chat.all()
                << R"(,"drag":)" << drag.all() << R"(,"timing":)" << timing.all()
                << R"(,"stale":)" << stale.all() << R"(,"interrupt":)" << interrupt.all()
                << R"(,"exclusive":)" << exclusive.all() << R"(,"capability":)" << capability.all()
                << R"(,"mirror":)" << mirror.all() << R"(,"privacy":)" << privacy.all()
                << R"(,"reduced":)" << reduced.all() << '}';
        }
    };
    static Proof run(const fs::path& profiles, const fs::path& output);
};

GroundPlayTest::Proof GroundPlayTest::run(const fs::path& profiles, const fs::path& output) {
    const auto extra = output / L"companion-extra";
    require(fs::create_directory(output / L"companion") && fs::create_directory(extra), "companion evidence directory");
    std::ofstream(extra / L"frames.csv") << "file,seed,width,size,dpi,pixels,awake_ms,event,physical,left,"
                                           "support,phase,left_ms,count,verifies,double_ms\n";
    std::ofstream trace(extra / L"inputs.log");
    trace << "Fictional SINGLE. T=1704099600000 offset=0 mood=85 energy=90 play=12. "
             "OFFER down D-1 including 80ms debt, UP +600. LISTEN UP +240/+540/+860, "
             "holds 30/40/60 right and 90/100/120 left. No menu for arrival.\n";
    Proof proof;
    unsigned index = 0, files = 0;
    for (const auto& pack : bundledPacks) {
        Companion pet(executableDir() / pack.folder, pack.id);
        auto& core = pet.core;
        const bool wet = utf8(core.text(PV_TEXT_ID)) == bundledPacks[1].id;
        proof.packs.push_back(utf8(pack.folder));
        proof.api = core.companionVersion();
        proof.events = test::eventCount([&](unsigned event) { return core.capability(event); });
        for (const int size : {96, 104}) {
            const auto fixture = [&](const char* label, bool rhythm, auto scenario,
                                     int width = 1000, Time ms = 500, unsigned dpi = 96) {
                trace << label << ' ' << utf8(pack.folder) << ' ' << size << " width=" << width <<
                         " dpi=" << dpi << " double=" << ms << " seed=" << (rhythm ? 15 : 4) << std::endl;
                const auto source = static_cast<WORD>((wet ? 11 : 9) + (rhythm ? 1 : 0));
                const auto file = profiles / (L"ground-" + std::to_wstring(++files) + L".sqlite3");
                test::fixedProfile(core, file, source);
                require(core.sync({1704099600000LL, 0}, 0) &&
                        !core.event(core.identity().epoch, size == 96 ? Command::Small : Command::Large),
                        "companion initial size");
                App instance(core, pet.assets, true);
                instance.testTime_ = start;
                instance.testCalendar_ = {1704099600000LL, 0};
                instance.testLimits_.doubleMs = ms;
                const Scale scale{dpi};
                instance.screen_ = {nullptr, {0,0,scale.pixels(width),scale.pixels(720)}, scale,
                                     {0,0,scale.pixels(width),scale.pixels(760)}};
                GroundPlayTest d(instance, output, wet);
                d.seed = rhythm ? 15u : 4u;
                instance.start();
                const auto valid = ms > 0 && ms <= 2000;
                require(d.frame().size == size && d.life().mood == 85 && d.life().energy == 90 &&
                        d.life().play_habit == 12 && !d.life().quiet_left_ms && d.game().enabled == (valid ? 7u : 1u) &&
                        !d.game().token && !d.cue() && !d.claim() && !instance.cueWindow_ &&
                        instance.assets_.tips.enabled == d.game().enabled,
                        "unexpected capabilities, profile or resumed game");
                scenario(d);
                d.checkPrivate();
                proof.sizes.insert(static_cast<int>(d.frame().size));
                instance.check();
                instance.quit();
                instance.check();
                require(instance.exitSaved_, "ground play exit");
                trace << "PASS\n";
            };
            for (const bool left : {false, true}) {
                fixture("return", false, [&](auto& d) {
                    d.recording = true;
                    test::automaticTrip(d, left);
                    if (left && size == 104) {
                        d.command(Command::Help);
                        test::saveGuide(d.app.panel_, d.app.assets_.tips, extra, wet ? "qingya" : "star");
                        d.command(Command::Dismiss);
                    }
                });
                for (const bool rhythm : {false, true}) for (const bool join : {false, true}) {
                    fixture(join ? "join" : "alone", rhythm, [&](auto& d) {
                        d.recording = true;
                        test::bodyShow(d, rhythm, left, join, 500, join);
                    }, left ? 1000 : 400);
                }
            }
            proof.trip.set(index);
            proof.lift.set(index);
            proof.pop.set(index);
            proof.demo.set(index);
            proof.listen.set(index);
            proof.replay.set(index);
            proof.mirror.set(index);
            proof.exclusive.set(index);
            for (const bool ready : {false, true})
                fixture("preflight pat", false, [ready](auto& d) { d.crossInput(ready, false); });
            fixture("BUSY before preflight pat", false, [](auto& d) {
                test::reachPoint(d, true);
                require(d.app.setRoam(false) && !d.status().token && d.frame().event == PV_EVT_CROSS_POINT,
                        "BUSY did not revoke the planned flight");
                d.ordinaryPress(d.grip());
                require(d.frame().event == PV_EVT_TOUCH_PAT && !d.app.chain_.visible(), "old POINT lost pat");
            });
            if (size == 104) for (bool point : {true, false}) {
                for (Time cost : {100u, 101u}) {
                    fixture(point ? "POINT capture" : "READY capture", false, [=](auto& d) {
                        test::lastSurvey(d, point, 0, false, cost == 100, [&] {
                            d.app.testCaptureMs_ = cost;
                        });
                    });
                }
                for (Time late : {0u, 150u, 151u}) {
                    fixture(point ? "POINT verify" : "READY verify", false, [=](auto& d) {
                        test::lastSurvey(d, point, late, late == 0, late == 150, [] {});
                    });
                }
            }
            proof.pat.set(index);
            fixture("catch", false, [](auto& d) { d.crossInput(true, true); });
            proof.caught.set(index);

            const bool rhythmCase = size == 104;
            for (const auto ms : {200u, 500u, 900u}) {
                fixture("double", rhythmCase, [=](auto& d) { d.doubleClick(rhythmCase, false); }, 1000, ms);
                fixture("outside circle", true, [](auto& d) { d.doubleClick(true, true); }, 1000, ms);
            }
            proof.chat.set(index);
            fixture("threshold drag", rhythmCase, [=](auto& d) { d.drag(rhythmCase); });
            proof.drag.set(index);
            fixture("DPI and debt 100", rhythmCase, [=](auto& d) {
                test::reachOffer(d, rhythmCase, true);
                d.recording = true;
                test::ledgeWait(d, 1000);
                d.record(rhythmCase ? "invite" : "bubble");
                test::joinOffer(d, rhythmCase, 100, 600, 900);
                if (rhythmCase) test::threeBeats(d, false);
            }, 1000, 900, wet ? 144u : 120u);
            for (unsigned order = 0; order < 3; ++order) {
                fixture("long or missing up", rhythmCase, [=](auto& d) {
                    test::reachOffer(d, rhythmCase, true);
                    d.down();
                    const auto ticket = d.claim();
                    require(ticket && d.delay() && d.delay() <= 601, "long press not scheduled");
                    if (!order) {
                        d.elapse(601);
                        d.up();
                    } else {
                        test::ledgeWait(d, 600);
                        require(d.claim() == ticket && d.delay() == 1, "premature 600ms cancellation");
                        d.tick(1);
                        if (order == 1) d.up();
                        else {
                            const auto t = d.app.lastTick_;
                            d.tick(3000);
                            require(d.app.lastTick_ == t + 3000 && d.app.discardedPlay_, "lost UP stopped time");
                            const auto p = d.center();
                            d.pointer(WM_MOUSEMOVE, p.x + 5, p.y);
                            require(d.app.gesture_.dragging(), "expired hold lost drag");
                            d.cancelDrag();
                        }
                    }
                    require(!d.game().token && !d.claim() && !d.cue() && d.rejected(ticket) &&
                            !d.app.gesture_.waiting() && !d.life().reward_left_ms, "expired input resurrected");
                });
            }
            for (const auto gap : {1500u, 1501u, 1900u, 3000u}) {
                fixture("release boundary", true, [=](auto& d) {
                    test::reachOffer(d, true, true);
                    test::joinOffer(d, true, 0, 20, 500);
                    if (gap == 3000) test::beat(d, gap, 1);
                    else {
                        test::beat(d, 240, 80);
                        test::beat(d, gap, gap - 1400);
                    }
                    require((gap == 1500 ? d.game().count == 2 && d.cue() : !d.game().token && !d.cue()) &&
                            !d.life().reward_left_ms && !d.app.gesture_.waiting(), "held beat incorrectly counted");
                });
            }
            fixture("listen slip", true, [](auto& d) { d.slip(); });
            fixture("2999 179 180 1500 4999 5000", true, [](auto& d) { test::edgeBeats(d); });
            if (size == 96) for (unsigned beat = 0; beat < 3; ++beat) for (bool hard : {false, true})
                fixture(hard ? "interrupt demo" : "press demo", true, [=](auto& d) { d.demoInput(beat, hard); });
            proof.timing.set(index);
            for (unsigned failed = 0; failed < 3; ++failed) {
                fixture("ordinary stale", rhythmCase, [=](auto& d) {
                    test::reachOffer(d, rhythmCase, true);
                    if (failed == 0) {
                        test::ledgeWait(d, d.game().left_ms - 50);
                        d.elapse(50);
                    } else if (failed == 1) d.elapse(101);
                    else d.app.testMessage_ = d.app.play_.cue.presented - 1;
                    d.ordinaryPress(d.grip());
                    require(!d.game().token && !d.cue(), "late offer renewed");
                });
            }
            fixture("stale move/up and timer", rhythmCase, [=](auto& d) {
                test::reachOffer(d, rhythmCase, true);
                d.down();
                const auto ticket = d.claim();
                const auto p = d.center();
                d.app.testMessage_ = d.app.play_.press.message - 1;
                d.pointer(WM_MOUSEMOVE, p.x + 5, p.y);
                d.pointer(WM_LBUTTONUP, p.x + 5, p.y);
                d.app.testMessage_.reset();
                d.message(WM_TIMER, d.app.timerId(clickTimer));
                require(ticket && ticket == d.claim() && d.app.gesture_.held() &&
                        !d.app.gesture_.dragging(), "stale release affected a new ticket");
                d.up();
                d.elapse(499);
                d.message(WM_TIMER, d.app.timerId(clickTimer));
                require(d.claim() == ticket && d.app.gesture_.waiting(), "old timer stole a new ticket");
                d.tick(1);
                require(!d.claim() && d.rejected(ticket) && d.game().phase ==
                        (rhythmCase ? PV_COMPANION_PHASE_RHYTHM_LISTEN : PV_COMPANION_PHASE_BUBBLE_LIFT),
                        "fresh up not accepted after stale release");
            });
            proof.stale.set(index);
            for (unsigned mode = 0; mode < 8; ++mode) {
                fixture("hard interruption", rhythmCase, [=](auto& d) {
                    test::reachOffer(d, rhythmCase, true);
                    d.down();
                    const auto ticket = d.claim();
                    require(ticket != 0, "no ticket before interruption");
                    switch (mode) {
                    case 0: d.message(WM_CAPTURECHANGED); break;
                    case 1: d.message(WM_DISPLAYCHANGE); break;
                    case 2: d.message(WM_DPICHANGED); break;
                    case 3: d.message(WM_KILLFOCUS); break;
                    case 4: d.app.testSignals_.notifications = QUNS_BUSY; d.tick(5); break;
                    case 5: d.app.setSource(&Visibility::asleep, true); d.app.setSource(&Visibility::asleep, false); break;
                    case 6: d.app.testLimits_.doubleMs = 2001; d.tick(5); break;
                    default:
                        require(!d.offer().token && !d.claim() && !d.cue(), "menu did not interrupt play");
                        d.dismissOffer();
                        break;
                    }
                    d.up();
                    require(!d.game().token && !d.claim() && !d.cue() && d.rejected(ticket) &&
                            !d.app.gesture_.waiting() && !d.life().reward_left_ms, "interrupted play survived");
                });
            }
            proof.interrupt.set(index);
            fixture("invalid system interval", false, [](auto& d) {
                require(d.game().enabled == PV_COMPANION_CROSS, "bad double time enabled ground play");
            }, 1000, wet ? 0u : 2001u);
            proof.capability.set(index);
            fixture("reduced", rhythmCase, [](auto& d) {
                d.command(Command::Reduce);
                for (int i = 0; i < 120; ++i) {
                    d.tick(1000);
                    require(d.frame().reduced && !d.game().token && !d.cue() && !d.status().token, "reduced gameplay");
                }
            });
            proof.reduced.set(index);
            proof.privacy.set(index);
            ++index;
        }
    }
    require(trace.good(), "companion input evidence");
    return proof;
}
