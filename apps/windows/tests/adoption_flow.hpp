// Exercise the real product entry with fictional paths and synthetic display
// signals. LOCAL evidence (including menu_switch) is collected separately.
struct AdoptionTest {
    fs::path root, profiles, evidence;
    unsigned mode = 0;
    std::array<std::string, 2> packs{};
    bool initialEmpty = false, cancelClean = false, canRepick = false, keyboard = false;
    unsigned defaults = 0, custom = 0, reopened = 0, preferences = 0, singleOnly = 0;
    unsigned wrongPack = 0, previews = 0, silent = 0;

    static HWND control(const Welcome& page, int id) {
        if (page.fault_) std::rethrow_exception(page.fault_);
        auto child = page.child(id);
        require(child && !IsWindowVisible(page.window_), "expected hidden welcome control");
        return child;
    }

    static void click(Welcome& page, int id) {
        SendMessageW(control(page, id), BM_CLICK, 0, 0);
        if (page.fault_) std::rethrow_exception(page.fault_);
    }

    static void key(Welcome& page, HWND target, WPARAM code, bool reverse = false) {
        MSG message{};
        message.hwnd = target;
        message.message = WM_KEYDOWN;
        message.wParam = code;
        require(page.translate(message, reverse), "welcome keyboard navigation");
        if (page.fault_) std::rethrow_exception(page.fault_);
    }

    void drawings() {
        const auto file = profiles / L"初遇.sqlite3";
        Welcome page(root, file, true);
        page.begin();
        const auto confirm = control(page, Welcome::Confirm);
        require(page.shown_ && !page.ready_ && !page.done_ && page.choice_ < 0 &&
                !IsWindowEnabled(confirm) && test::caption(confirm) == L"确认领养" &&
                !fs::exists(file), "initial choice or storage");
        const auto capture = [&](const wchar_t* name) {
            saveWindow(page.window_, evidence / name);
            if (page.fault_) std::rethrow_exception(page.fault_);
        };
        key(page, page.window_, VK_RETURN);
        key(page, page.edit_, VK_RETURN);
        click(page, Welcome::Confirm);
        SendMessageW(page.window_, WM_COMMAND, MAKEWPARAM(Welcome::Confirm, BN_CLICKED),
                     reinterpret_cast<LPARAM>(confirm));
        initialEmpty = !page.done_ && page.choice_ < 0 && !fs::exists(file);
        require(initialEmpty, "unselected welcome submitted");
        page.screen_ = {nullptr, {-1440, -1200, 0, 0}, {192}};
        page.position();
        capture(L"welcome.png");
        click(page, Welcome::Star);
        require(page.choice_ == 0 && IsWindowEnabled(confirm) && test::caption(confirm) == L"领养星月",
                "starmoon selection");
        capture(L"starmoon.png");
        click(page, Welcome::Rain);
        require(page.choice_ == 1 && test::caption(confirm) == L"领养晴芽", "qingya selection");
        capture(L"qingya.png");
        page.screen_ = {nullptr, {0, 0, 656, 832}, {192}};
        page.position();
        require(page.compact_, "missing narrow layout");
        capture(L"compact.png");
        page.screen_ = {nullptr, {0, 0, 330, 426}, {96}};
        page.position();
        require(page.compact_ && page.scale_.dpi == 96, "missing narrow 96 DPI layout");
        capture(L"extra/compact96.png");
        key(page, page.edit_, VK_ESCAPE);
        cancelClean = page.done_ && !page.ready_ && !fs::exists(file);
        require(cancelClean, "cancel created a profile");
    }

    static void layout(Welcome& page) {
        auto mask = CreateRectRgn(0, 0, 0, 0);
        require(mask && GetWindowRgn(page.window_, mask) != ERROR, "welcome outline");
        std::vector<RECT> bounds;
        for (int code = Welcome::Star; code <= Welcome::Cancel; ++code) {
            auto item = control(page, code);
            RECT box{};
            require(GetWindowRect(item, &box) && box.right > box.left && box.bottom > box.top,
                    "empty welcome control");
            MapWindowPoints(nullptr, page.window_, reinterpret_cast<POINT*>(&box), 2);
            require(PtInRegion(mask, box.left + 3, box.top + 3) &&
                    PtInRegion(mask, box.right - 3, box.bottom - 3), "clipped welcome control");
            if (code != Welcome::NameLabel)
                require(GetWindowLongPtrW(item, GWL_STYLE) & WS_TABSTOP, "missing welcome Tab stop");
            for (const auto& other : bounds) {
                RECT shared{};
                require(!IntersectRect(&shared, &box, &other), "overlapping welcome controls");
            }
            bounds.push_back(box);
        }
        DeleteObject(mask);
    }

    void input() {
        const auto file = profiles / L"按键.sqlite3";
        Welcome page(root, file, true);
        page.begin();
        auto edit = page.edit_;
        const auto star = control(page, Welcome::Star), rain = control(page, Welcome::Rain);
        require(test::caption(GetWindow(edit, GW_HWNDPREV)) == L"昵称（选填）" &&
                test::caption(star).find(L"星月龙猫") == 0 && test::caption(rain).find(L"晴芽") == 0,
                "missing accessible welcome names");
        key(page, edit, VK_TAB);
        require(page.focused_ == page.child(Welcome::Cancel), "Tab reached disabled confirmation");
        key(page, page.focused_, VK_TAB, true);
        require(page.focused_ == edit, "Shift+Tab skipped nickname");
        key(page, edit, VK_TAB, true);
        require(page.focused_ == rain && page.choice_ < 0, "focus picked a companion");
        key(page, rain, VK_LEFT);
        require(page.focused_ == star && page.choice_ < 0, "left arrow submitted choice");
        key(page, star, VK_SPACE);
        require(page.choice_ == 0 && !page.done_ && test::caption(star).find(L"已选中") != std::wstring::npos,
                "space did not select exactly once");
        require(SetWindowTextW(edit, L"一颗星") != FALSE, "cannot type a nickname");
        key(page, star, VK_RIGHT);
        require(page.keyboard_ && page.focused_ == rain && page.choice_ == 0 &&
                test::caption(star).find(L"已选中") != std::wstring::npos &&
                test::caption(rain).find(L"未选中") != std::wstring::npos &&
                test::caption(page.child(Welcome::Confirm)) == L"领养星月" && !fs::exists(file),
                "right arrow changed selection or hid keyboard focus");
        saveWindow(page.window_, evidence / L"extra/focus.png");
        key(page, rain, VK_RETURN);
        canRepick = page.choice_ == 1 && page.nickname() == L"一颗星" && !page.done_ &&
                    page.cue().find(L"晴芽") != std::wstring::npos && !fs::exists(file);
        require(canRepick, "repick lost nickname or adopted");
        MSG message{};
        message.hwnd = edit;
        message.message = WM_KEYDOWN;
        for (const auto code : {VK_SPACE, VK_LEFT, VK_RIGHT}) {
            message.wParam = static_cast<WPARAM>(code);
            require(!page.translate(message, false), "stole edit navigation");
        }
        SendMessageW(edit, WM_IME_STARTCOMPOSITION, 0, 0);
        for (const auto code : {VK_ESCAPE, VK_RETURN, VK_TAB}) {
            message.wParam = static_cast<WPARAM>(code);
            require(!page.translate(message, false), "stole IME composition");
        }
        click(page, Welcome::Confirm);
        SendMessageW(edit, WM_IME_ENDCOMPOSITION, 0, 0);
        message.wParam = VK_RETURN;
        message.lParam = 1L << 30;
        require(page.translate(message, false) && !page.done_ && !fs::exists(file),
                "composition or repeat committed a nickname");
        const std::wstring invalid(25, L'月');
        SetWindowTextW(edit, invalid.c_str());
        key(page, edit, VK_RETURN);
        require(page.error_ && page.nickname() == invalid && !fs::exists(file), "invalid nickname accepted");
        for (const unsigned dpi : {96u, 144u, 192u}) {
            page.screen_ = {nullptr, {-1440, -1200, 0, 0}, {dpi}};
            page.position();
            layout(page);
            require(page.scale_.dpi == dpi && !page.compact_ && page.choice_ == 1 &&
                    page.nickname() == invalid && page.error_, "lost input on DPI change");
        }
        page.screen_ = {nullptr, {-330, -426, 0, 0}, {96}};
        page.position();
        layout(page);
        click(page, Welcome::Cancel);
        keyboard = page.done_ && !page.ready_ && !fs::exists(file);
        require(keyboard, "close button committed a nickname");
    }

    void quiet() {
        const auto file = profiles / L"静默.sqlite3";
        Welcome page(root, file, true);
        page.testForeground_ = {page.screen_.bounds, true, false, false, true};
        page.begin();
        auto signal = [&](UINT message, WPARAM value = 0) {
            SendMessageW(page.window_, message, value, 0);
            if (page.fault_) std::rethrow_exception(page.fault_);
        };
        signal(restoreMessage);
        click(page, Welcome::Star);
        require(!page.shown_ && !page.done_ && page.choice_ < 0 && !fs::exists(file),
                "fullscreen startup took input");
        signal(WM_WTSSESSION_CHANGE, WTS_SESSION_LOCK);
        page.testForeground_ = {};
        signal(WM_DISPLAYCHANGE);
        require(!page.shown_, "removing one hidden source restored a locked window");
        signal(WM_WTSSESSION_CHANGE, WTS_SESSION_UNLOCK);
        require(page.shown_ && page.choice_ < 0, "silent startup picked a companion");
        click(page, Welcome::Rain);
        SetWindowTextW(page.edit_, L"雨天");
        signal(WM_POWERBROADCAST, PBT_APMSUSPEND);
        click(page, Welcome::Confirm);
        page.testInput_ = false;
        signal(WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC);
        require(!page.shown_ && !page.done_ && !fs::exists(file), "sleep or lock committed adoption");
        page.testInput_ = true;
        const auto screen = page.screen_;
        page.screen_ = {};
        signal(WM_DISPLAYCHANGE);
        require(!page.shown_ && !fs::exists(file), "missing monitor revealed choice");
        page.screen_ = screen;
        signal(WM_DISPLAYCHANGE);
        require(page.shown_ && page.choice_ == 1 && page.nickname() == L"雨天", "lost hidden choice");
        signal(WM_CLOSE);
        require(page.done_ && !fs::exists(file), "window close wrote an adoption");
    }

    // Inspect the live HMENU recursively. A hidden or disabled switch item
    // would still be a product regression, as would a working stale ID.
    static void scan(HMENU list, unsigned wanted, bool& found) {
        for (int i = 0; i < GetMenuItemCount(list); ++i) {
            const auto pos = static_cast<UINT>(i);
            wchar_t text[256]{};
            GetMenuStringW(list, pos, text, 256, MF_BYPOSITION);
            for (const auto* forbidden : {L"再领养", L"切换", L"我的伙伴", L"商城"})
                require(std::wstring(text).find(forbidden) == std::wstring::npos, "unexpected product item");
            if (const auto sub = GetSubMenu(list, i)) {
                scan(sub, wanted, found);
                continue;
            }
            const auto entry = GetMenuItemID(list, i);
            if (GetMenuState(list, pos, MF_BYPOSITION) & MF_SEPARATOR) continue;
            require(entry < companionBase && entry != static_cast<unsigned>(id(Command::Another)) &&
                    entry != static_cast<unsigned>(id(Command::ConfirmAnother)), "reachable companion menu");
            if (entry == wanted) {
                require(!found && !(GetMenuState(list, pos, MF_BYPOSITION) & (MF_GRAYED | MF_DISABLED)),
                        "missing or duplicate product menu command");
                found = true;
            }
        }
    }

    static void menu(App& app, Command command) {
        const auto entry = static_cast<unsigned>(id(command));
        app.beginMenu();
        bool found = false;
        require(app.inMenu_ && app.management_ && IsMenu(app.management_.get()), "missing product menu");
        scan(app.management_.get(), entry, found);
        const auto ok = app.endMenu(app.menuEpoch_, app.menuSerial_, entry);
        if (!app.roster_.empty() || !found || !ok)
            throw std::runtime_error("product menu routing id=" + std::to_string(entry) +
                " found=" + std::to_string(found) + " accepted=" + std::to_string(ok) +
                " invalid=" + std::to_string(app.menuInvalid_));
        app.check();
    }

    static void product(App& app, const PvIdentity& who) {
        auto& core = app.core_;
        const auto epoch = who.epoch;
        menu(app, Command::Find);
        require(app.frame_.event == PV_EVT_POSE_BASE && app.frame_.has(PV_FLAG_CAN_PERFORM),
                "missing grounded companion");
        const auto last = core.info().menu_count - 1;
        app.beginMenu();
        require(core.info().menu_count && !app.endMenu(epoch, app.menuSerial_, performanceBase + last) &&
                app.frame_.event == PV_EVT_POSE_BASE, "management played a performance");
        KeyboardTest::open(app);
        require(!app.keys_.manual && !app.endKeyboard(epoch, app.menuSerial_, performanceBase + last) &&
                app.frame_.event == PV_EVT_POSE_BASE, "formal keyboard played an author performance");
        require(core.perform(epoch, last), "public performance unavailable");
        app.step();
        require(app.frame_.event == PV_EVT_MANUAL, "public performance not dispatched");
        menu(app, Command::Find);
        for (const auto action : {Command::Another, Command::ConfirmAnother, Command::Adopt}) {
            app.command(epoch, action);
            require(!app.endMenu(epoch, app.menuSerial_, static_cast<unsigned>(id(action))) && !app.panel_.window(),
                    "direct companion command");
        }
        require(!app.endMenu(epoch, app.menuSerial_, companionBase) && !app.changeCompanion(epoch, who.instance_id) &&
                !app.changeCompanion(epoch, nullptr, L"重复") &&
                core.another(epoch, L"重复") == PV_PACK_REJECTED &&
                core.select(epoch, who.instance_id) == PV_PACK_REJECTED &&
                core.identity().epoch == epoch && test::matches(who, core.identity()), "second adoption or switch");
        menu(app, Command::Identity);
        auto panel = app.panel_.window();
        require(app.panel_.view() == View::Identity &&
                test::caption(GetDlgItem(panel, 151)) == wide(who.instance_id, 36) &&
                test::caption(GetDlgItem(panel, 153)) == wide(who.pack_id, 36), "identity card mismatch");
        SendMessageW(panel, WM_CLOSE, 0, 0);
        menu(app, Command::Help);
        require(app.panel_.view() == View::Help && app.assets_.help == core.speech(PV_SPEECH_HELP).text &&
                app.assets_.help.find(L"探头") != std::wstring::npos &&
                app.assets_.help.find(L"挂住") != std::wstring::npos &&
                app.assets_.help.find(L"往下爬") != std::wstring::npos &&
                test::caption(app.panel_.window()).find(L"上窗") != std::wstring::npos &&
                test::caption(app.panel_.window()).find(L"吹泡泡") != std::wstring::npos &&
                test::caption(app.panel_.window()).find(L"送风") != std::wstring::npos,
                "wrong help for active pack");
        SendMessageW(app.panel_.window(), WM_CLOSE, 0, 0);
    }

    static std::string bytes(const fs::path& file) {
        std::ifstream data(file, std::ios::binary);
        require(data.good(), "could not read isolated test input");
        return {std::istreambuf_iterator<char>(data), std::istreambuf_iterator<char>()};
    }

    static void preview(const fs::path& folder, bool original, const PvIdentity& saved) {
        auto external = openPreview(folder);
        auto& core = external->core;
        App app(core, external->assets, true, true);
        app.start();
        app.command(app.epoch_, Command::Speak);
        const auto state = core.proactive();
        require(core.bundled() == original && core.mode() == PV_OPEN_PREVIEW && core.transient() &&
                app.frame_.adopted && !app.panel_.window() && !test::matches(saved, core.identity()) &&
                !(state.flags & PV_PRO_AVAILABLE) && !state.options && !state.saved_options &&
                !app.testSignals_.gates && !app.testSignals_.reads && !app.testSignals_.readers &&
                core.configureSpeech(app.epoch_, PV_PRO_ON) != PV_PACK_OK,
                "external pack acquired persistent identity or permission");
        SendMessageW(app.pet_, shellMessage, ABN_FULLSCREENAPP, TRUE);
        require(app.visibility_.fullscreen && !app.testReads_ && !app.timer_.active(),
                "preview ignored shell fullscreen or sampled windows");
        SendMessageW(app.pet_, shellMessage, ABN_FULLSCREENAPP, FALSE);
        require(!app.visibility_.hidden() && !app.testReads_ && !app.ledge_.enabled(),
                "preview resumed with a desktop source");
    }

    // Disabling the primary button sends synchronous messages. Try to
    // change cards and confirm a second time from within that call.
    static LRESULT CALLBACK reenter(HWND button, UINT message, WPARAM wp, LPARAM lp,
                                    UINT_PTR, DWORD_PTR ref) {
        auto& attempted = *reinterpret_cast<bool*>(ref);
        if (message == WM_ENABLE && !wp && !attempted) {
            attempted = true;
            auto parent = GetParent(button);
            for (int code : {Welcome::Rain, Welcome::Star, Welcome::Confirm})
                SendMessageW(parent, WM_COMMAND, MAKEWPARAM(code, BN_CLICKED),
                             reinterpret_cast<LPARAM>(GetDlgItem(parent, code)));
        }
        return DefSubclassProc(button, message, wp, lp);
    }

    void actual(unsigned index, bool named) {
        const auto& pack = bundledPacks[index];
        const auto file = profiles / (std::wstring(pack.folder) + (named ? L"-自填.sqlite3" : L"-默认.sqlite3"));
        const std::wstring entered = index ? L"雨露" : L"星云";
        const std::wstring renamed = index ? L"雨后" : L"新月";
        PvIdentity saved{};
        PvLifeSnapshot life{};
        {
            bool attempted = false;
            Welcome page(root, file, true);
            page.begin();
            const auto selection = index ? Welcome::Rain : Welcome::Star;
            click(page, selection);
            const auto confirm = page.child(Welcome::Confirm);
            require(SetWindowSubclass(confirm, reenter, 2, reinterpret_cast<DWORD_PTR>(&attempted)) != FALSE,
                    "nested confirmation test");
            if (named) {
                SetWindowTextW(page.edit_, entered.c_str());
                key(page, page.edit_, VK_RETURN);
            } else {
                if (index) SetWindowTextW(page.edit_, L" \u3000 ");
                click(page, Welcome::Confirm);
            }
            RemoveWindowSubclass(confirm, reenter, 2);
            require(attempted && page.choice_ == static_cast<int>(index), "reentrant choice or confirmation");
            require(page.done_ && page.ready_ && !page.error_ && fs::is_regular_file(file),
                    "single adoption did not commit");
            auto& core = page.ready_->core;
            saved = core.identity();
            mode = core.mode();
            require(mode == PV_OPEN_SINGLE && saved.epoch && test::uuidV4(saved.instance_id) &&
                    !std::strcmp(pack.id, saved.pack_id) && core.bundled() && !core.transient() &&
                    core.name() == (named ? entered : index ? L"晴芽" : L"星月"),
                    "wrong saved name, pack or instance");
            click(page, Welcome::Confirm);
            require(test::matches(saved, core.identity()) && saved.epoch == core.identity().epoch,
                    "duplicate confirmation replaced the companion");
            if (named) {
                ++custom;
                return;
            }
            ++defaults;
            packs[index] = saved.pack_id;
            App app(core, page.ready_->assets, true);
            app.start();
            const auto initial = core.proactive();
            require(!app.panel_.window() && app.frame_.adopted && app.sprite_.width() == 96 &&
                    (initial.flags & PV_PRO_AVAILABLE) && !initial.saved_options && !initial.options &&
                    !app.testSignals_.reads, "new companion settings");
            product(app, saved);
            ++singleOnly;
            menu(app, Command::Rename);
            const auto edit = app.panel_.edit();
            require(edit && SetWindowTextW(edit, renamed.c_str()), "rename control");
            MSG enter{};
            enter.hwnd = edit;
            enter.message = WM_KEYDOWN;
            enter.wParam = VK_RETURN;
            require(app.panel_.translate(enter) && !app.panel_.window() && core.name() == renamed,
                    "single rename failed");
            menu(app, Command::Speak);
            require(core.proactive().saved_options == PV_PRO_ON, "single consent missing");
            menu(app, Command::Speak);
            require(!core.proactive().saved_options, "single consent not revoked");
            menu(app, Command::Speak);
            menu(app, Command::Large);
            require(app.frame_.size == 104 && app.sprite_.width() == 104, "104 pt render");
            menu(app, Command::Small);
            require(app.frame_.size == 96 && app.sprite_.width() == 96, "96 pt render");
            menu(app, Command::Large);
            menu(app, Command::Reduce);
            menu(app, Command::Pause);
            life = core.life();
            require(app.frame_.paused && app.frame_.reduced && life.days == 1 &&
                    core.proactive().saved_options == PV_PRO_ON, "single preferences not saved");
            app.quit();
            require(app.exitSaved_, "product exit not checkpointed");
        }
        const auto before = bytes(file);
        require(before.size() >= 72 && before.substr(68, 4) == "PV18" && test::fileVersion(file) == 5,
                "unexpected SINGLE format");
        if (!index) {
            Core check(executableDir() / L"pet_core.dll");
            check.configure(root / pack.folder / L"manifest.json");
            require(check.openStatus(file, PV_OPEN_LOCAL) == PV_STORE_VERSION && before == bytes(file),
                    "LOCAL accepted or overwrote SINGLE");
            const auto reject = [&](const char* application, char version) {
                const auto old = profiles / L"old-version.sqlite3";
                auto prior = before;
                prior.replace(68, 4, application);
                prior[63] = version;
                std::ofstream(old, std::ios::binary).write(prior.data(), static_cast<std::streamsize>(prior.size()));
                PvIdentity rejected{};
                require(check.localIdentity(old, rejected) == PV_STORE_VERSION && !rejected.epoch &&
                        check.openStatus(old, PV_OPEN_SINGLE) == PV_STORE_VERSION && prior == bytes(old),
                        "old or incompatible profile accepted or overwritten");
            };
            reject("PV10", 3);
            reject("PV10", 4);
            reject("PV11", 3);
            reject("PV11", 4);
            reject("PV12", 3);
            reject("PV12", 4);
            reject("PV12", 5);
            reject("PV13", 3);
            reject("PV13", 4);
            reject("PV13", 5);
            reject("PV14", 3);
            reject("PV14", 4);
            reject("PV14", 5);
            reject("PV15", 3);
            reject("PV15", 4);
            reject("PV15", 5);
            reject("PV16", 3);
            reject("PV16", 4);
            reject("PV16", 5);
            reject("PV17", 3);
            reject("PV17", 4);
            reject("PV17", 5);
            reject("PV18", 3);
            reject("PV18", 4);
            reject("PV18", 6);
        }
        {
            const auto& other = bundledPacks[1 - index];
            Companion wrong(root / other.folder, other.id);
            require(wrong.core.openStatus(file, PV_OPEN_SINGLE) == PV_PACK_MISMATCH,
                    "opened companion with wrong bundled pack");
        }
        require(before == bytes(file), "wrong pack changed the profile");
        ++wrongPack;
        preview(root / pack.folder, true, saved);
        require(before == bytes(file), "same-bytes preview touched storage");
        ++previews;
        {
            Welcome next(root, file, true);
            next.begin();
            require(next.ready_ && next.done_ && !next.window_, "returning companion reached chooser");
            auto& core = next.ready_->core;
            App app(core, next.ready_->assets, true);
            if (index) app.testSignals_.unlocked = false;
            else app.testForeground_ = {app.screen_.bounds, true, false, false, true};
            app.testCalendar_.unixMs += test::fourHours;
            app.start();
            require(app.visibility_.hidden() && app.frame_.adopted && !app.panel_.window() &&
                    !app.sprite_.width() && !app.timer_.active() && !app.prompt_.window() &&
                    core.life().flags == PV_LIFE_SILENT, "cold start woke a silent companion");
            if (index) {
                SendMessageW(app.pet_, WM_TIMER, startupTimer, 0);
                require(app.visibility_.hidden(), "inactive input desktop resumed early");
                app.testSignals_.unlocked = true;
                SendMessageW(app.pet_, WM_TIMER, startupTimer, 0);
            } else {
                app.testForeground_ = {};
                SendMessageW(app.pet_, shellMessage, ABN_FULLSCREENAPP, 0);
            }
            app.check();
            require(!app.visibility_.hidden() && !app.panel_.window() && !app.prompt_.window() &&
                    !(core.life().flags & test::reunion), "silent start replayed welcome");
            ++silent;
            const auto restored = core.identity();
            require(test::matches(saved, restored) && restored.epoch == saved.epoch &&
                    core.name() == renamed && test::traits(life, core.life()) &&
                    utf8(core.text(PV_TEXT_ID)) == pack.id && app.frame_.adopted,
                    "wrong restored companion");
            ++reopened;
            require(app.frame_.size == 104 && app.sprite_.width() == 104 && app.frame_.paused &&
                    app.frame_.reduced && core.proactive().options == PV_PRO_ON &&
                    core.proactive().saved_options == PV_PRO_ON, "lost restored preferences");
            ++preferences;
        }
    }

    void failures() const {
        const auto fake = profiles / L"临时副本";
        const auto file = profiles / L"拒绝.sqlite3";
        const auto reject = [&](const fs::path& dir) {
            Welcome page(dir, file, true);
            bool rejected = false;
            try { page.begin(); }
            catch (const std::runtime_error&) { rejected = true; }
            require(rejected && !page.window_ && !page.ready_, "invalid input silently fell back");
        };
        const auto copy = [&](unsigned from, unsigned to) {
            const auto source = root / bundledPacks[from].folder;
            const auto target = fake / bundledPacks[to].folder;
            fs::create_directories(target);
            for (const auto name : {L"manifest.json", L"portrait.png"})
                fs::copy_file(source / name, target / name, fs::copy_options::overwrite_existing);
        };
        copy(1, 0);
        copy(0, 1);
        reject(fake);
        copy(0, 0);
        copy(1, 1);
        require(!fs::exists(file), "wrong directory order created a profile");
        const auto& rain = bundledPacks[1];
        const auto copyDir = fake / rain.folder;
        {
            // Neither atlas is present. Only the selected one is needed
            // after confirmation. Retry that exact page after a repair.
            Welcome page(fake, file, true);
            page.begin();
            click(page, Welcome::Rain);
            SetWindowTextW(page.edit_, L"小雨");
            click(page, Welcome::Confirm);
            require(!page.done_ && page.choice_ == 1 && page.error_ && page.nickname() == L"小雨" &&
                    !fs::exists(file), "missing atlas wrote storage or lost input");
            fs::copy_file(root / rain.folder / L"atlas.png", copyDir / L"atlas.png");
            Welcome rival(root, file, true);
            rival.begin();
            click(rival, Welcome::Star);
            SetWindowTextW(rival.edit_, L"冲突");
            click(page, Welcome::Confirm);
            require(page.ready_ && page.ready_->core.name() == L"小雨", "same-page retry failed");
            const auto saved = page.ready_->core.identity();
            click(rival, Welcome::Confirm);
            require(!rival.ready_ && rival.error_ && rival.nickname() == L"冲突" && rival.choice_ == 0 &&
                    test::matches(saved, page.ready_->core.identity()), "losing confirmation overwrote winner");
        }
        // Restore must not even require the other portrait.
        fs::remove(fake / bundledPacks[0].folder / L"portrait.png");
        {
            Welcome next(fake, file, true);
            next.begin();
            require(next.ready_ && next.ready_->core.name() == L"小雨" && !next.window_,
                    "returning companion depended on unused assets");
        }
        const auto original = bytes(file);
        // A new synthetic, valid JSON document differs by one byte from
        // the built-in definition. It remains preview-only with the same ID.
        std::ofstream(copyDir / L"manifest.json", std::ios::binary) << bytes(root / rain.folder / L"manifest.json") << ' ';
        reject(fake);
        preview(copyDir, false, {});
        require(original == bytes(file), "lookalike pack changed stored identity");
        test::FixtureDatabase db;
        if (db.available()) {
            db.open(file);
            db.run("BEGIN EXCLUSIVE;");
            reject(root);
            db.run("ROLLBACK;");
            db.close();
            require(original == bytes(file), "busy profile overwritten");
        }
        std::ofstream(file, std::ios::binary) << "broken fictional profile";
        reject(root);
        require(bytes(file) == "broken fictional profile", "corrupt profile overwritten");
    }

    void run() {
        fs::create_directories(evidence / L"extra");
        drawings();
        input();
        quiet();
        for (unsigned i : {0u, 1u}) {
            actual(i, false);
            actual(i, true);
        }
        failures();
    }

    void report(std::ostream& out) const {
        require(mode == PV_OPEN_SINGLE && initialEmpty && cancelClean && canRepick && keyboard &&
                packs[0] != packs[1] && defaults == 2 && custom == 2 && reopened == 2 &&
                preferences == 2 && singleOnly == 2 && wrongPack == 2 && previews == 2 && silent == 2,
                "incomplete adoption coverage");
        out << R"(,"adoption":{"mode":)" << mode
            << R"(,"packs":[")" << packs[0] << R"(",")" << packs[1] << R"("])"
            << R"(,"initial_empty":)" << initialEmpty << R"(,"cancel_clean":)" << cancelClean
            << R"(,"can_repick":)" << canRepick << R"(,"keyboard":)" << keyboard
            << R"(,"default_names":)" << (defaults == 2) << R"(,"custom_names":)" << (custom == 2)
            << R"(,"reopened":)" << (reopened == 2) << R"(,"preferences":)" << (preferences == 2)
            << R"(,"single_only":)" << (singleOnly == 2) << R"(,"wrong_pack_rejected":)" << (wrongPack == 2)
            << R"(,"preview_isolated":)" << (previews == 2) << R"(,"silent_start":)" << (silent == 2) << '}';
    }
};
