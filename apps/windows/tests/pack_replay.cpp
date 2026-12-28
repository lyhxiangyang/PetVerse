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
    std::wstring name;
    bool faceHit = false, cornerClear = false;
    double ledgeError = 0;
    unsigned holdTile = PV_PACK_NONE;
    unsigned welcomeBubble = 0, greetBubble = 0;
    bool proactiveAvailable = false;
    unsigned speechQueries = 0;

    void start(App& app) {
        app.start();
        app.check();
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

    void inspect() {
        core.open(L":memory:");
        App app(core, assets, true, true);
        start(app);
        painted(app);
        name = core.name();
        const auto state = core.proactive();
        proactiveAvailable = (state.flags & PV_PRO_AVAILABLE) != 0;
        require(!state.options && !state.next_ms && !app.speech_.active(), "external pack armed speech");
        app.command(Command::Speak);
        app.command(Command::IdleTime);
        app.command(Command::Goodnight);
        SendMessageW(app.pet_, WM_SETFOCUS, 0, 0);
        if (!proactiveAvailable) {
            app.command(Command::Examples);
            require(!app.prompt_.window() && !core.example(PV_BUBBLE_NOTE).line_id,
                    "unconfigured pack exposed a speech example");
        } else {
            for (const auto theme : exampleOrder) {
                const auto entry = core.example(theme);
                if (!entry.line_id) continue;
                app.command(Command::Examples);
                require(app.prompt_.preview() && app.prompt_.entry().line_id == entry.line_id,
                        "external pack preview selected another line");
                SendMessageW(app.prompt_.window(), WM_CLOSE, 0, 0);
                break;
            }
        }
        speechQueries = app.testSignals_.gates + app.testSignals_.reads + app.testSignals_.readers;
        require(!speechQueries && !core.proactive().options && !app.speech_.active() && !app.safety_.active(),
                "external pack obtained consent or inspected activity");
        faceHit = body(app, at(app, .43, .42));
        cornerClear = !body(app, app.origin_);
        app.beginMenu();
        menu = test::menuItems(app.menu());
        require(menu.size() == core.info().menu_count, "menu item count");
        app.endMenu(0);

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
        app.command(Command::Large);
        require(f.size == 104 && core.support() == 7 &&
                std::abs(f.y + f.size * info.baseline / info.cell - 360) <= 1e-6,
                "resizing shifted the contact line");
        painted(app);
        app.testWindows_ = nullptr;
    }

    Sequence replay(unsigned choice, bool reduced, const wchar_t* file = nullptr, double u = 0, double v = 0) {
        core.open(L":memory:");
        App app(core, assets, true, true);
        start(app);
        if (reduced) app.command(Command::Reduce);
        if (choice) {
            app.beginMenu();
            const auto items = test::menuItems(app.menu());
            const auto& item = items.at(choice - performanceBase);
            require(item.choice == choice && app.endMenu(item.choice), "menu dispatch failed");
        } else {
            const Point point = at(app, u, v);
            if (!body(app, point)) return {};
            const auto local = MAKELPARAM(point.x - app.origin_.x, point.y - app.origin_.y);
            SendMessageW(app.pet_, WM_LBUTTONDOWN, MK_LBUTTON, local);
            require(app.gesture_.ticket() && app.gesture_.held(), "no ticket on opaque press");
            SendMessageW(app.pet_, WM_LBUTTONUP, 0, local);
            // Resolve at the real deadline, then start the evidence clock.
            app.testTime_ += app.gesture_.delay(app.now());
            require(app.resolveClick() && !app.gesture_.waiting() && !app.gesture_.ticket(),
                    "unresolved or rejected pack click");
        }
        Sequence result;
        const auto origin = app.now();
        for (const auto ms : samples) {
            app.testTime_ = origin + ms;
            SendMessageW(app.pet_, WM_TIMER, tickTimer, 0);
            painted(app);
            const auto& frame = app.frame_;
            if (!ms) {
                result.first = core.text(PV_TEXT_CLIP_ID, frame.clip);
                if (file) evidence(app.sprite_, output / file);
            }
            result.tiles.push_back(frame.physical);
        }
        result.last = core.text(PV_TEXT_CLIP_ID, app.frame_.clip);
        return result;
    }

    void bubbles() {
        // Separate preview so the first greeting has a fresh reply cursor.
        core.open(L":memory:");
        App app(core, assets, true, true);
        start(app);
        app.command(Command::Open);
        const auto card = app.panel_.window();
        const auto button = GetDlgItem(card, id(Command::Greet));
        require(card && button && !IsWindowVisible(card), "hidden greeting");
        welcomeBubble = app.panel_.bubble();
        SendMessageW(card, WM_COMMAND, MAKEWPARAM(id(Command::Greet), BN_CLICKED),
                     reinterpret_cast<LPARAM>(button));
        app.check();
        greetBubble = app.panel_.bubble();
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
        const auto& info = core.info();
        std::ofstream out(output / L"report.json", std::ios::binary);
        out << std::boolalpha << std::setprecision(14)
            << R"({"passed":true,"id":)" << std::quoted(utf8(core.text(PV_TEXT_ID)))
            << R"(,"default_name":)" << std::quoted(utf8(name))
            << R"(,"welcome_bubble":)" << welcomeBubble
            << R"(,"greet_bubble":)" << greetBubble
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
            << R"(,"ledge_error_pt":)" << ledgeError << "}" << std::endl;
        require(out.good(), "pack report");
    }
};

void selfTestPack(Core& core, Assets& assets, const fs::path& output) {
    PackReplay replay{core, assets, output, {}, {}};
    replay.run();
}
} // namespace pv
