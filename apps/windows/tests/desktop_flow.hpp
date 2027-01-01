// Included by self_test.cpp. Use only our hidden HWNDs and fictional
// profiles. The live OS desktop, keyboard, speech idle source and IME
// are not inputs to this replay.
struct DesktopTest {
    using Action = PromptAction;
    static void doubleClick(App& app, PlayTest& input) {
        const auto hit = input.grip();
        for (int n = 0; n < 2; ++n) {
            input.pointer(WM_LBUTTONDOWN, hit.x, hit.y);
            input.pointer(WM_LBUTTONUP, hit.x, hit.y);
            app.testTime_ += 20;
        }
    }
    static void ask(App& app, PlayTest& input) {
        for (int i = 0; i < 3000; ++i) {
            app.testCalendar_.unixMs += 200;
            input.tick(200);
            const auto& s = app.desk_.state();
            require(!s.token && !app.deskPrompt_.window() && !app.prompt_.window() &&
                    !app.testSignals_.reads && !app.core_.proactive().options, "uninvited desktop dialogue");
            if (!(s.flags & PV_DESK_CONTEXT) || app.play_.active() || !app.desktopReady() ||
                app.frame_.has(PV_FLAG_AIRBORNE | PV_FLAG_TRANSITION) || app.desk_.hidden()) continue;
            doubleClick(app, input);
            require(!app.gesture_.waiting() && !app.gesture_.held() && !app.panel_.window() &&
                    !app.prompt_.window() && app.deskPrompt_.visible() &&
                    app.desk_.state().phase == PV_DESK_QUESTION, "unhandled context double click");
            return;
        }
        throw std::runtime_error("missing double click opportunity");
    }

    static void native(App& app, const fs::path& folder, bool rain, bool save,
                       std::ostream& layout, test::DeskEvidence& proof) {
        PlayTest input(app, folder, rain);
        SpeechEvidence unused;
        PromptTest controls{app, folder, unused, true};
        const auto before = GetFocus(); // this UI thread only
        require(!IsWindowVisible(app.pet_) && !before, "self-test focus precondition");
        auto risk = test::DeskCase<Core>::clear();
        risk.flags |= PV_DESK_RISK;
        require(!app.desk_.issue(app.core_, app.lastTick_, PV_DESK_SAMPLE, &risk), "hidden sample");
        app.frame_ = app.core_.step();
        app.readDesktop();
        app.render();
        app.syncDeskPrompt();
        const auto local = input.grip();
        const auto hit = MAKELPARAM(app.origin_.x + local.x, app.origin_.y + local.y);
        require(app.desk_.hidden() && !app.visibility_.mask() && !app.deskPrompt_.window() &&
                !app.prompt_.window() && !app.deskMark_ && !app.play_.cue.token &&
                SendMessageW(app.pet_, WM_NCHITTEST, 0, hit) == HTTRANSPARENT, "HIDE leaked input");
        input.pointer(WM_LBUTTONDOWN, local.x, local.y);
        require(!app.gesture_.held(), "HIDE accepted click");
        app.deskRefresh_ = true;
        input.tick(200);
        require(!app.desk_.hidden() && app.desk_.sampled(), "native sample failed to recover");

        std::vector<Ticket> tickets;
        const auto record = [&] {
            const auto& s = app.desk_.state();
            unsigned alias = 0;
            if (s.token) {
                require(app.deskPrompt_.ticket() == s.token, "stale prompt bound");
                controls.checkControls();
                if (std::find(tickets.begin(), tickets.end(), s.token) == tickets.end()) tickets.push_back(s.token);
                alias = static_cast<unsigned>(std::find(tickets.begin(), tickets.end(), s.token) -
                                              tickets.begin()) + 1;
            } else require(!app.deskPrompt_.window(), "dismissed buttons remain");
            const unsigned count = app.deskPrompt_.window() ?
                unsigned(controls.child(Action::Accept) != nullptr) +
                unsigned(controls.child(Action::Later) != nullptr) : 0u;
            proof.dialog.push_back({s.token ? s.phase : 0u, alias, count});
        };
        ask(app, input);
        record();
        const auto name = std::string(rain ? "qingya" : "star");
        if (save) {
            if (rain) layout << ',';
            controls.saveDesk(name + "-ask", layout);
        }
        PvDesktopInput old{};
        old.token = app.deskPrompt_.ticket();
        const auto button = controls.child(save ? Action::Accept : Action::Later);
        if (save) {
            SendMessageW(button, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 10));
            SendMessageW(button, WM_LBUTTONUP, 0, MAKELPARAM(10, 10));
        } else {
            MSG key{};
            key.hwnd = button;
            key.message = WM_KEYDOWN;
            key.wParam = VK_RETURN;
            require(app.deskPrompt_.translate(key), "unhandled context key");
        }
        app.check();
        record();
        if (save) {
            layout << ',';
            controls.saveDesk(name + "-reply", layout);
        }
        const auto reply = app.desk_.state().token;
        require(reply && reply != old.token && app.desk_.state().phase == PV_DESK_REPLY,
                "missing new dialogue token");
        proof.stale = app.desk_.issue(app.core_, app.lastTick_, PV_DESK_FIRST, &old);
        require(proof.stale == PV_PACK_REJECTED && app.desk_.state().token == reply, "old answer reused");
        record();
        app.resetDesktop();
        record();
        require(!GetFocus() && GetFocus() == before && !app.testSignals_.reads &&
                !app.prompt_.window() && !app.panel_.window(), "automatic focus transfer");
        proof.focus = true;

        ask(app, input);
        const auto stale = app.deskPrompt_.ticket();
        SendMessageW(controls.child(Action::Accept), WM_IME_STARTCOMPOSITION, 0, 0);
        app.check();
        require(!app.deskPrompt_.window() && !app.desk_.state().token, "IME left live options");
        app.deskAnswer(app.epoch_, stale, Action::Accept);
        require(!app.deskPrompt_.window() && !app.desk_.state().token, "late option reopened");
        ask(app, input);
        for (int i = 0; i < 300 && app.deskPrompt_.window(); ++i) input.tick(200);
        require(!app.deskPrompt_.window() && !app.desk_.state().token, "visible expired question");

        app.command(app.epoch_, Command::Find);
        app.testSignals_.deskAvailable = false;
        app.resetDesktop();
        doubleClick(app, input);
        require(app.panel_.view() == View::Chat && !app.deskPrompt_.window() &&
                !app.gesture_.waiting() && !app.gesture_.held() && !app.desk_.state().token,
                "double click without context lost original chat");
        app.dismiss();
        app.testSignals_.deskAvailable = true;
        PromptTest examples{app, folder, unused};
        JournalTest journal{app, input, examples, folder.parent_path() / "desktop-extra", name};
        journal.trip(save);
        journal.memory(save);
    }

    void report(std::ostream& out) const;
    unsigned api = 0, events = 0;
    std::array<test::DeskEvidence, 4> proofs{};
    std::vector<std::string> packs;
    std::set<int> sizes;

    void run(const fs::path& profiles, const fs::path& output) {
        const auto folder = output / "desktop";
        require(fs::create_directory(output / "desktop-extra"), "desktop evidence reused");
        require(fs::create_directory(folder), "desktop output reused");
        std::ofstream layout(folder / "layout.json");
        layout << R"({"scale":2,"lines":{)";
        std::size_t index = 0;
        for (const auto& pack : bundledPacks) {
            const bool rain = &pack == &bundledPacks[1];
            Companion pet(executableDir() / pack.folder, pack.id);
            auto& library = pet.core;
            api = library.desktopVersion();
            events = test::eventCount([&](unsigned code) { return library.capability(code); });
            packs.push_back(utf8(pack.folder));
            for (int size : {96, 104}) {
                auto& proof = proofs.at(index++);
                const auto prefix = packs.back() + "-desk-" + std::to_string(size);
                const WORD fixture = rain ? 6 : 3;
                const Monitor monitor{nullptr,{0,0,2400,1600},{192},{0,0,2400,1640}};
                constexpr Calendar clock{1704099600000LL,0};
                using Part = test::DeskPart;
                for (auto part : {Part::Safety, Part::Daily, Part::Move, Part::Gone, Part::Shrink,
                                  Part::Switch, Part::Stroke, Part::Repeat, Part::Dialogue, Part::Space}) {
                    const auto key = prefix + "-" + std::to_string(static_cast<unsigned>(part));
                    test::fixedProfile(library, profiles / (key + ".sqlite3"), fixture);
                    require(library.sync(clock, 0), "ordinary desk sync");
                    library.bounds(monitor);
                    test::DeskCase<Core> trial(library, size, proof);
                    trial.part(part);
                    sizes.insert(static_cast<int>(trial.frame.size));
                    library.close();
                }
                const auto replay = [&](const char* key, Time elapsed, auto body) {
                    const auto file = profiles / (prefix + "-" + key + ".sqlite3");
                    if (!elapsed && std::string(key) == "other") {
                        require(!fs::exists(file), "reused sibling profile");
                        library.open(file, PV_OPEN_SINGLE);
                        require(library.sync(clock, 0) && !library.namePet(0, false, L"小星团"),
                                "second isolated individual");
                    } else if (!elapsed) test::fixedProfile(library, file, fixture);
                    else {
                        require(fs::is_regular_file(file), "missing restart file");
                        library.open(file, PV_OPEN_SINGLE);
                    }
                    require(library.sync({clock.unixMs + elapsed,0}, 0), "journal clock");
                    library.bounds(monitor);
                    test::DeskCase<Core> trial(library, size, proof);
                    body(trial);
                    library.close();
                };
                test::journeys(replay, proof);
                test::memories(replay, proof);
                test::fixedProfile(library, profiles / (prefix + "-ui.sqlite3"), fixture);
                require(library.sync(clock, 0) &&
                        !library.event(library.identity().epoch, size == 96 ? Command::Small : Command::Large),
                        "native desktop preferences");
                {
                    App app(library, pet.assets, true);
                    app.testCalendar_ = clock;
                    app.testSignals_.deskAvailable = true;
                    app.screen_ = monitor;
                    app.start();
                    app.command(app.epoch_, Command::Find);
                    require(app.frame_.size == size, "native desk size");
                    native(app, folder, rain, size == 104, layout, proof);
                    app.quit();
                    require(app.exitSaved_, "native desk shutdown");
                }
                library.close();
            }
        }
        layout << "}}";
        layout.close();
        require(layout.good(), "partial desktop layout");
    }
};
