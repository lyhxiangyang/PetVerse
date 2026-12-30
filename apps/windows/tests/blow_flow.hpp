// Included from self_test.cpp. No foreground activation, hooks or desktop
// readback. Native controls are exercised under hidden synthetic focus.
struct BlowTest : PlayTest {
    using PlayTest::PlayTest;
    struct Proof {
        unsigned api = 0, events = 0;
        std::bitset<actionCount> actions;
        std::set<int> sizes;
        std::vector<std::string> packs;
        std::bitset<16> endings, holds, privacy;
        std::bitset<4> menu, keys, wheel, interruptions, stale, exclusive, focus;
        void report(std::ostream& out) const {
            require(api == 1 && events == 102 && sizes == std::set<int>{96,104} &&
                    packs == std::vector<std::string>{"starmoon","qingya"} &&
                    endings.all() && holds.all() && privacy.all() && menu.all() && keys.all() &&
                    wheel.all() && interruptions.all() && stale.all() && exclusive.all() && focus.all(),
                    "incomplete native bubble evidence");
            out << std::boolalpha << R"(,"bubble":{"api":)" << api << R"(,"events":)" << events
                << R"(,"sizes":[)" << *sizes.begin() << ',' << *sizes.rbegin()
                << R"(],"packs":[")" << packs[0] << R"(",")" << packs[1] << R"("],"menu":)" << menu.all()
                << R"(,"hold":)" << holds.all() << R"(,"fixed":)" << (keys.all() && endings.all())
                << R"(,"wind":)" << (keys.all() && endings.all()) << R"(,"wheel":)" << wheel.all()
                << R"(,"pop":)" << endings.all() << R"(,"timing":)" << (endings.all() && holds.all())
                << R"(,"stale":)" << stale.all() << R"(,"interrupt":)" << interruptions.all()
                << R"(,"focus":)" << focus.all() << R"(,"reduced":)" << (holds.all() && endings.all())
                << R"(,"mirror":)" << endings.all() << R"(,"privacy":)" << privacy.all()
                << R"(,"exclusive":)" << exclusive.all() << '}';
        }
    };
    BlowPanel& panel() const { return app.blow_; }
    PvBubbleState bubbleState() const {
        PvBubbleState s{};
        const auto& p = panel();
        require(!app.core_.bubble(app.epoch_, 0, 0, PV_BUBBLE_STATE, s) &&
                (s.token != 0) == (p.window() != nullptr) && (!s.token ||
                (!std::memcmp(&s, &p.state_, sizeof(s)) && !IsWindowVisible(p.window()) &&
                 !app.drum_.window() && !app.canPresent() && !app.canRoam() && !app.prompt_.window() &&
                 !app.panel_.window() && app.preciseTimer_ == p.precise() &&
                 (IsWindowEnabled(p.wind_) != FALSE) == ((s.flags & PV_BUBBLE_CAN_WIND) != 0))),
                "native bubble state, timer or availability mismatch");
        return s;
    }
    void send(HWND child, UINT message, WPARAM wp = 0, LPARAM lp = 0) {
        require(child != nullptr, "missing bubble recipient");
        SendMessageW(child, message, wp, lp);
        app.check();
    }
    void key(WPARAM vk, UINT message = WM_KEYDOWN, LPARAM flags = 0) {
        send(panel().focus_, message, vk, flags);
    }
    void openPanel() {
        app.beginMenu();
        const auto root = app.menu();
        wchar_t label[60]{};
        const auto status = GetMenuState(root, id(Command::Blow), MF_BYCOMMAND);
        const bool item = GetMenuStringW(root, id(Command::Blow), label, 60, MF_BYCOMMAND) &&
                          std::wstring(label) == L"吹泡泡…(&B)" && !(status & (MF_GRAYED | MF_DISABLED));
        DestroyMenu(root);
        const auto serial = app.menuSerial_;
        require(item && app.endMenu(app.menuEpoch_, serial, id(Command::Blow)), "disabled bubble menu");
        app.check();
        const auto& p = panel();
        require(bubbleState().phase == PV_BUBBLE_IDLE && p.focused() && p.focus_ == p.blow_ &&
                !app.inMenu_ && !app.jumpOffer_.token && !app.menuHandoff_ &&
                !app.endMenu(app.epoch_, serial, id(Command::Blow)) &&
                test::caption(p.window_) == L"吹泡泡" && test::caption(p.blow_) == L"吹泡泡" &&
                test::caption(p.wind_) == L"送风" && test::caption(p.close_) == L"关闭" &&
                test::caption(p.status_) == L"按住空格吹，松开后送风", "bubble labels, focus or handoff");
    }
    void dismissPanel() {
        send(panel().window_, WM_CLOSE);
        require(!bubbleState().token && !panel().press_.active(), "live bubble after close");
    }
    void beginBlow() { key(VK_SPACE); }
    void releaseBlow() { key(VK_SPACE, WM_KEYUP); }
    void fixed() { send(panel().blow_, BM_CLICK); }
    void wind() { send(panel().wind_, BM_CLICK); }
    void lostUp() {
        key(VK_SPACE, WM_KEYDOWN, LPARAM{1} << 30);
        key(VK_SPACE, WM_CHAR);
        require(bubbleState().phase == PV_BUBBLE_IDLE && panel().press_.holding(), "repeat after timeout");
    }
    void verifyPixels() {
        painted();
        require(app.sprite_.width() == static_cast<int>(frame().size) &&
                !app.hit(app.origin_) && !IsWindowVisible(app.pet_) && !app.tray_, "bubble hit layer");
    }
    void record(const test::EndingCase& e, unsigned beat) {
        if (!beat || frame().facing_left || app.sprite_.width() != 104) return;
        const auto file = folder / (std::string(rain ? "qingya-" : "star-") + e.label +
                                    "-" + std::to_string(beat) + ".png");
        require(!fs::exists(file) && !frame().reduced, "duplicate or reduced bubble capture");
        savePng(app.sprite_, file, true, rain);
    }
    void panelImage(const std::wstring& name, bool backdrops = false) {
        const auto dir = folder.parent_path() / L"bubble-panel";
        const auto file = name + L".png";
        const auto& p = panel();
        require(!fs::exists(dir / file) && p.focused(), "duplicate or inactive bubble panel");
        int previous = 0;
        for (auto child : {p.blow_, p.wind_, p.close_}) {
            RECT r{};
            GetWindowRect(child, &r);
            MapWindowPoints(nullptr, p.window_, reinterpret_cast<POINT*>(&r), 2);
            require((GetWindowLongPtrW(child, GWL_STYLE) & (WS_VISIBLE | WS_TABSTOP)) ==
                    (WS_VISIBLE | WS_TABSTOP) && r.left > previous && r.right < p.backdrop_.width() &&
                    r.bottom < p.backdrop_.height() && r.bottom - r.top == p.px(44) &&
                    r.right - r.left >= p.px(58), "bubble controls hidden, overlapping or clipped");
            previous = r.right;
        }
        saveWindow(p.window_, dir / file, backdrops ? dir / L"dark" / file : fs::path{},
                   backdrops ? dir / L"light" / file : fs::path{});
        app.check();
    }
    void menuMatrix();
    void controls(bool capture);
    void enterOnce();
    void wheels();
    void lifecycle();
    void contact(bool loseFirst, bool drag, bool twice);
    void scales();
    static Proof run(const fs::path& profiles, const fs::path& output);
};

void BlowTest::menuMatrix() {
    const auto choice = static_cast<UINT>(id(Command::Blow));
    const auto tips = app.assets_.tips;
    for (bool jump : {false,true}) for (bool blow : {false,true}) {
        app.assets_.tips = tips;
        if (!jump) app.assets_.tips.enabled &= ~PV_COMPANION_CROSS;
        if (!blow) app.assets_.tips.enabled &= ~PV_COMPANION_BUBBLE;
        app.assets_.crossesWindows = jump;
        app.assets_.blowsBubbles = blow;
        app.beginMenu();
        const auto root = app.menu();
        unsigned found = 0;
        for (int i = 0; i < GetMenuItemCount(root); ++i) {
            wchar_t title[40]{};
            GetMenuStringW(root, static_cast<UINT>(i), title, 40, MF_BYPOSITION);
            if (std::wstring(title) != L"一起玩(&J)") continue;
            const auto sub = GetSubMenu(root, i);
            ++found;
            const auto flags = GetMenuState(sub, choice, MF_BYCOMMAND);
            require(sub && GetMenuItemCount(sub) == (jump ? 2 : 0) + (blow ? 1 : 0) &&
                    (flags != UINT(-1)) == blow && (!blow || !(flags & (MF_DISABLED | MF_GRAYED))),
                    "jump gate affected bubble item");
            for (auto direction : {Command::JumpLeft, Command::JumpRight}) {
                const auto state = GetMenuState(sub, id(direction), MF_BYCOMMAND);
                require((state != UINT(-1)) == jump && (!jump || (state & MF_GRAYED)), "jump menu gate");
            }
        }
        DestroyMenu(root);
        require(found == unsigned(jump || blow) && !app.endMenu(app.epoch_, app.menuSerial_, 0),
                "wrong play submenu count");
        if (!rain && frame().size == 104) {
            command(Command::Help);
            const auto title = test::caption(app.panel_.window());
            require((title.find(L"吹泡泡") != std::wstring::npos) == blow &&
                    (title.find(L"向左跳") != std::wstring::npos) == jump, "play help gating");
            const auto dir = folder.parent_path() / L"bubble-panel" / L"help";
            fs::create_directories(dir);
            const auto file = jump ? (blow ? L"both.png" : L"jump.png") :
                                     (blow ? L"blow.png" : L"neither.png");
            saveWindow(app.panel_.window(), dir / file);
            command(Command::Dismiss);
        }
    }
    app.assets_.tips = tips;
    require(!app.dispatch(app.epoch_, choice), "opened via unbound dispatch");
    app.beginMenu();
    const auto old = app.menuSerial_;
    app.testTime_ += 12000;
    require(!app.endMenu(app.epoch_, old, choice), "expired bubble menu");
    app.beginMenu();
    require(!app.endMenu(app.epoch_ + 1, app.menuSerial_, choice) &&
            !app.endMenu(app.epoch_, old, choice) && !app.endMenu(app.epoch_, app.menuSerial_, 0),
            "stale bubble menu");
    command(Command::Pause);
    app.beginMenu();
    const auto root = app.menu();
    require((GetMenuState(root, choice, MF_BYCOMMAND) & MF_GRAYED) &&
            !app.endMenu(app.epoch_, app.menuSerial_, choice), "paused bubble");
    DestroyMenu(root);
    command(Command::Resume);
    command(Command::Find);
    app.testFocusDenied_ = true;
    app.beginMenu();
    require(!app.endMenu(app.epoch_, app.menuSerial_, choice) && !bubbleState().token,
            "failed focus retained panel");
    app.testFocusDenied_ = false;
    const auto oldWork = app.screen_.work;
    app.screen_.work = {0,0,247,600};
    require(!app.canOpenBlow(), "narrow work area accepted");
    app.screen_.work = oldWork;
    openPanel();
    require(!app.canOpenEcho() && !app.echoInput(app.epoch_, 0, PV_ECHO_OPEN) &&
            bubbleState().token && !app.drum_.window(), "drum replaced bubble");
    dismissPanel();
    PlayTest::open();
    require(!app.canOpenBlow(), "bubble available over drum");
    PlayTest::close();
}

#include "blow_messages.hpp"
#include "blow_enter.hpp"

BlowTest::Proof BlowTest::run(const fs::path& profiles, const fs::path& output) {
    fs::create_directories(output);
    const auto panels = output.parent_path() / L"bubble-panel";
    fs::create_directories(panels / L"light");
    fs::create_directories(panels / L"dark");
    require(fs::is_empty(output), "nonempty bubble output");
    Proof proof;
    unsigned index = 0, runs = 0, files = 0;
    for (const auto& pack : bundledPacks) {
        Companion pet(executableDir() / pack.folder, pack.id);
        auto& core = pet.core;
        const bool wet = utf8(core.text(PV_TEXT_ID)) == bundledPacks[1].id;
        proof.api = core.bubbleVersion();
        require(proof.api == 1, "wrong native bubble ABI");
        proof.events = test::eventCount([&](unsigned code) { return core.capability(code); });
        proof.packs.push_back(utf8(pack.folder));
        for (int size : {96,104}) {
            const auto fixture = [&](auto scenario) {
                const auto path = profiles / (L"bubble-" + std::to_wstring(++files) + L".sqlite3");
                test::fixedProfile(core, path, static_cast<WORD>(wet ? 7 : 4));
                App instance(core, pet.assets, true);
                instance.testCalendar_ = {1704099600000LL, 0};
                BlowTest d(instance, output, wet);
                instance.start();
                d.command(size == 96 ? Command::Small : Command::Large);
                d.command(Command::Find);
                require(d.frame().size == size && instance.assets_.blowsBubbles &&
                        instance.assets_.crossesWindows, "bundled bubble inputs");
                proof.sizes.insert(static_cast<int>(d.frame().size));
                scenario(d);
                require(!instance.testSignals_.reads && !instance.testSignals_.gates &&
                        !instance.testSignals_.readers && !core.proactive().options &&
                        !instance.tray_ && !IsWindowVisible(instance.pet_), "bubble sampled outside input");
                instance.check();
            };
            for (bool flip : {false,true}) for (bool reduced : {false,true}) {
                fixture([&](BlowTest& d) {
                    core.drag(420, 720 - size);
                    core.release({flip ? -320. : 320., 0});
                    d.app.step();
                    d.tick(800);
                    if (reduced) d.command(Command::Reduce);
                    test::blowEndings(d, wet, flip, reduced, proof.actions);
                    proof.endings.set(runs);
                    test::holdBoundaries(d, reduced);
                    proof.holds.set(runs);
                });
                proof.privacy.set(runs++);
            }
            fixture([&](BlowTest& d) {
                d.menuMatrix();
                proof.menu.set(index);
                proof.exclusive.set(index);
                d.controls(!wet && size == 104);
                d.enterOnce();
                proof.keys.set(index);
                d.wheels();
                proof.wheel.set(index);
                proof.stale.set(index);
            });
            fixture([&](BlowTest& d) {
                d.lifecycle();
                proof.interruptions.set(index);
                proof.focus.set(index);
            });
            if (wet && size == 104) fixture([](BlowTest& d) { d.scales(); });
            ++index;
        }
    }
    return proof;
}
