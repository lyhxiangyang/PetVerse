#include "../src/app.hpp"
#include <fstream>
#include <set>

namespace pv {
namespace {

struct Profiles {
    Core& core;
    fs::path root;
    explicit Profiles(Core& library) : core(library) {
        GUID guid{};
        wchar_t value[40]{};
        require(SUCCEEDED(CoCreateGuid(&guid)) && StringFromGUID2(guid, value, 40), "test id");
        root = fs::temp_directory_path() / (std::wstring(L"PetVerse 独立测试 ") + value);
        require(fs::create_directory(root), "temporary profile directory");
    }
    ~Profiles() {
        core.close();
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

// The GDI+ PNG encoder. Reopen every PNG to check the actual deliverable, not
// just the in-memory DIB. The original pixels are BGRA with premultiplied alpha.
void savePng(Surface& surface, const fs::path& path, bool sprite) {
    constexpr CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
    GdiFlush();
    auto image = surface.image();
    require(image.Save(path.c_str(), &png, nullptr) == g::Ok, "PNG encoder");
    g::Bitmap saved(path.c_str());
    const int w = surface.width(), h = surface.height();
    require(saved.GetLastStatus() == g::Ok && saved.GetWidth() == static_cast<UINT>(w) &&
                saved.GetHeight() == static_cast<UINT>(h), "PNG dimensions");
    g::BitmapData bits{};
    g::Rect rect(0, 0, w, h);
    require(saved.LockBits(&rect, g::ImageLockModeRead, PixelFormat32bppPARGB, &bits) == g::Ok,
            "PNG decode");
    int clear = 0, soft = 0, solid = 0, dark = 0, violet = 0, mismatches = 0;
    for (int y = 0; y < h; ++y) {
        const auto* row = reinterpret_cast<const Pixel*>(static_cast<BYTE*>(bits.Scan0) + bits.Stride * y);
        for (int x = 0; x < w; ++x) {
            const auto p = row[x];
            const auto before = surface.pixels()[y * w + x];
            if (!p.premultiplied() || p.a != before.a ||
                std::abs(p.b - before.b) > 2 || std::abs(p.g - before.g) > 2 ||
                std::abs(p.r - before.r) > 2) ++mismatches;
            if (!p.a) ++clear;
            else if (p.a < 255) ++soft;
            else {
                ++solid;
                if (p.g < 140) ++dark;
                if (p.b > p.g + 26 && p.b > p.r + 10) ++violet;
            }
        }
    }
    saved.UnlockBits(&bits);
    require(!mismatches, "PNG alpha/color round trip");
    require(clear > 0 && solid > w * h / 12 && dark > 35 && violet > 50, "PNG empty or missing artwork");
    if (sprite) require(soft > 15 && clear > w * h / 10, "pet transparency missing");
}

void savePanel(const Panel& panel, const fs::path& path) {
    const auto window = panel.window();
    require(window && !IsWindowVisible(window), "test popup must be hidden");
    RECT size{};
    GetClientRect(window, &size);
    Surface image(size.right, size.bottom);
    require(SendMessageW(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(image.dc()),
                         PRF_CLIENT | PRF_CHILDREN) != 0, "panel paint");
    auto mask = CreateRectRgn(0, 0, 0, 0);
    require(mask && GetWindowRgn(window, mask) != ERROR, "panel shape");
    GdiFlush();
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            auto& p = image.pixels()[y * image.width() + x];
            if (PtInRegion(mask, x, y)) p.a = 255;
            else p = {};
        }
    }
    DeleteObject(mask);
    savePng(image, path, false);
}

void checkTiles(const Assets& assets) {
    std::vector<Pixel> tile(96 * 96);
    for (unsigned i = 0; i < tileCount; ++i) {
        rasterize(assets.atlas.data(), i, tile.data(), 96, false, false);
        int ink = 0, clear = 0;
        for (const auto& p : tile) {
            require(p.premultiplied(), "bad atlas premultiplication");
            if (p.a >= 220) ++ink;
            else if (!p.a) ++clear;
        }
        require(ink > 800 && clear > 800, "missing or opaque atlas tile");
    }
}

} // namespace

// All synthetic messages are addressed directly to this hidden application.
// No input injection API, desktop pixel source, foreground switch or real clock.
struct SelfTest {
    App& app;
    const fs::path& output;
    unsigned actions = 0;

    void observe() {
        app.check();
        const auto& f = app.frame_;
        if (!f.adopted) return;
        constexpr unsigned starts[]{0, 4, 8, 18, 25, 30, 34, 42, 47};
        require(f.action >= 1 && f.action <= 8 && f.tile >= starts[f.action - 1] &&
                    f.tile < starts[f.action], "action/tile mismatch");
        actions |= 1U << (f.action - 1);
        require(!IsWindowVisible(app.pet_) && !IsWindowVisible(app.effect_) && !app.tray_,
                "test exposed a window or tray icon");
    }
    LRESULT send(UINT message, WPARAM wp = 0, LPARAM lp = 0) {
        const auto result = SendMessageW(app.pet_, message, wp, lp);
        observe();
        return result;
    }
    void command(Command code) { send(WM_COMMAND, id(code)); }
    void click(Command code) {
        const HWND card = app.panel_.window();
        auto child = GetDlgItem(card, id(code));
        require(child && !IsWindowVisible(card), "missing native button");
        SendMessageW(card, WM_COMMAND, MAKEWPARAM(id(code), BN_CLICKED), reinterpret_cast<LPARAM>(child));
        observe();
    }
    void key(UINT code) {
        MSG message{};
        message.hwnd = app.panel_.edit() ? app.panel_.edit() : app.panel_.window();
        message.message = WM_KEYDOWN;
        message.wParam = code;
        require(app.panel_.translate(message), "card shortcut");
        observe();
    }
    void pointer(UINT message, Point absolute, Time dt) {
        app.testTime_ += dt;
        send(message, message == WM_LBUTTONUP ? 0 : MK_LBUTTON,
             MAKELPARAM(absolute.x - app.origin_.x, absolute.y - app.origin_.y));
    }
    Point center() const {
        return {app.origin_.x + app.sprite_.width() / 2, app.origin_.y + app.sprite_.height() / 2};
    }
    void tick(Time dt = 16) {
        app.testTime_ += dt;
        send(WM_TIMER, tickTimer);
    }
    void waitFor(unsigned action) {
        for (int n = 0; app.frame_.action != action && n < 400; ++n) tick();
        require(app.frame_.action == action, "action timeout");
    }
    void adoption();
    void gestures();
    void interaction();
    void falling();
    void settings();
};

void SelfTest::adoption() {
    require(app.panel_.view() == View::Adoption && !app.frame_.adopted, "first launch");
    auto edit = app.panel_.edit();
    require(SetWindowTextW(edit, std::wstring(25, L'月').c_str()) != FALSE, "nickname edit");
    click(Command::Adopt);
    require(app.panel_.hasError() && !app.frame_.adopted, "invalid nickname accepted");
    SetWindowTextW(edit, L"小星团");
    savePanel(app.panel_, output / L"adoption.png");
    click(Command::Adopt);
    require(app.frame_.adopted && app.panel_.view() == View::Hidden && app.core_.name() == L"小星团",
            "adopt nickname");
    require(!app.core_.namePet(false, L"重复") && app.core_.name() == L"小星团", "duplicate adoption");
    waitFor(1);
    require(app.sprite_.width() == 96 && std::abs(app.frame_.y - 624) < .1, "first landing");
    savePng(app.sprite_, output / L"pet.png", true);
    const auto style = GetWindowLongPtrW(app.pet_, GWL_EXSTYLE);
    constexpr auto flags = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST;
    require((style & flags) == flags && !(style & WS_EX_TRANSPARENT) &&
                (GetWindowLongPtrW(app.effect_, GWL_EXSTYLE) & WS_EX_TRANSPARENT), "layered styles");
    require(send(WM_MOUSEACTIVATE) == MA_NOACTIVATE, "pet activation");
    const auto body = center();
    for (int n = 0; n < 20; ++n) {
        require(send(WM_NCHITTEST, 0, MAKELPARAM(app.origin_.x, app.origin_.y)) == HTTRANSPARENT,
                "transparent corner");
        require(send(WM_NCHITTEST, 0, MAKELPARAM(body.x, body.y)) == HTCLIENT, "solid body click");
    }
}

void SelfTest::gestures() {
    const auto start = center();
    const auto mood = app.frame_.mood;
    const auto* pixels = app.sprite_.pixels();
    std::vector<Pixel> old(pixels, pixels + 96 * 96);
    pointer(WM_LBUTTONDOWN, start, 1);
    require(std::memcmp(old.data(), app.sprite_.pixels(), old.size() * sizeof(Pixel)) != 0 &&
                app.frame_.mood == mood && !app.feedback_, "press response without pat");
    pointer(WM_MOUSEMOVE, {start.x + 1, start.y + 1}, 15);
    pointer(WM_LBUTTONUP, start, 15);
    app.testTime_ += 450;
    send(WM_TIMER, clickTimer);
    require(!app.feedback_ && app.frame_.mood == mood, "pat fired before double-click deadline");
    app.testTime_ += 21;
    send(WM_TIMER, clickTimer);
    require(app.feedback_ && app.frame_.action == 4, "single pat");
    app.testTime_ += 120;
    send(WM_TIMER, effectTimer);
    Surface combined(96, 128);
    {
        auto result = combined.image();
        auto pet = app.sprite_.image();
        auto effect = app.sparkle_.image();
        g::Graphics graphics(&result);
        graphics.Clear(g::Color(0, 0, 0, 0));
        graphics.DrawImage(&pet, 0, 32, 96, 96);
        graphics.DrawImage(&effect, 0, 0, 96, 48);
    }
    require(std::any_of(combined.pixels(), combined.pixels() + 96 * 32,
                        [](Pixel p) { return p.a > 120; }), "missing heart and stars");
    savePng(combined, output / L"pat.png", true);
    app.testTime_ += effectDuration;
    send(WM_TIMER, effectTimer);
    require(!app.feedback_, "feedback did not expire");
    waitFor(1);
    pointer(WM_LBUTTONDOWN, start, 10);
    pointer(WM_LBUTTONUP, start, 30);
    send(WM_RBUTTONDOWN);
    app.testTime_ += 600;
    send(WM_TIMER, clickTimer);
    require(!app.feedback_ && !app.gesture_.waiting(), "context menu fired pat");
}

void SelfTest::interaction() {
    const auto body = center();
    pointer(WM_LBUTTONDOWN, body, 10);
    pointer(WM_LBUTTONUP, body, 30);
    pointer(WM_LBUTTONDOWN, body, 180);
    pointer(WM_LBUTTONUP, body, 20);
    require(app.panel_.view() == View::Chat && !app.feedback_ && !app.gesture_.waiting(),
            "double click must only open chat");
    for (int group = 0; group < 3; ++group) {
        std::set<std::wstring> lines;
        for (int i = 0; i < 4; ++i) {
            click(static_cast<Command>(id(Command::Greet) + group));
            lines.insert(app.panel_.text());
            if (!i && !group) {
                savePanel(app.panel_, output / L"chat.png");
                // A greeting may also start the brief touch.pat animation.
                // Only a stable chat pose should have no outstanding frame.
                for (int n = 0; app.frame_.action > 2 && n < 120; ++n) tick();
                require(app.frame_.action <= 2 && !app.frame_.next_ms, "chat should stop idle timer");
                app.testTime_ += 360000;
                require(app.settleIdle() == 360000 && !app.settleIdle(), "idle time counted incorrectly");
            }
        }
        require(lines.size() == 4, "local reply rotation");
    }
    key(VK_ESCAPE);
    require(app.panel_.view() == View::Hidden, "Escape to close");
    command(Command::Open);
    click(Command::Dismiss);
    require(!app.panel_.window(), "explicit close");
    auto list = app.menu();
    const bool complete = GetMenuState(list, id(Command::Rename), MF_BYCOMMAND) != UINT(-1) &&
                          GetMenuState(list, id(Command::Find), MF_BYCOMMAND) != UINT(-1) &&
                          GetMenuState(list, id(Command::Exit), MF_BYCOMMAND) != UINT(-1);
    DestroyMenu(list);
    require(complete, "context menu commands");
    command(Command::Sit);
    require(app.frame_.action == 2, "sit");
    command(Command::Stand);
    require(app.frame_.action == 1, "stand");
    command(Command::Walk);
    require(app.frame_.action == 3, "walk");
    command(Command::Stand);
}

void SelfTest::falling() {
    for (const int sign : {1, -1}) {
        pointer(WM_LBUTTONDOWN, center(), 1);
        pointer(WM_MOUSEMOVE, {448, 108}, 150);
        pointer(WM_MOUSEMOVE, {448 + sign * 30, 108}, 50);
        require(app.gesture_.dragging() && app.frame_.action == 5, "drag hold");
        const double x = app.frame_.x;
        pointer(WM_LBUTTONUP, {448 + sign * 30, 108}, 10);
        require(app.frame_.action == 6 && !app.gesture_.waiting(), "drop without click");
        waitFor(7);
        if (sign > 0) savePng(app.sprite_, output / L"glide.png", true);
        waitFor(8);
        const double travel = (app.frame_.x - x) * sign;
        require(travel > 0 && travel <= app.frame_.size * 5 / 6 + .1, "throw direction or limit");
        waitFor(1);
    }
    for (int i = 0; i < 1196; ++i)
        require(app.core_.step(250).action != 3, "autonomous walk within 299 s after drag");
    command(Command::Walk);
    require(app.frame_.action == 3, "manual walk during cooldown");
    pointer(WM_LBUTTONDOWN, center(), 10);
    pointer(WM_MOUSEMOVE, {388, 100}, 150);
    pointer(WM_LBUTTONUP, {388, 100}, 80);
    waitFor(7);
    pointer(WM_LBUTTONDOWN, center(), 10);
    pointer(WM_MOUSEMOVE, {388, 648}, 150);
    require(app.frame_.action == 5, "re-grab during glide");
    const auto x = app.frame_.x;
    send(WM_CAPTURECHANGED);
    for (int i = 0; i < 120 && app.frame_.action != 8; ++i) {
        tick();
        require(app.frame_.action != 7, "unexpected low glide");
    }
    require(app.frame_.action == 8 && app.frame_.x == x && !app.gesture_.held(),
            "lost capture should stop inertia");
    waitFor(1);
    require(actions == 0xff, "eight actions");
}

void SelfTest::settings() {
    command(Command::Rename);
    require(app.panel_.nickname() == L"小星团", "rename initial value");
    SetWindowTextW(app.panel_.edit(), L"  ");
    click(Command::Save);
    require(app.panel_.hasError() && app.core_.name() == L"小星团", "blank rename");
    SetWindowTextW(app.panel_.edit(), L"月亮糖");
    savePanel(app.panel_, output / L"rename.png");
    key(VK_RETURN);
    require(app.core_.name() == L"月亮糖" && !app.panel_.window(), "rename saved");
    command(Command::Help);
    savePanel(app.panel_, output / L"help.png");
    click(Command::Close);
    command(Command::Pause);
    command(Command::Reduce);
    command(Command::Large);
    app.screen_ = {nullptr, {-1920, -1080, 0, 0}, {144}};
    command(Command::Find);
    require(app.origin_.x >= -1920 && app.origin_.x <= -156 && app.origin_.y == -156 &&
                app.sprite_.width() == 156 && app.frame_.paused && app.frame_.reduced, "DPI recovery");
    savePng(app.sprite_, output / L"pet-150.png", true);
    app.testTime_ += 361000;
    require(app.settleIdle() == 361000 && !app.settleIdle(), "pause clock");
    command(Command::Pat);
    require(!app.feedback_, "reduced motion");
    send(WM_POWERBROADCAST, PBT_APMSUSPEND);
    app.testTime_ += 10000;
    send(WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC);
    require(!app.suspended_, "power resume");
    command(Command::Exit);
    require(app.quitting_, "exit command");
}

void selfTest(Core& core, Assets& assets, const fs::path& output) {
    checkPortable();
    checkTiles(assets);
    Profiles profiles(core);
    const auto file = profiles.root / L"星月档案.sqlite3";
    core.open(file);
    {
        App app(core, assets, true);
        app.start();
        SelfTest test{app, output};
        test.adoption();
        test.gestures();
        test.interaction();
        test.falling();
        test.settings();
    }
    for (int i = 0; i < 3; ++i) {
        core.open(file);
        App app(core, assets, true);
        app.start();
        const auto f = core.step();
        require(f.adopted && f.paused && f.reduced && f.size == 104 && core.name() == L"月亮糖",
                "profile reopen");
    }
    core.open(profiles.root / L"默认名称.sqlite3");
    {
        App app(core, assets, true);
        app.start();
        SelfTest{app, output}.click(Command::Adopt);
        require(core.name() == L"星月", "blank adoption should use default name");
    }
    core.close();
    std::ofstream report(output / L"report.json");
    report << R"({"passed":true,"abi":1,"tiles":47,"actions":8,"replies":12,"reopens":3,)"
              R"("panels":4,"hidden":true,"clockTestMs":360000,"pngs":8})" << std::endl;
    require(report.good(), "test report");
}

} // namespace pv
