#include "menu.hpp"
#include <fstream>
#include <iomanip>

namespace pv {
namespace {

constexpr Time samples[]{0, 59, 60, 69, 70, 179, 180, 199, 200, 289, 290, 319, 320, 399, 400};
struct Sequence {
    std::wstring first, last;
    std::vector<unsigned> tiles;
};

template<class Values>
void array(std::ostream& out, const Values& values) {
    out << '[';
    bool comma = false;
    for (const auto value : values) {
        if (comma) out << ',';
        out << value;
        comma = true;
    }
    out << ']';
}

void evidence(Surface& image, const fs::path& path) {
    constexpr CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
    require(image.width() == 96 && image.height() == 96 &&
            image.image().Save(path.c_str(), &png, nullptr) == g::Ok, "pack evidence PNG");
}

} // namespace

struct PackReplay {
    Core& core;
    Assets& assets;
    const fs::path& output;
    std::vector<test::MenuItem> menu;
    std::wstring name, welcomeText, greetReply;
    unsigned options = 0, wake = 0, examples = 0;
    bool faceHit = false, cornerClear = false;
    double ledgeError = 0;
    unsigned holdTile = PV_PACK_NONE;
    unsigned welcomeBubble = 0, greetBubble = 0;
    bool proactiveAvailable = false;
    unsigned speechQueries = 0, hints = 0, transparent = 0, soft = 0;

    PackReplay(Core& library, Assets& artwork, const fs::path& folder)
        : core(library), assets(artwork), output(folder) {}

    void start(App& app) {
        app.start();
        app.check();
        require(app.chain_.enabled() == core.chainGeometry().enabled() && !app.chain_.watching() &&
                !app.marker_ && !app.testReads_, "invalid preview chain or sampling");
        require(!IsWindowVisible(app.pet_) && !app.tray_ && app.panel_.view() == View::Hidden &&
                app.frame_.adopted && app.frame_.size == 96 && app.frame_.has(PV_FLAG_IDLE),
                "preview should start seated, adopted and hidden");
    }

    static Point at(const App& app, double u, double v) {
        const int side = app.sprite_.width();
        const int x = static_cast<int>(u * side);
        return {app.origin_.x + (app.frame_.facing_left ? side - 1 - x : x),
                app.origin_.y + static_cast<int>(v * side)};
    }

    static bool body(const App& app, Point point) {
        const bool hit = SendMessageW(app.pet_, WM_NCHITTEST, 0, MAKELPARAM(point.x, point.y)) == HTCLIENT;
        require(hit == app.hit(point), "inconsistent local hit test");
        return hit;
    }

    static void painted(const App& app) {
        app.check();
        const auto& f = app.frame_;
        const int side = app.sprite_.width();
        std::vector<Pixel> expected(side * side);
        rasterize(app.assets_.atlas, f.physical, expected.data(), side, f.facing_left != 0, false);
        require(!std::memcmp(expected.data(), app.sprite_.pixels(), expected.size() * sizeof(Pixel)),
                "stale rendered pack frame");
        const Point point = at(app, .43, .42);
        (void)body(app, point);
    }

    void markerHits(const App& app) {
        const auto token = app.chain_.visible();
        if (!token) return;
        const auto hint = app.chain_.state(core);
        const auto side = app.sprite_.width();
        require(hint.token == token && hint.phase == PV_CHAIN_PHASE_SHOWN && app.marker_ &&
                !IsWindowVisible(app.marker_) && app.markerArt_.width() == side, "preview layer");
        ++hints;
        for (int i = 0; i < side * side; ++i) {
            if (!app.markerArt_.pixels()[i].a) continue;
            const Point point{app.origin_.x + i % side, app.origin_.y + i / side};
            const auto alpha = app.sprite_.pixels()[i].a;
            require(body(app, point) == (alpha >= 8), "preview marker enlarged native input");
            if (!alpha) ++transparent;
        }
        const int x = static_cast<int>(side * hint.u), y = static_cast<int>(side * hint.v);
        require(body(app, {app.origin_.x + x, app.origin_.y + y}), "preview anchor missed native input");
        if (app.sprite_.pixels()[y * side + x].a < 255) ++soft;
    }

    void inspect() {
        core.open(L":memory:", PV_OPEN_PREVIEW);
        App app(core, assets, true, true);
        start(app);
        painted(app);
        name = core.name();
        const auto state = core.proactive();
        proactiveAvailable = (state.flags & PV_PRO_AVAILABLE) != 0;
        options = state.options;
        wake = state.next_ms;
        require(!proactiveAvailable && (state.flags & PV_PRO_HAS_EXAMPLES) &&
                !options && !wake && !app.speech_.active(), "external pack armed speech");
        app.command(app.epoch_, Command::Speak);
        app.command(app.epoch_, Command::IdleTime);
        app.command(app.epoch_, Command::Goodnight);
        SendMessageW(app.pet_, WM_SETFOCUS, 0, 0);
        app.command(app.epoch_, Command::Examples);
        constexpr unsigned expected[]{3, 10, 1, 24, 6, 33};
        for (const auto theme : exampleOrder) {
            const auto entry = core.example(theme);
            require(app.prompt_.preview() && app.prompt_.visible() && entry.kind == PV_PRO_SAY &&
                    entry.bubble == theme && entry.line_id == expected[theme - 1] &&
                    app.prompt_.entry().line_id == entry.line_id, "external pack framework example");
            ++examples;
            const auto button = GetDlgItem(app.prompt_.window(), static_cast<int>(PromptAction::Another));
            require(button != nullptr, "next example button");
            SendMessageW(button, BM_CLICK, 0, 0);
        }
        SendMessageW(app.prompt_.window(), WM_CLOSE, 0, 0);
        const auto spark = core.example(0, 19);
        require((spark.kind == PV_PRO_ASK) == core.supports(PV_EVT_ANSWER_SPARK) &&
                (!spark.line_id == core.line(19, PV_PRO_TEXT).empty()), "preview ignored ability");
        speechQueries = app.testSignals_.gates + app.testSignals_.reads + app.testSignals_.readers;
        require(!speechQueries && !core.proactive().options && !app.speech_.active() && !app.safety_.active(),
                "external pack obtained consent or inspected activity");
        faceHit = body(app, at(app, .43, .42));
        cornerClear = !body(app, app.origin_);
        app.beginMenu();
        const auto root = app.menu();
        const bool sit = GetMenuState(root, id(Command::Sit), MF_BYCOMMAND) != UINT(-1);
        require(!app.ledge_.enabled() && !app.assets_.crossesWindows && !app.testReads_ &&
                GetMenuState(root, id(Command::JumpLeft), MF_BYCOMMAND) == UINT(-1) &&
                GetMenuState(root, id(Command::JumpRight), MF_BYCOMMAND) == UINT(-1),
                "preview gained a jump menu or a desktop source");
        const bool blowMenu = GetMenuState(root, id(Command::Blow), MF_BYCOMMAND) != UINT(-1);
        const bool bubbleBound = core.capability(PV_EVT_BUBBLE_LIFT) == PV_CAP_DIRECT &&
                                  core.capability(PV_EVT_BUBBLE_POP) == PV_CAP_DIRECT;
        PvBubbleState bubbleInfo{};
        require(blowMenu == bubbleBound && !core.bubble(app.epoch_, 0, 0, PV_BUBBLE_STATE, bubbleInfo) &&
                ((bubbleInfo.flags & PV_BUBBLE_AVAILABLE) != 0) == bubbleBound, "pack bubble capability");
        const bool echoMenu = GetMenuState(root, id(Command::Echo), MF_BYCOMMAND) != UINT(-1);
        const bool bound = core.supports(PV_EVT_ECHO_FIRST) && core.supports(PV_EVT_ECHO_SECOND) &&
                           core.supports(PV_EVT_ECHO_THIRD);
        PvEchoState echo{};
        require(echoMenu == bound && core.echo(app.epoch_, 0, PV_ECHO_STATE, echo) == PV_PACK_OK &&
                !!(echo.flags & PV_ECHO_AVAILABLE) == bound, "pack echo menu capability");
        menu = test::menuItems(root);
        require(app.frame_.event == PV_EVT_POSE_BASE && app.frame_.has(PV_FLAG_CAN_SIT) &&
                sit == core.supports(PV_EVT_POSE_STAND), "redundant or missing sit item at rest");
        require(menu.size() == core.info().menu_count, "menu item count");
        app.endMenu(app.menuEpoch_, app.menuSerial_, 0);

        WindowSnapshot list;
        list.add(7, {40, 360, 920, 600}, app.screen_.work, app.screen_.scale);
        app.testWindows_ = &list;
        core.drag(400, 180);
        app.step();
        painted(app);
        require(app.frame_.has(PV_FLAG_HELD), "hold");
        holdTile = app.frame_.physical;
        app.refreshWindows();
        app.windows_.sampled(app.now());
        core.release({});
        app.step();
        for (int i = 0; i < 300 && !core.support(); ++i) {
            app.testTime_ += 16;
            app.step(true);
        }
        app.testTime_ += 350;
        app.step(true);
        const auto& f = app.frame_;
        const auto& info = core.info();
        require(core.support() == 7 && f.has(PV_FLAG_IDLE), "simulated window did not support pet");
        ledgeError = std::abs(f.y + f.size * info.baseline / info.cell - 360);
        require(ledgeError <= 1e-6, "window baseline");
        painted(app);
        app.command(app.epoch_, Command::Large);
        require(f.size == 104 && core.support() == 7 &&
                std::abs(f.y + f.size * info.baseline / info.cell - 360) <= 1e-6,
                "resizing shifted the contact line");
        painted(app);
        app.testWindows_ = nullptr;
    }

    Sequence replay(unsigned choice, bool reduced, const wchar_t* file = nullptr, double u = 0, double v = 0) {
        core.open(L":memory:", PV_OPEN_PREVIEW);
        App app(core, assets, true, true);
        start(app);
        if (reduced) app.command(app.epoch_, Command::Reduce);
        if (choice) {
            app.beginMenu();
            const auto items = test::menuItems(app.menu());
            const auto& item = items.at(choice - performanceBase);
            require(item.choice == choice && app.endMenu(app.menuEpoch_, app.menuSerial_, item.choice), "menu dispatch failed");
            const auto root = app.menu();
            const auto sit = GetMenuState(root, id(Command::Sit), MF_BYCOMMAND);
            DestroyMenu(root);
            require(!(sit & (MF_GRAYED | MF_DISABLED)), "performance lost return to sit");
        } else {
            const Point point = at(app, u, v);
            if (!body(app, point)) return {};
            const auto local = MAKELPARAM(point.x - app.origin_.x, point.y - app.origin_.y);
            SendMessageW(app.pet_, WM_LBUTTONDOWN, MK_LBUTTON, local);
            require(app.gesture_.held(), "opaque press discarded");
            const auto token = app.gesture_.ticket();
            SendMessageW(app.pet_, WM_LBUTTONUP, 0, local);
            if (!token) {
                // No tap binding must leave the whole body available to chat and drag.
                require(app.gesture_.waiting(), "no-click press did not reserve double click");
                SendMessageW(app.pet_, WM_LBUTTONDOWN, MK_LBUTTON, local);
                SendMessageW(app.pet_, WM_LBUTTONUP, 0, local);
                require(app.panel_.view() == View::Chat && !app.feedback_, "no-click double click");
                app.command(app.epoch_, Command::Dismiss);
                SendMessageW(app.pet_, WM_LBUTTONDOWN, MK_LBUTTON, local);
                SendMessageW(app.pet_, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(5, 5));
                require(app.gesture_.dragging() && app.frame_.has(PV_FLAG_HELD), "no-click drag");
                SendMessageW(app.pet_, WM_CAPTURECHANGED, 0, 0);
                require(!app.gesture_.held() && !app.feedback_, "no-click cancellation");
                return {};
            }
            // Resolve at the real deadline, then start the evidence clock.
            app.testTime_ += app.gesture_.delay(app.now());
            require(app.resolveClick() && !app.gesture_.waiting() && !app.gesture_.ticket(),
                    "unresolved or rejected pack click");
        }
        Sequence result;
        const auto origin = app.now();
        for (const auto ms : samples) {
            app.testTime_ = origin + ms;
            SendMessageW(app.pet_, WM_TIMER, app.timerId(tickTimer), 0);
            painted(app);
            const auto& frame = app.frame_;
            if (!ms) {
                result.first = core.text(PV_TEXT_CLIP_ID, frame.clip);
                if (file) evidence(app.sprite_, output / file);
            }
            result.tiles.push_back(frame.physical);
        }
        markerHits(app);
        result.last = core.text(PV_TEXT_CLIP_ID, app.frame_.clip);
        return result;
    }

    void bubbles() {
        // Separate preview so the first greeting has a fresh reply cursor.
        core.open(L":memory:", PV_OPEN_PREVIEW);
        App app(core, assets, true, true);
        start(app);
        app.command(app.epoch_, Command::Open);
        const auto card = app.panel_.window();
        const auto button = GetDlgItem(card, id(Command::Greet));
        require(card && button && !IsWindowVisible(card), "hidden greeting");
        welcomeBubble = app.panel_.bubble();
        welcomeText = app.panel_.text();
        SendMessageW(card, WM_COMMAND, MAKEWPARAM(id(Command::Greet), BN_CLICKED),
                     reinterpret_cast<LPARAM>(button));
        app.check();
        greetBubble = app.panel_.bubble();
        greetReply = app.panel_.text();
        require(!greetReply.empty() && greetReply != welcomeText && welcomeBubble == PV_BUBBLE_CLOUD &&
                greetBubble == PV_BUBBLE_CLOUD, "framework greeting");
    }

    void guide() {
        // Separate synthetic preview, never the normal external-pack route.
        // Ask for actual capabilities and check the panel on a fresh binding.
        core.open(L":memory:", PV_OPEN_PREVIEW);
        App app(core, assets, true, true);
        start(app);
        PvCompanionState s{};
        require(!assets.tips.enabled && !app.play_.enabled() && !app.ledge_.enabled() &&
                !core.companion(app.epoch_, 0, PV_COMPANION_STATE, 0, nullptr, 0, 0, s) && !s.enabled,
                "normal preview enabled companion");
        const auto mask = companionOptions(core, false, app.supportedBody(), app.doubleClickMs());
        require(!core.companion(app.epoch_, 0, PV_COMPANION_FIXTURE, mask, nullptr, 0, 0, s) &&
                !(s.enabled & ~mask) && !s.token, "fixture guide mask");
        assets.tips.enabled = s.enabled;
        app.command(app.epoch_, Command::Help);
        test::saveGuide(app.panel_, assets.tips, output / L"companion-extra", "pack");
        app.command(app.epoch_, Command::Dismiss);
        require(!app.testReads_ && !app.testSignals_.reads && !app.testSignals_.gates &&
                !app.testSignals_.readers && !app.tray_, "fixture accessed desktop");
        app.check();
    }

    void run() {
        inspect();
        Sequence normal, reduced;
        for (const auto& item : menu)
            normal = replay(item.choice, false, item.choice == menu.back().choice ? L"menu.png" : nullptr);
        if (!menu.empty()) reduced = replay(menu.back().choice, true);
        const auto face = replay(0, false, L"face.png", .43, .42);
        const auto zone = replay(0, false, nullptr, .32, .72);
        bubbles();
        guide();
        const auto& info = core.info();
        std::ofstream out(output / L"report.json", std::ios::binary);
        out << std::boolalpha << std::setprecision(14)
            << R"({"passed":true,"id":)" << std::quoted(utf8(core.text(PV_TEXT_ID)))
            << R"(,"default_name":)" << std::quoted(utf8(name))
            << R"(,"welcome_bubble":)" << welcomeBubble
            << R"(,"greet_bubble":)" << greetBubble
            << R"(,"welcome_text":)" << std::quoted(utf8(welcomeText))
            << R"(,"greet_reply":)" << std::quoted(utf8(greetReply))
            << R"(,"examples_drawn":)" << examples
            << R"(,"proactive_options":)" << options << R"(,"proactive_wake":)" << wake
            << R"(,"proactive_available":)" << proactiveAvailable
            << R"(,"speech_queries":)" << speechQueries
            << R"(,"cell":)" << info.cell << R"(,"columns":)" << info.columns
            << R"(,"rows":)" << info.rows << R"(,"baseline":)" << info.baseline
            << R"(,"menu":[)";
        for (size_t i = 0; i < menu.size(); ++i) {
            if (i) out << ',';
            out << std::quoted(utf8(menu[i].title));
        }
        out << R"(],"samples_ms":)";
        array(out, samples);
        out << R"(,"menu_tiles":)";
        array(out, normal.tiles);
        out << R"(,"face_tiles":)";
        array(out, face.tiles);
        out << R"(,"zone_tiles":)";
        array(out, zone.tiles);
        out << R"(,"reduced_tiles":)";
        array(out, reduced.tiles);
        out << R"(,"menu_clip":)" << std::quoted(utf8(normal.first))
            << R"(,"face_clip":)" << std::quoted(utf8(face.first))
            << R"(,"zone_clip":)" << std::quoted(utf8(zone.first))
            << R"(,"end_clip":)" << std::quoted(utf8(menu.empty() ? face.last : normal.last))
            << R"(,"hold_tile":)" << holdTile
            << R"(,"alpha_hit":)" << faceHit << R"(,"corner_passthrough":)" << cornerClear
            << R"(,"ledge_error_pt":)" << ledgeError;
        if (info.schema == 7)
            out << R"(,"chain_probes":)" << hints << R"(,"chain_clear":)" << transparent
                << R"(,"chain_soft":)" << soft;
        out << "}" << std::endl;
        require(out.good(), "pack report");
    }
};

void selfTestPack(Core& core, Assets& assets, const fs::path& output) {
    PackReplay replay{core, assets, output};
    replay.run();
}
} // namespace pv
