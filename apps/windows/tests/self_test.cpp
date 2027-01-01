#include "../src/app.hpp"
#include "../src/welcome.hpp"
#include "../src/panel_art.hpp"
#include "motion.hpp"
#include "desktop_cases.hpp"
#include "play.hpp"
#include "roam_contacts.hpp"
#include "ledge_failures.hpp"
#include "answers.hpp"
#include "chain_cases.hpp"
#include "blow_cases.hpp"
#include "ground_cases.hpp"
#include "life.hpp"
#include "dialogue.hpp"
#include "menu.hpp"
#include "companion_checks.hpp"
#include "upgrade.hpp"
#include "prompt.hpp"
#include <bitset>
#include <fstream>
#include <set>

namespace pv {
namespace {

struct Profiles {
    Core& core;
    fs::path root;
    Profiles(Core& library, const fs::path& output) : core(library) {
        GUID guid{};
        wchar_t value[40]{};
        require(SUCCEEDED(CoCreateGuid(&guid)) && StringFromGUID2(guid, value, 40), "test id");
        root = output / (std::wstring(L"PetVerse 独立测试 ") + value);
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
void savePng(Surface& surface, const fs::path& path, bool sprite, bool aqua = false) {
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
    int clear = 0, soft = 0, solid = 0, dark = 0, violet = 0, cyan = 0, mismatches = 0;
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
                if (p.g > p.r + 40 && p.b > p.r + 40) ++cyan;
            }
        }
    }
    saved.UnlockBits(&bits);
    require(!mismatches, "PNG alpha/color round trip");
    require(clear > 0 && solid > w * h / 12 && dark > 35 && (aqua ? cyan : violet) > 50, "PNG empty or missing artwork");
    if (sprite) require(soft > 15 && clear > w * h / 10, "pet transparency missing");
}

void saveWindow(HWND window, const fs::path& path, const fs::path& dark = {},
                const fs::path& light = {}, bool aqua = false) {
    require(window && !IsWindowVisible(window), "test popup must be hidden");
    RECT size{};
    GetClientRect(window, &size);
    Surface image(size.right, size.bottom);
    require(SendMessageW(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(image.dc()),
                         PRF_CLIENT | PRF_CHILDREN) != 0, "panel paint");
    auto mask = CreateRectRgn(0, 0, 0, 0);
    require(mask && GetWindowRgn(window, mask) != ERROR, "panel shape");
    GdiFlush();
    const auto pixels = test::coverage(mask, image.width(), image.height());
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            auto& p = image.pixels()[y * image.width() + x];
            if (pixels[y * image.width() + x]) p.a = 255;
            else p = {};
        }
    }
    DeleteObject(mask);
    savePng(image, path, false, aqua);
    for (const auto& variant : {dark, light}) {
        if (variant.empty()) continue;
        // Compare the actual native-window silhouette on a synthetic dark
        // backdrop. This is not a second skin or an OS appearance switch.
        Surface board(image.width() + 64, image.height() + 64);
        {
            auto bitmap = board.image();
            g::Graphics canvas(&bitmap);
            canvas.Clear(g::Color(0, 0, 0, 0));
            art::Path backdrop(0, 0);
            backdrop.rounded(0, 0, static_cast<float>(board.width()), static_cast<float>(board.height()), 24);
            art::wash(canvas, backdrop, variant == light ? 0xfcfaf8 : 0x14182b,
                      variant == light ? 0xeaeaf2 : 0x333351, 0, static_cast<float>(board.height()));
        }
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const auto p = image.pixels()[y * image.width() + x];
                if (p.a) board.pixels()[(y + 32) * board.width() + x + 32] = p;
            }
        }
        savePng(board, variant, false);
    }
}

void savePanel(const Panel& panel, const fs::path& path, const fs::path& dark = {},
               const fs::path& light = {}) {
    saveWindow(panel.window(), path, dark, light);
}

unsigned checkTiles(const Assets& assets, const PvPackInfo& info) {
    require(info.cell == 256 && info.columns == 16 && info.rows == 16 && info.clip_count == actionCount && info.baseline == 250 &&
                info.logical_count == tileCount && info.physical_count == info.columns * info.rows,
            "unexpected bundled atlas metadata");
    std::bitset<physicalTiles> decoded;
    unsigned checked = 0;
    std::vector<Pixel> tile(96 * 96), reflected(96 * 96);
    for (unsigned i = 0; i < tileCount; ++i) {
        decoded.set(expectedPhysical(i));
        rasterize(assets.atlas, expectedPhysical(i), tile.data(), 96, false, false);
        rasterize(assets.atlas, expectedPhysical(i), reflected.data(), 96, true, false);
        int ink = 0, clear = 0;
        for (int y = 0; y < 96; ++y) for (int x = 0; x < 96; ++x) {
            const auto& p = tile[y * 96 + x];
            const auto& mirror = reflected[y * 96 + 95 - x];
            require(p.premultiplied() && !std::memcmp(&p, &mirror, sizeof(Pixel)), "bad atlas mirror");
            require(hasInk(reflected.data(), 96, 95 - x, y) == (p.a != 0), "mirror alpha hit");
            if (p.a >= 220) ++ink;
            else if (!p.a) ++clear;
        }
        const bool peek = i >= starts[11] && i < starts[12];
        require(ink > (peek ? 280 : 800) && clear > 800, "missing or opaque atlas tile");
        if (!peek) {
            require(hasInk(tile.data(), 96, 48, 64) && hasInk(reflected.data(), 96, 48, 64),
                    "pointer visibility probe missed the body");
        }
        if (i >= 95 && i <= 118) {
            for (const auto size : {96, 104, 144, 156}) {
                std::vector<Pixel> body(size * size);
                for (const bool left : {false, true}) {
                    rasterize(assets.atlas, expectedPhysical(i), body.data(), size, left, false);
                    const auto testZone = [&](test::Touch point) {
                        const auto p = point.local(size, left);
                        require(hasInk(body.data(), size, p.x, p.y), "mapped touch zone missed ink");
                    };
                    if (i >= 103 && i < 111) for (const auto& point : test::loaf) testZone(point);
                    else for (const auto& point : test::front) testZone(point);
                }
            }
        }
        if (!transitionCell(i) || i >= 211) ++checked;
    }
    require(decoded.all() && assets.atlas.bytes() < physicalTiles * info.cell * info.cell * sizeof(Pixel), "atlas cache size");
    return checked;
}

struct Evidence {
    test::LifeEvidence life;
    test::Dialogue dialogue;
    std::bitset<actionCount> actions;
    std::set<unsigned> transitions;
    test::WindowResults windows;
    unsigned replies = 0, reopens = 0, panels = 0, pngs = 0;
    test::Glides glides;
    Time gate = 0, pointerDelay = 0;
    std::bitset<4> swats;
    unsigned performanceTiles = 0, touches = 0;
    unsigned transitionTouches = 0, autonomous = 0;
    Time idle = 0, activity = 0;
    test::Trajectories paths{};
    bool hidden = true;
};

} // namespace

void test::saveGuide(Panel& panel, PlayTips tips, const fs::path& folder, const std::string& prefix) {
    const auto title = caption(panel.window());
    const auto basic = title.find(L"碰泡泡帮它托起。");
    const auto rhythm = title.find(L"看它敲完，轻点一下，再在亮圈里敲三下。");
    const auto jump = title.find(L"它会自己跳到邻窗。起跳前摸摸就留下。跳起后还能拖住它。");
    const auto manual = title.find(keyboardName);
    require(panel.view() == View::Help && !IsWindowVisible(panel.window()) &&
            (basic != std::wstring::npos) == tips.bubble() &&
            (rhythm != std::wstring::npos) == tips.rhythm() &&
            (jump != std::wstring::npos) == tips.travel() &&
            (!tips.enabled || std::min({basic, rhythm, jump}) < manual) &&
            (tips.enabled != 7 || title.find(L"碰泡泡帮它托起。看它敲完，轻点一下，再在亮圈里敲三下。") !=
                                   std::wstring::npos), "missing or unsupported guide hints");
    fs::create_directories(folder);
    for (unsigned dpi : {96u, 144u, 192u, 0u}) {
        const auto area = dpi ? Area{0,0,1400,1100} : Area{0,0,380,400};
        panel.position({nullptr, area, {dpi ? dpi : 192u}}, {}, 0);
        RECT rect{};
        require(GetWindowRect(panel.window(), &rect) && rect.left >= 0 && rect.top >= 0 &&
                rect.right <= area.right && rect.bottom <= area.bottom, "guide overflow");
        // On a narrow display the existing reading control remains available.
        if (dpi && tips.enabled == 7)
            require(!FindWindowExW(panel.window(), nullptr, L"Edit", nullptr), "bundled guide no longer fits");
        const auto path = folder / (prefix + "-help-" + std::to_string(tips.enabled) + "-" +
                                    (dpi ? std::to_string(dpi) : "narrow") + ".png");
        require(!fs::exists(path), "duplicate guide evidence");
        savePanel(panel, path);
    }
}

// All synthetic messages are addressed directly to this hidden application.
// No input injection API, desktop pixel source, foreground switch or real clock.
struct SelfTest {
    App& app;
    const fs::path& output;
    Evidence& evidence;

    void capture(const wchar_t* file) {
        savePanel(app.panel_, output / file);
        ++evidence.panels;
        ++evidence.pngs;
    }
    void capture(const wchar_t* file, Surface& image) {
        savePng(image, output / file, true);
        ++evidence.pngs;
    }

    void observe() {
        app.check();
        evidence.hidden = !IsWindowVisible(app.pet_) && !IsWindowVisible(app.effect_) && !app.tray_ &&
                          (!app.panel_.window() || !IsWindowVisible(app.panel_.window()));
        require(evidence.hidden, "test exposed a window or tray icon");
        const auto& f = app.frame_;
        if (!f.adopted) return;
        test::checkFrame(f);
        if (transition(f)) evidence.transitions.insert(f.tile);
        else evidence.actions.set(actionIndex(f.action));
    }
    LRESULT send(UINT message, WPARAM wp = 0, LPARAM lp = 0) {
        const auto result = SendMessageW(app.pet_, message, wp, lp);
        observe();
        return result;
    }
    void command(Command code) {
        KeyboardTest::command(app, code);
        observe();
    }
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
    void mouse(Point absolute) {
        send(WM_MOUSEMOVE, 0, MAKELPARAM(absolute.x - app.origin_.x, absolute.y - app.origin_.y));
    }
    Point center() const {
        return {app.origin_.x + app.sprite_.width() / 2, app.origin_.y + app.sprite_.height() / 2};
    }
    // Cropped and airborne poses can have a transparent tile center.
    Point grip() {
        const int n = app.sprite_.width();
        for (int y = app.screen_.scale.pixels(36); y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                if (app.sprite_.pixels()[y * n + x].a < 220) continue;
                const Point ink{app.origin_.x + x, app.origin_.y + y};
                require(send(WM_NCHITTEST, 0, MAKELPARAM(ink.x, ink.y)) == HTCLIENT, "visible grip");
                return ink;
            }
        }
        throw std::runtime_error("no visible grip");
    }
    void tick(Time dt = 16) {
        app.testTime_ += dt;
        send(WM_TIMER, app.timerId(tickTimer));
    }
    void waitFor(unsigned action) {
        for (int n = 0; app.frame_.action != action && n < 400; ++n) tick();
        test::original(*this, action);
    }
    void directPat() {
        const auto side = app.sprite_.width();
        const Point point{side / 2, side / 4};
        require(app.hit({app.origin_.x + point.x, app.origin_.y + point.y}), "head alpha");
        const auto ticket = app.core_.probe(frame(), point, side);
        require(ticket && app.touch(ticket) && frame().has(PV_FLAG_PAT), "direct contact");
        observe();
    }
    void companionMenu(Command command, const char* target = nullptr, bool sameNames = false);
    Epoch openContact(Command expected, bool rightPress);
    void menuTouches();
    void saveNotices(const fs::path& file);
    void identityCard(const PvIdentity& identity, bool captureCard);
    void newForm();
    void effects();
    static test::CompanionEvidence companions(Core& core, Assets& assets, const fs::path& root,
                                               const fs::path& output, Evidence& proof);
    void adoption();
    void form(const wchar_t* name);
    void hover();
    void gestures();
    void zones();
    void transitions();
    void transitionTouches();
    std::vector<Pixel> sprite() const;
    void enter() { mouse(grip()); }
    void leave() { send(WM_MOUSELEAVE); }
    void cursor(Point p, int code, bool hand);
    void interaction();
    void falling();
    void play();
    void windows();
    void ledgeHighFive();
    void localInput();
    void performances();
    void perform(const test::Show& show);
    void highFive();
    void showImage(const test::Show& show) { capture(show.image, app.sprite_); }
    void image(const wchar_t* file) { capture(file, app.sprite_); }
    void toss(int x, int y, int dx, int dy, Time ms);
    void drop(int x = test::dropX, int y = test::dropY, bool cancelCapture = false);
    void scene(const wchar_t* name, const WindowSnapshot& list);
    const Frame& frame() const { return app.frame_; }
    PvLifeSnapshot life() const {
        const auto snapshot = app.core_.life();
        require(snapshot.days && snapshot.mood == frame().mood, "missing or stale Life snapshot");
        return snapshot;
    }
    void sleep() { send(WM_POWERBROADCAST, PBT_APMSUSPEND); }
    void lock(bool locked) {
        send(WM_WTSSESSION_CHANGE, locked ? WTS_SESSION_LOCK : WTS_SESSION_UNLOCK);
    }
    void display(bool on) {
        POWERBROADCAST_SETTING setting{};
        setting.PowerSetting = GUID_SESSION_DISPLAY_STATUS;
        setting.DataLength = sizeof(DWORD);
        setting.Data[0] = static_cast<BYTE>(on);
        send(WM_POWERBROADCAST, PBT_POWERSETTINGCHANGE, reinterpret_cast<LPARAM>(&setting));
    }
    void gap(Time ms) {
        const auto samples = reads();
        app.testTime_ += ms;
        app.testCalendar_.unixMs += ms;
        send(WM_TIMER, app.timerId(tickTimer));
        send(WM_TIMER, app.timerId(clickTimer));
        app.serviceTimer();
        require(app.visibility_.hidden() && !delay() && !app.timer_.active() && reads() == samples &&
                !app.feedback_ && !app.gesture_.ticket() && !app.gesture_.held() && !app.gesture_.waiting(),
                "timer, click or geometry during silence");
    }
    void wake() {
        send(WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC);
        send(WM_POWERBROADCAST, PBT_APMRESUMESUSPEND);
    }
    void dateAt(std::int64_t elapsed) {
        app.testCalendar_ = {1704067200000LL + elapsed, -300};
        command(Command::Open);
        require(app.panel_.status_ == statusLine(life()), "stale date on chat open");
        click(Command::Dismiss);
    }
    void visibility();
    void dialogue();
    void bubbles();
    void rewards();
    void reunion() {
        test::oneReunion(*this, evidence.life);
        require(app.panel_.view() == View::Hidden && !app.feedback_, "automatic UI on reunion");
        test::sleepAndWake(*this);
        tick(749);
        pointer(WM_LBUTTONDOWN, grip(), 0);
        require(app.gesture_.ticket() && !(life().flags & test::reunion),
                "press did not cancel pending reunion");
        send(WM_CAPTURECHANGED);
        tick(2);
        require(!(life().flags & test::reunion) && !life().reward_left_ms, "press replayed or rewarded");
        for (const auto ms : {749u, 750u}) {
            test::sleepAndWake(*this);
            tick(ms);
            require(life().flags & test::reunion, "menu interruption setup");
            app.beginMenu();
            require(!(life().flags & test::reunion) && !delay(), "menu retained reunion");
            app.endMenu(app.menuEpoch_, app.menuSerial_, 0);
            tick(800);
            require(!(life().flags & test::reunion), "menu dismissal replayed reunion");
        }
    }
    static void startup(Core& core, Assets& assets, const fs::path& directory, Evidence& proof,
                        const fs::path& file);
    std::uint64_t support() const { return app.core_.support(); }
    bool handActive() const { return app.handActive_; }
    unsigned reads() const { return app.testReads_; }
    Time delay() const { return app.nextWake(app.now()); }
    void area(Area work) {
        app.screen_ = {nullptr, work, test::scale};
        command(Command::Find);
    }
    void settings();
};

void SelfTest::form(const wchar_t* name) {
    auto& panel = app.panel_;
    auto& checks = evidence.dialogue;
    const auto folder = output / L"forms";
    fs::create_directories(folder);
    const auto previous = panel.nickname();
    const auto window = panel.window();
    const auto edit = panel.edit();
    const auto spec = art::form(panel.view());
    for (const unsigned dpi : {96u, 144u, 192u}) {
        const Monitor screen{nullptr, {-1440, -1200, 0, 0}, {dpi}};
        panel.position(screen, {}, 0);
        RECT bounds{};
        require(panel.scale_.dpi == dpi && GetWindowRect(window, &bounds) &&
                bounds.right - bounds.left == panel.px(spec.width) &&
                bounds.bottom - bounds.top == panel.px(spec.height) && bounds.left >= -1440 &&
                bounds.top >= -1200 && bounds.right <= 0 && bounds.bottom <= 0, "form DPI or work area");
        checks.controls(window);
        if (panel.view() == View::Adoption) require(panel.textFits_, "compact guide clipped");
        if (edit) {
            require(edit == panel.edit() && panel.nickname() == previous && !panel.hasError(),
                    "lost input after rescaling");
            Surface field(8, 8);
            const auto brush = SendMessageW(window, WM_CTLCOLOREDIT,
                reinterpret_cast<WPARAM>(field.dc()), reinterpret_cast<LPARAM>(edit));
            RECT r{};
            GetClientRect(edit, &r);
            const auto face = SendMessageW(edit, WM_GETFONT, 0, 0);
            auto old = SelectObject(field.dc(), reinterpret_cast<HFONT>(face));
            SIZE extent{};
            const bool measured = GetTextExtentPoint32W(field.dc(), previous.c_str(),
                static_cast<int>(previous.size()), &extent) != FALSE;
            SelectObject(field.dc(), old);
            require(brush == reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH)) &&
                    GetBkColor(field.dc()) == RGB(255, 255, 255) && GetTextColor(field.dc()) == RGB(54, 38, 82) &&
                    measured && extent.cy <= r.bottom && extent.cx < r.right, "edit background or type metrics");
            SendMessageW(edit, WM_IME_STARTCOMPOSITION, 0, 0);
            MSG composing{};
            composing.hwnd = edit;
            composing.message = WM_KEYDOWN;
            for (const UINT code : {VK_RETURN, VK_ESCAPE, VK_TAB}) {
                composing.wParam = code;
                require(panel.composing_ && !panel.translate(composing), "shortcut interrupted composition");
            }
            SendMessageW(edit, WM_IME_ENDCOMPOSITION, 0, 0);
            require(!panel.composing_ && panel.nickname() == previous, "composition changed nickname");
            ++checks.compositionChecks;
        } else require(panel.textFits_ && !panel.reading_, "bundled guide did not fit both pages");
        key(VK_TAB);
        savePanel(panel, folder / (std::wstring(name) + L"-" + std::to_wstring(dpi) + L".png"));
        ++checks.formScales;
    }
    panel.position({nullptr, {10, 24, 258, 354}, {192}}, {}, 0);
    RECT cramped{};
    require(GetWindowRect(window, &cramped) && cramped.left >= 10 && cramped.top >= 24 &&
            cramped.right <= 258 && cramped.bottom <= 354, "narrow work area overflow");
    if (!edit) {
        auto help = std::exchange(app.assets_.help, std::wstring(1200, L'星'));
        panel.refresh();
        checks.longHelp = panel.reading_ && !panel.textFits_ &&
            (GetWindowLongPtrW(panel.reading_, GWL_STYLE) & WS_VSCROLL) &&
            GetWindowTextLengthW(panel.reading_) == 1200;
        app.assets_.help = std::move(help);
        require(checks.longHelp, "native fallback truncated long guide");
    }
    panel.position(app.screen_, {}, 0);
    require(!panel.reading_ && panel.nickname() == previous, "failed to restore form");
}

void SelfTest::adoption() {
    require(app.panel_.view() == View::Adoption && !app.frame_.adopted, "first launch");
    auto edit = app.panel_.edit();
    require(SetWindowTextW(edit, std::wstring(25, L'月').c_str()) != FALSE, "nickname edit");
    click(Command::Adopt);
    require(app.panel_.hasError() && !app.frame_.adopted, "invalid nickname accepted");
    SetWindowTextW(edit, L"小星团");
    form(L"adoption");
    capture(L"adoption.png");
    click(Command::Adopt);
    require(app.frame_.adopted && app.panel_.view() == View::Hidden && app.core_.name() == L"小星团",
            "adopt nickname");
    require(app.core_.namePet(0, false, L"重复") != PV_PACK_OK && app.core_.name() == L"小星团", "duplicate adoption");
    waitFor(15);
    require(app.sprite_.width() == 96 && std::abs(app.frame_.y - 624) < .1, "first landing");
    capture(L"pet.png", app.sprite_);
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

void SelfTest::hover() {
    const auto body = center();
    const auto mood = app.frame_.mood;
    mouse(app.origin_);
    require(!app.hover_.inside() && app.frame_.action == 15, "transparent hover");
    mouse(body);
    require(app.hover_.inside() && frame().has(PV_FLAG_HOVER_PENDING) &&
                frame().action == 15 && delay() && delay() <= 200, "missing local hover gate");
    tick(199);
    send(WM_MOUSELEAVE);
    require(!app.hover_.inside() && !frame().has(PV_FLAG_HOVER_PENDING | PV_FLAG_HOVER_GREETING),
            "early departure kept a hover");
    mouse(body);
    tick(199);
    pointer(WM_LBUTTONDOWN, body, 0);
    require(!frame().has(PV_FLAG_HOVER_PENDING | PV_FLAG_HOVER_GREETING) && app.gesture_.ticket(),
            "press failed to cancel pending hover");
    send(WM_CANCELMODE);
    const auto entered = app.now();
    mouse({body.x + 1, body.y});
    require(frame().has(PV_FLAG_HOVER_PENDING), "cancelled hover charged cooldown");
    for (int i = 0; i < 200; ++i) {
        ++app.testTime_;
        app.serviceTimer();
        if (frame().has(PV_FLAG_HOVER_GREETING)) break;
    }
    evidence.gate = app.now() - entered;
    require(evidence.gate == 200 && frame().has(PV_FLAG_HOVER_GREETING) && frame().action == 17,
            "input traffic starved or accelerated the hover clock");
    tick(375);
    require(app.frame_.action == 17 && app.frame_.tile > 111, "hover did not animate");
    capture(L"hover.png", app.sprite_);
    mouse({body.x + 1, body.y + 1});
    send(WM_MOUSELEAVE);
    tick(625);
    require(frame().action == 15 && frame().mood == mood && !app.feedback_ &&
                !app.gesture_.held() && app.panel_.view() == View::Hidden, "hover became an interaction");
    mouse({body.x + 2, body.y});
    tick(200);
    require(!frame().has(PV_FLAG_HOVER_GREETING), "immediate re-entry bypassed cooldown");
    send(WM_MOUSELEAVE);
}

void SelfTest::gestures() {
    const Point start{center().x, app.origin_.y + app.sprite_.height() / 4};
    const auto mood = app.frame_.mood;
    const auto* pixels = app.sprite_.pixels();
    std::vector<Pixel> old(pixels, pixels + 96 * 96);
    pointer(WM_LBUTTONDOWN, start, 1);
    require(std::memcmp(old.data(), app.sprite_.pixels(), old.size() * sizeof(Pixel)) != 0 &&
                app.frame_.mood == mood && !app.feedback_, "press response without pat");
    pointer(WM_MOUSEMOVE, {start.x + 1, start.y + 1}, 15);
    pointer(WM_LBUTTONUP, start, 15);
    mouse({start.x + 2, start.y});
    require(!app.hover_.inside() && app.gesture_.waiting(), "pending click conflict");
    app.testTime_ += 450;
    send(WM_TIMER, app.timerId(clickTimer));
    require(!app.feedback_ && app.frame_.mood == mood, "pat fired before double-click deadline");
    app.testTime_ += 21;
    send(WM_TIMER, app.timerId(clickTimer));
    require(app.feedback_ && app.frame_.action == 4, "single pat");
    app.testTime_ += 120;
    send(WM_TIMER, app.timerId(effectTimer));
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
    capture(L"pat.png", combined);
    app.testTime_ += effectDuration;
    send(WM_TIMER, app.timerId(effectTimer));
    require(!app.feedback_, "feedback did not expire");
    waitFor(15);
    pointer(WM_LBUTTONDOWN, start, 10);
    pointer(WM_LBUTTONUP, start, 30);
    send(WM_RBUTTONDOWN);
    app.testTime_ += 600;
    send(WM_TIMER, app.timerId(clickTimer));
    require(!app.feedback_ && !app.gesture_.waiting(), "context menu fired pat");
}

void SelfTest::cursor(Point p, int code, bool hand) {
    app.testPointer_ = p;
    require(send(WM_NCHITTEST, 0, MAKELPARAM(p.x, p.y)) == code, "cursor hit test");
    const auto result = send(WM_SETCURSOR, reinterpret_cast<WPARAM>(app.pet_), MAKELPARAM(code, WM_MOUSEMOVE));
    require(app.handActive_ == hand && (result == TRUE) == hand && (!hand || app.tracking_),
            "WM_SETCURSOR disagreed with visible ink");
}

std::vector<Pixel> SelfTest::sprite() const {
    const auto& f = frame();
    const int side = app.screen_.scale.pixels(f.size);
    require(app.sprite_.width() == side && app.sprite_.height() == side &&
                app.origin_.x == app.screen_.scale.pixels(f.x) && app.origin_.y == app.screen_.scale.pixels(f.y),
            "transition position or scale");
    std::vector<Pixel> expected(side * side);
    rasterize(app.assets_.atlas, f.physical, expected.data(), side, f.facing_left != 0, false);
    const auto* shown = app.sprite_.pixels();
    require(!std::memcmp(shown, expected.data(), expected.size() * sizeof(Pixel)), "stale or mixed sprite");
    // 图板只取 96 点原尺寸的实际分层窗口位图。104 点在 150% 下逐像素核对。
    if (side != 96) return {};
    return {shown, shown + side * side};
}

void SelfTest::transitions() {
    WindowSnapshot list;
    app.testWindows_ = &list;
    test::Timeline timeline;
    for (const int size : {96, 104}) {
        app.screen_ = size == 96 ? Monitor{nullptr, {-1000, -720, 0, 0}, {96}} :
                                  Monitor{nullptr, test::work, test::scale};
        test::transitions(*this, list, timeline, size);
        transitionTouches();
    }
    app.testWindows_ = nullptr;
    timeline.layout();
    std::ofstream trace(output / L"transitions.csv");
    timeline.write(trace);
    constexpr int side = 96;
    Surface board(timeline.width * side, timeline.height * side);
    std::fill_n(board.pixels(), board.width() * board.height(), Pixel{});
    for (const auto& sample : timeline.samples) {
        if (!sample.row) continue;
        require(sample.shot.pixels.size() == side * side, "missing transition pixels");
        const int left = (sample.column - 1) * side, top = (sample.row - 1) * side;
        for (int y = 0; y < side; ++y) {
            std::copy_n(sample.shot.pixels.data() + y * side, side,
                        board.pixels() + (top + y) * board.width() + left);
        }
    }
    capture(L"transitions.png", board);
}

void SelfTest::transitionTouches() {
    // 站立转回正坐的首格和末格。即使计时器还在队列中，按下也只认
    // 当前可见的像素与分区；确认单击时可能早已坐稳。
    const int side = app.sprite_.width();
    const int size = static_cast<int>(frame().size);
    for (const bool last : {false, true}) {
        drop(last ? -size : -1000, -400);
        drop(-540, -size);
        waitFor(15);
        command(Command::Stand);
        test::original(*this, 1);
        if (last) {
            command(Command::Sit);
            tick(84);
        }
        const auto* pixels = app.sprite_.pixels();
        const std::vector<Pixel> previous(pixels, pixels + side * side);
        if (last) tick(41);
        else command(Command::Sit);
        require(frame().tile == (last ? 211U : 214U) && frame().facing_left == unsigned(last),
                "transition press timing or direction");
        const auto shown = frame();
        const auto* current = app.sprite_.pixels();
        std::optional<Point> gained, lost, zone;
        for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
            const auto index = y * side + x;
            const Point point{app.origin_.x + x, app.origin_.y + y};
            if (!current[index].a && previous[index].a >= 220) lost = point;
            if (current[index].a < 220) continue;
            if (!previous[index].a) gained = point;
            if (x == side / 2 && y == static_cast<int>(side * .45))
                zone = point;
        }
        require(lost && gained && zone, "no changed silhouette or face point");
        cursor(*lost, HTTRANSPARENT, false);
        pointer(WM_LBUTTONDOWN, *lost, 0);
        require(!app.gesture_.held(), "prior frame captured a transparent press");
        cursor(*gained, HTCLIENT, true);
        pointer(WM_LBUTTONDOWN, *gained, 0);
        require(app.gesture_.held() && !delay(), "new edge missed a visible press");
        send(WM_CAPTURECHANGED);
        cursor(*zone, HTCLIENT, true);
        pointer(WM_LBUTTONDOWN, *zone, shown.next_ms + 1);
        require(frame().tile == shown.tile && app.gesture_.held() && !delay(), "press advanced display");
        pointer(WM_LBUTTONUP, *zone, 10);
        tick(490);
        send(WM_TIMER, app.timerId(clickTimer));
        require(app.gesture_.waiting() && frame().action == 15 && app.hit(*zone) &&
                    frame().zoneSet && !shown.zoneSet && app.gesture_.ticket(),
                "transition fired early or did not become a face touch");
        ++app.testTime_;
        send(WM_TIMER, app.timerId(clickTimer));
        require(frame().action == 4 && app.feedback_ && !app.gesture_.waiting(),
                "used the new face zone instead of the pressed transition");
        ++evidence.transitionTouches;
        leave();
        app.testTime_ += effectDuration;
        send(WM_TIMER, app.timerId(effectTimer));
        command(Command::Sit);
        test::original(*this, 15);
    }
    app.testPointer_.reset();
}

void SelfTest::zones() {
    require(!GetClassLongPtrW(app.pet_, GCLP_HCURSOR) && app.hand_, "pet class forced a cursor");
    for (const int size : {96, 104}) {
        app.screen_ = size == 96 ? Monitor{nullptr, {-1000, -720, 0, 0}, {96}} :
                                  Monitor{nullptr, test::work, test::scale};
        command(size == 96 ? Command::Small : Command::Large);
        command(Command::Find);
        for (bool left : {false, true}) {
            // 两侧轻放后再拖回中间，朝向来自核心，不改写测试帧。
            drop(left ? -size : -1000, -400);
            require(frame().action == 47 && frame().has(PV_FLAG_EDGE), "touch side contact");
            tick(125);
            require(frame().action == 12 && frame().facing_left == unsigned(left), "touch orientation");
            drop(-540, -size);
            waitFor(15);
            const int side = app.screen_.scale.pixels(size);
            require(app.sprite_.width() == side && frame().facing_left == unsigned(left), "touch size");
            cursor(app.origin_, HTTRANSPARENT, false);
            pointer(WM_LBUTTONDOWN, app.origin_, 1);
            require(!app.gesture_.held(), "captured transparent down");
            for (const auto& zone : test::front) {
                command(Command::Sit);
                test::original(*this, 15);
                const auto local = zone.local(side, left);
                const Point p{app.origin_.x + local.x, app.origin_.y + local.y};
                cursor(p, HTCLIENT, true);
                cursor(p, HTCLIENT, true);
                const auto mood = frame().mood;
                pointer(WM_LBUTTONDOWN, p, 1);
                pointer(WM_LBUTTONUP, {p.x + 1, p.y - 1}, 10);
                tick(250);
                mouse(center());
                app.testTime_ += 240;
                send(WM_TIMER, app.timerId(clickTimer));
                require(app.gesture_.waiting() && frame().action == 15 && frame().mood == mood,
                        "zone fired before click deadline");
                ++app.testTime_;
                send(WM_TIMER, app.timerId(clickTimer));
                require(!app.gesture_.waiting() && frame().action == zone.action &&
                            app.feedback_ == (zone.action == 4 ? PV_EFFECT_HEART : zone.action == 26 ? PV_EFFECT_SPARK : PV_EFFECT_NONE), "wrong press zone or heart");
                ++evidence.touches;
                if (zone.action == 2 && !evidence.swats.all()) {
                    for (unsigned i = 0; i < 4; ++i) {
                        require(frame().action == 2 && frame().tile == 4 + i, "paw touch skipped swat frame");
                        evidence.swats.set(i);
                        if (i == 2) capture(L"swat.png", app.sprite_);
                        tick(100);
                    }
                    require(frame().action == 15, "paw touch did not return to sit");
                }
                send(WM_MOUSELEAVE);
                require(!app.handActive_ && !app.tracking_, "hand retained on leave");
                if (app.feedback_) {
                    app.testTime_ += effectDuration;
                    send(WM_TIMER, app.timerId(effectTimer));
                }
            }
        }
    }

    command(Command::Sit);
    test::original(*this, 15);
    const auto face = center();
    const Point belly{face.x, app.origin_.y + app.sprite_.height() * 2 / 3};
    cursor(face, HTCLIENT, true);
    app.testCovered_ = true;
    cursor(face, HTCLIENT, false);
    app.testCovered_ = false;
    cursor(face, HTCLIENT, true);
    app.beginMenu();
    require(!app.handActive_, "hand in menu");
    cursor(face, HTCLIENT, false);
    app.endMenu(app.menuEpoch_, app.menuSerial_, 0);
    for (const UINT message : {WM_KILLFOCUS, WM_ACTIVATEAPP, WM_CANCELMODE, WM_CAPTURECHANGED}) {
        cursor(face, HTCLIENT, true);
        pointer(WM_LBUTTONDOWN, face, 1);
        if (message != WM_CAPTURECHANGED) pointer(WM_LBUTTONUP, face, 10);
        send(message);
        app.testTime_ += 510;
        send(WM_TIMER, app.timerId(clickTimer));
        require(!app.handActive_ && !app.gesture_.held() && !app.gesture_.waiting() &&
                    frame().action == 15, "interrupted zone click");
    }
    pointer(WM_LBUTTONDOWN, face, 1);
    pointer(WM_MOUSEMOVE, {test::work.left - 1, face.y}, 20);
    pointer(WM_LBUTTONUP, face, 1);
    require(!app.gesture_.waiting() && !app.gesture_.held() && frame().action == 15,
            "off-screen pointer committed a touch");

    // 第二次按下正好在首击期限之后，先派发原肚皮事件，再独立处理鼻脸。
    pointer(WM_LBUTTONDOWN, belly, 1);
    pointer(WM_LBUTTONUP, belly, 10);
    pointer(WM_LBUTTONDOWN, face, 491);
    require(frame().action == 24 && app.gesture_.held(), "late second press replaced belly click");
    pointer(WM_LBUTTONUP, face, 10);
    app.testTime_ += 491;
    send(WM_TIMER, app.timerId(clickTimer));
    require(frame().action == 26 && app.feedback_ == PV_EFFECT_SPARK, "second face click was lost");

    // A face hit now has its own effect timer. Deliver its actual expiry
    // before the next visit, keeping the original 6100 ms total interval.
    app.testTime_ += effectDuration;
    send(WM_TIMER, app.timerId(effectTimer));
    require(!app.feedback_, "face effect did not expire");
    // 按下时为抬头的下巴，松开时越过肚皮分界。计时结束时已重新坐好。
    tick(6100 - effectDuration);
    command(Command::Sit);
    test::original(*this, 15);
    const Point chin{center().x, app.origin_.y + static_cast<int>(app.sprite_.width() * .54) - 1};
    mouse(chin);
    tick(875);
    require(frame().action == 17, "missing hover before chin click");
    pointer(WM_LBUTTONDOWN, chin, 1);
    pointer(WM_LBUTTONUP, {chin.x, chin.y + 2}, 10);
    tick(490);
    require(frame().action == 15 && app.gesture_.waiting(), "pose did not change during pending touch");
    ++app.testTime_;
    send(WM_TIMER, app.timerId(clickTimer));
    require(frame().action == 26 && app.feedback_ == PV_EFFECT_SPARK, "touch used release point or later pose");

    command(Command::Pause);
    command(Command::Reduce);
    command(Command::Sit);
    const auto paw = test::front[5].local(app.sprite_.width(), frame().facing_left != 0);
    const Point p{app.origin_.x + paw.x, app.origin_.y + paw.y};
    cursor(p, HTCLIENT, true);
    pointer(WM_LBUTTONDOWN, p, 1);
    pointer(WM_LBUTTONUP, p, 10);
    app.testTime_ += 491;
    send(WM_TIMER, app.timerId(clickTimer));
    require(frame().tile == 6 && !app.feedback_, "reduced paw click");
    tick(400);
    require(frame().paused && frame().reduced && frame().action == 15 && delay() == 6000 &&
            app.chain_.visible(), "missing static paw hint");
    tick(6000);
    require(frame().paused && frame().reduced && frame().action == 15 && !delay() &&
            !app.chain_.visible(), "quiet after swat");
    send(WM_MOUSELEAVE);
    app.testPointer_.reset();
    command(Command::Small);
    command(Command::Normal);
    command(Command::Resume);
}

void SelfTest::interaction() {
    const auto body = center();
    pointer(WM_LBUTTONDOWN, body, 10);
    pointer(WM_LBUTTONUP, body, 30);
    pointer(WM_LBUTTONDOWN, body, 180);
    pointer(WM_LBUTTONUP, body, 20);
    require(app.panel_.view() == View::Chat && !app.feedback_ && !app.gesture_.waiting(),
            "double click must only open chat");
    mouse({body.x - 2, body.y});
    require(!app.hover_.inside() && frame().event == PV_EVT_CHAT_OPEN &&
            frame().action == 63, "hover interrupted chat opening");
    tick(740);
    require(!app.frame_.next_ms && frame().action == 15, "chat opening failed to settle");
    for (int group = 0; group < 3; ++group) {
        std::set<std::wstring> lines;
        for (int i = 0; i < 4; ++i) {
            click(static_cast<Command>(id(Command::Greet) + group));
            lines.insert(app.panel_.text());
            require(frame().action == 15 || frame().action == (group == 2 ? 2u : 4u), "unexpected chat gesture");
            if (!i && !group) {
                capture(L"chat.png");
                // A greeting may also start the brief touch.pat animation.
                // Only a stable chat pose should have no outstanding frame.
                for (int n = 0; app.frame_.next_ms && n < 120; ++n) tick();
                require(!app.frame_.next_ms, "chat should stop idle timer");
                app.testTime_ += 360000;
                evidence.idle = app.settleIdle();
                require(evidence.idle == 360000 && !app.settleIdle(), "idle time counted incorrectly");
            }
        }
        require(lines.size() == 4, "local reply rotation");
        evidence.replies += static_cast<unsigned>(lines.size());
    }
    key(VK_ESCAPE);
    require(app.panel_.view() == View::Hidden, "Escape to close");
    command(Command::Open);
    click(Command::Dismiss);
    require(!app.panel_.window(), "explicit close");
    auto list = app.menu();
    const bool complete = GetMenuState(list, id(Command::Rename), MF_BYCOMMAND) != UINT(-1) &&
                          GetMenuState(list, id(Command::Walk), MF_BYCOMMAND) == UINT(-1) &&
                          GetMenuState(list, id(Command::Run), MF_BYCOMMAND) == UINT(-1) &&
                          GetMenuState(list, id(Command::Stand), MF_BYCOMMAND) == UINT(-1) &&
                          GetMenuState(list, id(Command::Find), MF_BYCOMMAND) != UINT(-1) &&
                          GetMenuState(list, id(Command::Exit), MF_BYCOMMAND) != UINT(-1);
    DestroyMenu(list);
    require(complete, "context menu commands");
    command(Command::Sit);
    require(app.frame_.action == 15, "front sit");
    tick(750);
    capture(L"front.png", app.sprite_);
    command(Command::Stand);
    require(app.frame_.action == 1, "stand");
    command(Command::Walk);
    require(app.frame_.action == 3, "walk");
    command(Command::Run);
    const auto x = app.frame_.x;
    tick(125);
    require(app.frame_.action == 18 && std::abs(std::abs(app.frame_.x - x) - 25) < 1,
            "manual run speed");
    test::original(*this, 18);
    capture(L"run.png", app.sprite_);
    const auto stationary = center();
    mouse(stationary);
    require(!app.hover_.inside() && app.frame_.action == 18, "running under mouse triggered hover");
    command(Command::Stand);
    mouse(stationary);
    require(!app.hover_.inside() && app.frame_.action == 1, "synthetic move after stopping");
}

void SelfTest::falling() {
    for (const int sign : {1, -1}) {
        pointer(WM_LBUTTONDOWN, center(), 1);
        pointer(WM_MOUSEMOVE, {448, 108}, 150);
        pointer(WM_MOUSEMOVE, {448 + sign * 30, 108}, 50);
        require(app.gesture_.dragging() && frame().has(PV_FLAG_HELD) &&
                frame().event == PV_EVT_DRAG_HOLD && frame().action == 5, "drag hold");
        const double x = app.frame_.x;
        pointer(WM_LBUTTONUP, {448 + sign * 30, 108}, 10);
        require(app.frame_.action == 49 && !app.gesture_.waiting(), "level throw without click");
        waitFor(7);
        if (sign > 0) capture(L"glide.png", app.sprite_);
        waitFor(58);
        const double travel = (app.frame_.x - x) * sign;
        require(travel > 0 && travel <= app.frame_.size * 25 / 6 + .1, "throw direction or limit");
        waitFor(15);
    }
    // Sample real autonomous decisions, with extra simulated time for rare poses.
    const auto start = app.frame_.x;
    std::bitset<actionCount> captured;
    for (Time elapsed = 125; elapsed <= 3600000; elapsed += 125) {
        const auto f = app.core_.step(125);
        app.testTime_ += 125;
        test::checkFrame(f);
        require(f.next_ms, "floor timer stopped unexpectedly");
        if (elapsed <= 299000)
            require(f.action != 3 && f.action != 18 && f.x == start && f.y == 624, "drag cooldown");
        if (elapsed == 30000) {
            app.step();
            perform(test::shows[3]);
            require(frame().action == 24, "manual roll during drag cooldown");
            continue;
        }
        if (!evidence.activity && ((f.action >= 9 && f.action <= 11) || f.action == 16 ||
                                   f.action == 19 || (f.action >= 22 && f.action <= 26)))
            evidence.activity = elapsed;
        const auto* file = f.action == 9 ? L"look.png" : f.action == 10 ? L"starplay.png" :
                           f.action == 11 ? L"rest.png" : f.action == 16 ? L"loaf.png" :
                           f.action == 19 ? L"pounce.png" : nullptr;
        if (file && !captured.test(f.action - 1)) {
            if (!transition(f) && f.tile >= starts[f.action - 1] + 3) {
                app.step();
                observe();
                capture(file, app.sprite_);
                captured.set(f.action - 1);
                if (f.action == 9) {
                    mouse(grip());
                    require(frame().has(PV_FLAG_HOVER_PENDING), "missing autonomous hover gate");
                    tick(200);
                    require(frame().action == 17, "hover did not interrupt autonomous look");
                    send(WM_MOUSELEAVE);
                }
                if (f.action == 16) {
                    command(Command::Stand);
                    require(app.frame_.action == 1, "stand from loaf");
                }
            }
        }
        if (elapsed >= 299000 && captured.count() == 5) break;
    }
    app.step();
    require(captured.count() == 5, "missing autonomous actions");
    command(Command::Walk);
    require(app.frame_.action == 3, "manual walk during cooldown");
    pointer(WM_LBUTTONDOWN, center(), 10);
    pointer(WM_MOUSEMOVE, {388, 100}, 150);
    pointer(WM_LBUTTONUP, {388, 100}, 80);
    waitFor(7);
    pointer(WM_LBUTTONDOWN, center(), 10);
    pointer(WM_MOUSEMOVE, {388, 648}, 150);
    require(frame().action == 27 && frame().event == PV_EVT_DRAG_CATCH &&
            frame().tile == 32 && frame().has(PV_FLAG_HELD), "re-grab during glide");
    tick(50);
    require(frame().action == 27 && frame().tile == 30, "catch middle");
    tick(109);
    require(frame().action == 27 && frame().tile == 28, "catch ended early");
    tick(1);
    require(frame().action == 5 && frame().has(PV_FLAG_HELD) &&
            frame().event == PV_EVT_DRAG_HOLD, "held animation not restored at 160 ms");
    tick(1039);
    require(frame().action == 5, "early wait cue");
    tick(1);
    require(frame().action == 28 && frame().has(PV_FLAG_HELD), "held reaction at 1200 ms");
    tick(179);
    require(frame().action == 28 && frame().has(PV_FLAG_HELD), "held reaction ended early");
    tick(1);
    require(frame().action == 5 && frame().has(PV_FLAG_HELD), "held reaction did not end");
    const auto x = app.frame_.x;
    send(WM_CAPTURECHANGED);
    for (int i = 0; i < 120 && app.frame_.action != 8; ++i) {
        tick();
        require(app.frame_.action != 7, "unexpected low glide");
    }
    require(app.frame_.action == 8 && app.frame_.x == x && !app.gesture_.held(),
            "lost capture should stop inertia");
    waitFor(15);
}

void SelfTest::play() {
    // Exercise the same hidden HWND at 150%. Start each drag on actual ink,
    // including cropped poses where the tile center might be transparent.
    app.screen_ = {nullptr, {0, 0, 1920, 1080}, {144}};
    command(Command::Find);
    const auto scale = app.screen_.scale;
    const auto grab = [&](int x, int y) {
        const bool airborne = frame().has(PV_FLAG_AIRBORNE);
        const bool edgeGrip = frame().has(PV_FLAG_EDGE);
        const Point ink = grip();
        const Point target{scale.pixels(x) + ink.x - app.origin_.x,
                           scale.pixels(y) + ink.y - app.origin_.y};
        pointer(WM_LBUTTONDOWN, ink, 1);
        pointer(WM_MOUSEMOVE, target, 200);
        require(app.gesture_.dragging() && frame().has(PV_FLAG_HELD) &&
                frame().action == (airborne ? 27u : edgeGrip ? 45u : 5u) &&
                frame().event == (airborne ? PV_EVT_DRAG_CATCH : edgeGrip ? PV_EVT_DRAG_UNHOOK : PV_EVT_DRAG_HOLD), "drag takeover");
        return target;
    };
    const auto dropAt = [&](int x, int y) {
        const auto point = grab(x, y);
        pointer(WM_LBUTTONUP, point, 80);
    };

    dropAt(450, 574);
    waitFor(30);
    require(frame().event == PV_EVT_LAND_HARD, "missing hard landing");
    waitFor(15);
    const auto high = grab(450, 90);
    pointer(WM_LBUTTONUP, {high.x - 72, high.y + 72}, 75);
    tick(100);
    require(std::abs(app.frame_.x - 361.04) < 1 && std::abs(app.frame_.y - 197.2) < 1,
            "downward throw lost vertical speed");
    dropAt(400, 6);
    tick(125);
    require(app.frame_.action == 14 && !app.origin_.y && app.frame_.next_ms, "ceiling attachment");
    tick(1150);
    require(app.frame_.action == 14 && app.frame_.tile != 87, "ceiling animation");
    capture(L"hang.png", app.sprite_);
    for (bool right : {false, true}) {
        const int edge = right ? 1184 : 0;
        dropAt(edge, 260);
        tick(750);
        require(app.frame_.action == 12 && app.frame_.facing_left == unsigned(right) &&
                    app.origin_.x == scale.pixels(edge) && app.frame_.next_ms, "peek orientation");
        const int gap = app.origin_.x + (right ? 0 : app.sprite_.width() - 1);
        require(send(WM_NCHITTEST, 0, MAKELPARAM(gap, app.origin_.y + 60)) == HTTRANSPARENT,
                "cropped part caught a click");
        pointer(WM_LBUTTONDOWN, {gap, app.origin_.y + 60}, 1);
        require(!app.gesture_.held(), "transparent press started capture");
        capture(right ? L"peek-right.png" : L"peek-left.png", app.sprite_);
        tick(1250);
        require(app.frame_.action == 13 && app.frame_.facing_left == unsigned(right), "peek to climb");
        const auto y = app.frame_.y;
        tick(50);
        require(app.frame_.y == y, "climb missing grip");
        tick(290);
        const auto first = app.frame_.y;
        tick(333);
        require(app.frame_.action == 13 && app.origin_.x == scale.pixels(edge) &&
                    y < first && first < app.frame_.y && app.frame_.next_ms, "climb steps");
        if (!right) capture(L"climb.png", app.sprite_);
    }
    grab(480, 0);
    send(WM_CANCELMODE);
    require(app.frame_.action == 6 && !app.gesture_.held(), "cancel must not attach to ceiling");
    command(Command::Open);
    RECT bubble{};
    require(GetWindowRect(app.panel_.window(), &bubble) && bubble.top == app.sprite_.height(),
            "chat should open below a pet at the ceiling");
    waitFor(15);
    require(GetWindowRect(app.panel_.window(), &bubble) && bubble.bottom == app.origin_.y &&
                !app.frame_.next_ms, "chat should follow the fall and then stop its timer");
    click(Command::Dismiss);
}

void SelfTest::toss(int x, int y, int dx, int dy, Time ms) {
    // 只在松手消息中带入最后一段位移。150% 缩放时 72 像素 / 75 ms 为 640 点/秒。
    const Point start{center().x, app.origin_.y + app.sprite_.height() / 4};
    const Point end{app.screen_.scale.pixels(x) + start.x - app.origin_.x,
                    app.screen_.scale.pixels(y) + start.y - app.origin_.y};
    cursor(start, HTCLIENT, true);
    pointer(WM_LBUTTONDOWN, start, 1);
    pointer(WM_MOUSEMOVE, {end.x - dx, end.y - dy}, 200);
    require(app.gesture_.dragging() && !app.handActive_, "flick retained hand cursor");
    pointer(WM_LBUTTONUP, end, ms);
    require(!app.gesture_.held() && !app.gesture_.waiting() && !app.handActive_, "flick became click");
    app.testPointer_.reset();
}

void SelfTest::drop(int x, int y, bool cancelCapture) {
    const auto body = grip();
    const Point release{app.screen_.scale.pixels(x) + body.x - app.origin_.x,
                        app.screen_.scale.pixels(y) + body.y - app.origin_.y};
    pointer(WM_LBUTTONDOWN, body, 1);
    pointer(WM_MOUSEMOVE, release, 200);
    require(app.gesture_.dragging() && frame().has(PV_FLAG_HELD), "window test must drag from real ink");
    if (cancelCapture) send(WM_CAPTURECHANGED);
    else pointer(WM_LBUTTONUP, release, 80);
}

void SelfTest::scene(const wchar_t* name, const WindowSnapshot& list) {
    const auto area = app.screen_.work;
    const auto scale = app.screen_.scale;
    const int left = app.origin_.x - area.left, top = app.origin_.y - area.top;
    const int side = app.sprite_.width();
    Surface preview(area.width(), area.height());
    {
        auto image = preview.image();
        g::Graphics graphics(&image);
        graphics.Clear(g::Color(0, 0, 0, 0));
        // Draw only our fixture rectangles and the DIB actually presented by
        // App::render. Painting back to front makes the Z-order change visible.
        for (auto n = list.count(); n; --n) {
            const auto& rect = list.data()[n - 1];
            const int x = scale.pixels(rect.left) - area.left;
            const int y = scale.pixels(rect.top) - area.top;
            const int w = scale.pixels(rect.right) - area.left - x;
            const int h = scale.pixels(rect.bottom) - area.top - y;
            const bool ledge = rect.id == test::ledgeId;
            g::SolidBrush surface(ledge ? g::Color(255, 255, 248, 235) : g::Color(255, 239, 236, 250));
            g::SolidBrush bar(ledge ? g::Color(255, 96, 64, 157) : g::Color(255, 62, 64, 105));
            g::SolidBrush dot(g::Color(255, 255, 245, 217));
            graphics.FillRectangle(&bar, x, y, w, h);
            graphics.FillRectangle(&surface, x + 3, y + 45, w - 6, h - 48);
            for (int i = 0; i < 3; ++i) graphics.FillEllipse(&dot, x + 20 + 24 * i, y + 16, 12, 12);
        }
        auto pet = app.sprite_.image();
        graphics.DrawImage(&pet, left, top, side, side);
    }
    // A window behind the pet makes its antialiased outline fully opaque.
    // Verify solid sprite pixels at the expected location in the composite;
    // individual sprite exports still require both clear and soft alpha.
    require(left >= 0 && top >= 0 && left + side <= preview.width() && top + side <= preview.height(),
            "window preview outside work area");
    int matched = 0;
    for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
        const auto p = app.sprite_.pixels()[y * side + x];
        const auto q = preview.pixels()[(top + y) * preview.width() + left + x];
        if (p.a == 255 && !std::memcmp(&p, &q, sizeof(Pixel))) ++matched;
    }
    require(matched > side * side / 12, "missing pet in window preview");
    savePng(preview, output / name, false);
    ++evidence.pngs;
}

void SelfTest::windows() {
    app.screen_ = {nullptr, test::work, test::scale};
    command(Command::Find);
    WindowSnapshot list;
    app.testWindows_ = &list;
    evidence.paths = test::flights(*this, list);
    evidence.glides = test::glides(*this);
    evidence.windows = test::windows(*this, list);
    app.testWindows_ = nullptr;
}

void SelfTest::ledgeHighFive() {
    // Wait for double-click disambiguation on a ledge. The paw must stay
    // up until the click resolves, but the window beneath it can still move.
    WindowSnapshot list;
    app.testWindows_ = &list;
    list.add(test::ledgeId, test::ledge, test::work, test::scale);
    drop(test::dropX, -448);
    perform(test::shows[0]);
    tick(3000);
    const auto raised = frame();
    const auto point = grip();
    pointer(WM_LBUTTONDOWN, point, 1);
    pointer(WM_LBUTTONUP, point, 15);
    require(raised.tile == 140 && app.pendingHighFive() && delay() && delay() <= 200,
            "pending high-five disabled ledge checks");
    list = {};
    list.add(test::ledgeId, {-1170, -585, -135, -117}, test::work, test::scale);
    tick(200);
    tick(200);
    require(support() == test::ledgeId && frame().x == raised.x + 80 &&
                frame().y == raised.y - 30 && frame().tile == raised.tile, "pending hit lost its ledge");
    app.testTime_ += 100;
    send(WM_TIMER, app.timerId(clickTimer));
    require(frame().tile == 141 && !app.feedback_, "ledge high-five did not complete");
    command(Command::Sit);
    const auto body = center();
    pointer(WM_LBUTTONDOWN, body, 1);
    pointer(WM_LBUTTONUP, body, 10);
    list = {};
    app.testTime_ += 491;
    send(WM_TIMER, app.timerId(clickTimer));
    require(!support() && !app.gesture_.waiting() && !app.feedback_ && frame().has(PV_FLAG_AIRBORNE),
            "lost window committed a pending zone touch");
    command(Command::Find);
    list.add(test::ledgeId, test::ledge, test::work, test::scale);
    drop(test::dropX, -448);
    tick(350);
    pointer(WM_LBUTTONDOWN, grip(), 1);
    require(app.gesture_.held() && app.gesture_.ticket() && delay() && delay() <= 200,
            "press disabled ledge checks");
    list = {};
    tick(200);
    require(frame().has(PV_FLAG_AIRBORNE) && !support() && !app.gesture_.held() &&
            !app.gesture_.ticket(), "lost ledge kept a frozen press");
    command(Command::Find);
    app.testWindows_ = nullptr;
}

void SelfTest::localInput() {
    const auto verify = [&] {
        const auto maxDelay = test::localInputOnly(*this);
        evidence.pointerDelay = std::max(evidence.pointerDelay, maxDelay);
    };
    command(Command::Find);
    verify();
    drop(-1000, -400);
    verify();
    drop(-984, -96);
    tick(350);
    verify();
    command(Command::Find);
}

void SelfTest::perform(const test::Show& show) {
    KeyboardTest::open(app);
    const auto before = frame();
    command(Command::Stand);
    tick(4500);
    require(!delay() && frame().action == before.action && frame().tile == before.tile,
            "menu did not pause native deadlines");
    const auto items = KeyboardTest::items(app);
    require(items.size() == std::size(test::shows) && items.at(show.index).title == show.label,
            "missing or miswired performance submenu item");
    KeyboardTest::perform(app, items[show.index].choice);
    observe();
}

void SelfTest::highFive() {
    const auto point = grip();
    pointer(WM_LBUTTONDOWN, point, 10);
    pointer(WM_LBUTTONUP, point, 20);
    // The click landed before the invitation expired. Its double-click
    // deadline is later, so a stale animation timer must not retract the paw.
    tick(465);
    require(app.pendingHighFive() && !delay() && !app.feedback_, "late high-five became a pat");
    app.testTime_ += 20;
    send(WM_TIMER, app.timerId(clickTimer));
    require(frame().tile == (frame().reduced ? 140U : 141U) &&
                !frame().has(PV_FLAG_INVITING | PV_FLAG_CAN_ACCEPT) && !app.feedback_ &&
                !app.gesture_.waiting(), "high-five click");
}

void SelfTest::performances() {
    command(Command::Sit);
    test::original(*this, 15);
    const auto point = center();
    mouse(point);
    require(frame().has(PV_FLAG_HOVER_PENDING) && app.hover_.inside(), "no initial hover for invitation");
    tick(200);
    require(frame().has(PV_FLAG_HOVER_GREETING), "missing invitation greeting");
    tick(999);
    require(frame().action != 20, "premature invitation");
    tick(1);
    require(frame().tile == 135 && frame().has(PV_FLAG_INVITING), "long hover did not invite a high-five");
    tick(416);
    require(!frame().has(PV_FLAG_CAN_ACCEPT), "raised paw too early");
    tick(1);
    require(frame().tile == 140 && frame().has(PV_FLAG_CAN_ACCEPT), "missing raised paw");
    const auto mood = frame().mood;
    for (int i = 0; i < 2; ++i) {
        pointer(WM_LBUTTONDOWN, point, 60);
        pointer(WM_LBUTTONUP, point, 15);
    }
    send(WM_TIMER, app.timerId(clickTimer));
    require(app.panel_.view() == View::Chat && !app.feedback_ && !app.gesture_.waiting() &&
                frame().mood == mood, "double-click also committed a high-five");
    click(Command::Dismiss);
    tick(6500);
    command(Command::Sit);
    test::original(*this, 15);
    mouse({point.x + 1, point.y});
    tick(200);
    require(frame().action == 17, "normal hover blocked during invitation cooldown");
    tick(1300);
    require(frame().action != 20, "long hover invitation ignored its cooldown");
    send(WM_MOUSELEAVE);
    tick(39000);
    command(Command::Sit);
    test::original(*this, 15);
    mouse({point.x + 2, point.y});
    tick(1200);
    require(frame().action == 20, "invitation did not re-arm after a new visit");
    send(WM_MOUSELEAVE);

    evidence.performanceTiles = test::performances(*this);
    perform(test::shows[0]);
    tick(320);
    require(frame().tile == 138, "expected a tap before the invitation");
    const auto early = grip();
    pointer(WM_LBUTTONDOWN, early, 10);
    pointer(WM_LBUTTONUP, early, 20);
    tick(485);
    send(WM_TIMER, app.timerId(clickTimer));
    require(frame().action == 4 && app.feedback_, "tap before the raised paw scored a high-five");
    perform(test::shows[3]);
    mouse(grip());
    tick(300);
    require(frame().action == 24, "hover stole a manual roll");
    perform(test::shows[1]);
    require(frame().tile == 147, "could not switch performance");
    for (const auto& show : test::shows) {
        perform(show);
        tick(500);
        drop();
        require(frame().has(PV_FLAG_AIRBORNE) && !app.gesture_.waiting() && !app.feedback_,
                "drag failed to take over a performance");
        waitFor(15);
    }
}

void SelfTest::settings() {
    command(Command::Rename);
    require(app.panel_.nickname() == L"小星团", "rename initial value");
    SetWindowTextW(app.panel_.edit(), L"  ");
    click(Command::Save);
    require(app.panel_.hasError() && app.core_.name() == L"小星团", "blank rename");
    SetWindowTextW(app.panel_.edit(), L"月亮糖");
    form(L"rename");
    capture(L"rename.png");
    key(VK_RETURN);
    require(app.core_.name() == L"月亮糖" && !app.panel_.window(), "rename saved");
    command(Command::Help);
    form(L"help");
    capture(L"help.png");
    click(Command::Close);
    command(Command::Pause);
    command(Command::Reduce);
    command(Command::Large);
    app.screen_ = {nullptr, {-1920, -1080, 0, 0}, {144}};
    command(Command::Find);
    require(app.origin_.x >= -1920 && app.origin_.x <= -156 && app.origin_.y == -156 &&
                app.sprite_.width() == 156 && app.frame_.paused && app.frame_.reduced, "DPI recovery");
    capture(L"pet-150.png", app.sprite_);
    mouse(center());
    require(!app.hover_.inside() && !app.frame_.next_ms && !delay(), "quiet hover or floor wake");
    app.testTime_ += 361000;
    require(app.settleIdle() == 361000 && !app.settleIdle(), "pause clock");
    directPat();
    require(!app.feedback_, "reduced motion");
    send(WM_POWERBROADCAST, PBT_APMSUSPEND);
    app.testTime_ += 10000;
    send(WM_POWERBROADCAST, PBT_APMRESUMEAUTOMATIC);
    require(!app.visibility_.hidden(), "power resume");
    command(Command::Exit);
    require(app.quitting_, "exit command");
}

void SelfTest::visibility() {
    auto& report = evidence.life;
    const auto bounds = app.screen_.bounds;
    const auto foreground = [&](Foreground sample) {
        app.testForeground_ = sample;
        send(shellMessage, ABN_FULLSCREENAPP);
        send(WM_TIMER, app.timerId(displayTimer));
    };
    const auto silent = [&] {
        return app.visibility_.hidden() && !frame().next_ms && !delay() &&
               (life().flags & PV_LIFE_SILENT) && !frame().has(PV_FLAG_TAPPABLE | PV_FLAG_TRANSITION);
    };
    foreground({bounds, false});
    report.otherScreen = !app.visibility_.hidden() && !(life().flags & PV_LIFE_SILENT);
    foreground({bounds, true, true, true});
    report.maximized = !app.visibility_.hidden() && !(life().flags & PV_LIFE_SILENT);
    foreground({app.screen_.work, true});
    require(report.otherScreen && report.maximized && !app.visibility_.hidden(), "false fullscreen");
    send(WM_ACTIVATEAPP, FALSE);
    require(!app.visibility_.hidden(), "ordinary focus loss hid pet");
    const auto home = frame();
    pointer(WM_LBUTTONDOWN, grip(), 1);
    pointer(WM_LBUTTONUP, grip(), 10);
    require(app.gesture_.waiting(), "pending click fixture");
    foreground({bounds, true});
    report.fullscreen = silent();
    require(report.fullscreen && !frame().paused, "missed fullscreen or changed pause preference");
    gap(test::fourHours);
    command(Command::Find);
    require(silent(), "find bypassed fullscreen");
    foreground({});
    report.resumed = !app.visibility_.hidden() && !(life().flags & PV_LIFE_SILENT) && delay() &&
                     frame().x == home.x && frame().y == home.y && frame().mood == home.mood;
    require(report.resumed && app.lastTick_ == app.now(), "fullscreen did not resume in place");
    for (int n = 0; n < 100; ++n) {
        tick(20);
        if (life().flags & test::reunion) ++report.hiddenCount;
    }
    require(!report.hiddenCount, "fullscreen alone triggered reunion");

    // No shell hint or animation tick. Exercise the production foreground
    // callback with a private token. Only the original binding epoch may cross.
    app.foregroundNotifications(true);
    const auto token = reinterpret_cast<HWINEVENTHOOK>(app.pet_);
    const auto binding = app.epoch_;
    const auto notify = [&] {
        App::onForeground(token, EVENT_SYSTEM_FOREGROUND, nullptr, 0, 0, 0, 0);
    };
    const auto drain = [&] {
        MSG message{};
        unsigned count = 0;
        while (PeekMessageW(&message, app.pet_, foregroundMessage, foregroundMessage, PM_REMOVE)) {
            require(message.hwnd == app.pet_ && message.message == foregroundMessage &&
                    binding && message.wParam == binding && !message.lParam, "foreground payload");
            require(++count == 1, "duplicate foreground event");
            DispatchMessageW(&message);
            observe();
        }
        return count;
    };
    App::onForeground(token, EVENT_SYSTEM_MINIMIZESTART, nullptr, 0, 0, 0, 0);
    require(!drain(), "received unrelated foreground event");
    app.testForeground_ = {bounds, true};
    notify();
    notify();
    require(!app.visibility_.hidden() && drain() == 1 && silent(), "missed foreground fullscreen");
    app.testForeground_ = {};
    notify();
    report.foregroundResumed = drain() == 1 && !app.visibility_.hidden() && delay() &&
                               !(life().flags & (PV_LIFE_SILENT | test::reunion));
    require(report.foregroundResumed, "foreground did not restore hidden pet");
    app.testForeground_ = {bounds, true};
    notify();
    app.foregroundNotifications(false);
    notify();
    require(drain() == 1 && !app.visibility_.hidden(), "stale foreground callback");
    app.testForeground_ = {};

    // Clear sources in a different order. A true sleep interval overlaps
    // lock, display power, a full-screen foreground and a display change.
    lock(true);
    display(false);
    sleep();
    sleep();
    gap(test::fourHours);
    wake();
    require(silent() && !app.visibility_.asleep, "resume woke locked desktop");
    lock(false);
    require(silent() && app.visibility_.displayOff, "unlock woke powered-off screen");
    app.testForeground_ = {bounds, true};
    display(true);
    require(silent() && app.visibility_.fullscreen, "screen wake bypassed fullscreen");
    foreground({});
    require(!app.visibility_.hidden() && !(life().flags & test::reunion), "hidden reunion after lock");
    lock(true);
    test::sleepAndWake(*this);
    gap(3000);
    app.testForeground_ = {bounds, true};
    lock(false);
    require(silent() && app.visibility_.fullscreen, "unlock bypassed fullscreen");
    test::sleepAndWake(*this);
    require(silent() && app.visibility_.fullscreen, "resume bypassed fullscreen");
    app.screen_ = {nullptr, test::work, test::scale, {-1500, -1080, 0, 60}};
    // The foreground belongs to the old monitor. This is a known
    // non-covering observation, not an unknown foreground on this screen.
    app.testForeground_ = {bounds, false, false, false, true};
    send(WM_DISPLAYCHANGE);
    tick(800);
    require(!app.visibility_.hidden() && !(life().flags & test::reunion) && app.origin_.x < 0 &&
            app.sprite_.width() == 144, "screen change replayed a hidden reunion");

    WindowSnapshot list;
    app.testWindows_ = &list;
    list.add(test::ledgeId, test::ledge, test::work, test::scale);
    drop(test::dropX, -448);
    require(support() == test::ledgeId && frame().event == PV_EVT_LAND_PLACE_LEDGE,
            "sleeping ledge placement");
    tick(350);
    require(support() == test::ledgeId, "sleeping ledge setup");
    const auto failed = app.testFailed_;
    const auto held = frame();
    app.testForeground_ = {};
    list = {};
    tick(200);
    require(app.testFailed_ == failed + 1 && support() == test::ledgeId &&
            frame().x == held.x && frame().y == held.y, "unknown coverage displaced sleeping ledge");
    app.testForeground_ = {bounds, false, false, false, true};
    list.add(test::ledgeId, test::ledge, test::work, test::scale);
    const auto y = frame().y;
    command(Command::Pause);
    sleep();
    list = {};
    gap(60000);
    wake();
    require(!support() && frame().paused && frame().has(PV_FLAG_AIRBORNE) && frame().y == y &&
            app.lastTick_ == app.now(), "resume did not start unsupported fall at zero elapsed");
    waitFor(15);
    require(!delay() && frame().paused, "paused landing restarted autonomy");
    app.testWindows_ = nullptr;
    send(WM_QUERYENDSESSION);
    send(WM_ENDSESSION, FALSE);
    require(!app.quitting_, "cancelled shutdown ended session");
    send(WM_ENDSESSION, TRUE);
    require(app.quitting_ && app.exitSaved_, "system shutdown did not flush");
}

void SelfTest::dialogue() {
    // A fresh adoption owns these cursors and cannot change the existing
    // reply, cooldown, gesture or profile-reopen scenarios.
    auto& result = evidence.dialogue;
    auto& panel = app.panel_;
    const auto folder = output / L"bubbles";
    const auto lines = folder / L"lines";
    fs::create_directories(lines);
    for (const auto* variant : {L"dark", L"compact", L"right"}) fs::create_directories(folder / variant);
    app.screen_ = {nullptr, {0, 0, 1440, 900}, {192}, {0, 0, 1440, 940}};
    send(WM_DISPLAYCHANGE);
    command(Command::Find);
    const auto point = grip();
    for (int i = 0; i < 2; ++i) {
        pointer(WM_LBUTTONDOWN, point, 40);
        pointer(WM_LBUTTONUP, point, 10);
    }
    require(panel.view() == View::Chat && panel.name_ == app.assets_.defaultName &&
            panel.scale_.dpi == 192 && !panel.below_, "dialogue setup");
    const auto baseline = result.buttons(panel.window());
    result.welcome = panel.bubble();
    std::bitset<6> rendered;
    const auto record = [&](const std::wstring& file) {
        const auto theme = panel.bubble();
        require(theme >= PV_BUBBLE_CLOUD && theme <= PV_BUBBLE_MIST && !panel.hot_ &&
                panel.textFits_ && panel.statusFits_ && panel.nameFits_ && !panel.reading_,
                "short reply or status clipped");
        const auto rects = result.buttons(panel.window());
        for (size_t i = 0; i < rects.size(); ++i)
            result.stable &= EqualRect(&baseline[i], &rects[i]) != FALSE;
        require(result.stable, "moving reply buttons");
        const auto path = lines / (file + L".png");
        if (!rendered.test(theme - 1)) {
            rendered.set(theme - 1);
            result.shape(panel.window());
            result.controls(panel.window());
            const std::wstring name = result.names[theme - 1];
            result.fonts[theme - 1] = panel.typeface_;
            savePanel(panel, path, folder / L"dark" / (name + L".png"));
            fs::copy_file(path, folder / (name + L".png"), fs::copy_options::overwrite_existing);
            const Monitor compact{nullptr, {0, 0, 330, 440}, {144}};
            for (const int x : {0, 234}) {
                panel.position(compact, {x, 0}, 96);
                result.controls(panel.window());
                RECT bounds{};
                require(panel.below_ && panel.textFits_ && panel.statusFits_ && panel.nameFits_ &&
                        GetWindowRect(panel.window(), &bounds) && bounds.left >= 0 && bounds.top == 96 &&
                        bounds.bottom <= 440 && bounds.right <= 330 && bounds.left + panel.tailX_ == x + 48,
                        "narrow screen panel or pointer");
                savePanel(panel, folder / (x ? L"right" : L"compact") / (name + L".png"));
            }
            panel.position(app.screen_, app.origin_, app.sprite_.width());
        } else savePanel(panel, path);
    };
    record(L"welcome");
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 4; ++j) {
            click(static_cast<Command>(id(Command::Greet) + i));
            require(panel.choice_ == i, "reply selection");
            result.replies[i][j] = panel.bubble();
            record(std::wstring(result.groups[i]) + L"-" + std::to_wstring(j + 1));
        }
    }
    require(rendered.all(), "missing bubble theme");
    MSG enter{};
    enter.hwnd = GetDlgItem(panel.window(), id(Command::Greet));
    enter.message = WM_KEYDOWN;
    enter.wParam = VK_RETURN;
    result.keyboardReply = panel.translate(enter) && panel.choice_ == 0 && panel.bubble() == result.replies[0][0];
    require(result.keyboardReply, "native keyboard reply");
    key(VK_ESCAPE);
}

void SelfTest::bubbles() {
    auto& panel = app.panel_;
    const auto variants = output / L"scales";
    fs::create_directories(variants);
    for (const bool longName : {false, true}) {
        if (longName) {
            command(Command::Pause);
            for (int i = 0; i < 3; ++i) {
                directPat();
                tick(5000);
            }
            command(Command::Resume);
            require(life().calm_habit == 3, "missing learned phrase");
            command(Command::Rename);
            SetWindowTextW(panel.edit(), L"住在星河尽头最喜欢收集月光和橘子糖的小小星月团子");
            click(Command::Save);
            require(app.core_.name().size() == 24, "long nickname fixture");
        }
        for (const unsigned dpi : {96u, 144u, 192u}) {
            const Scale scale{dpi};
            app.screen_ = {nullptr, {0, 0, 1200, 800}, scale, {0, 0, 1200, 840}};
            send(WM_DISPLAYCHANGE);
            command(longName ? Command::Large : Command::Small);
            command(Command::Find);
            const auto point = grip();
            for (int i = 0; i < 2; ++i) {
                pointer(WM_LBUTTONDOWN, point, 40);
                pointer(WM_LBUTTONUP, point, 10);
            }
            require(panel.view() == View::Chat, "missing double-click chat");
            require(panel.scale_.dpi == dpi, "unexpected chat scale");
            require(panel.status_ == statusLine(life()), "stale chat status");
            require(panel.name_ == app.core_.name(), "stale chat nickname");
            if (!panel.statusFits_ || panel.nameFits_ == longName || !panel.textFits_) {
                savePanel(panel, variants / L"layout-failure.png");
                const auto reason = !panel.statusFits_ ? "status overflow" :
                    !panel.textFits_ ? "welcome overflow" :
                    longName ? "missing long nickname ellipsis" : "short nickname overflow";
                throw std::runtime_error(std::string(reason) + " at " + std::to_string(dpi) + " dpi");
            }
            RECT card{}, button{};
            require(GetWindowRect(panel.window(), &card) && card.left >= 0 && card.right <= 1200 &&
                    card.top >= 0 && card.bottom == app.origin_.y &&
                    card.left + panel.tailX_ == app.origin_.x + app.sprite_.width() / 2 &&
                    GetWindowRect(GetDlgItem(panel.window(), id(Command::Greet)), &button) &&
                    button.top >= card.top + scale.pixels(168) && button.bottom < card.bottom,
                    "chat card, reply or button overlap");
            if (longName && dpi == 192) {
                evidence.life.longName = true;
                capture(L"life.png");
            } else {
                const auto name = (longName ? L"long-" : L"short-") + std::to_wstring(dpi) + L".png";
                savePanel(panel, variants / name);
            }
            const auto old = life();
            app.testCalendar_.unixMs = 1704067200000LL + old.days * test::dayMs;
            click(Command::Affection);
            require(life().days == old.days + 1 && panel.status_ == statusLine(life()) && panel.statusFits_,
                    "button did not update local status");
            // Also flip the real panel beneath the top-right corner of a
            // small artificial work area, with a seven-digit calendar day.
            if (longName && dpi == 192) {
                app.testCalendar_.unixMs = 253402300799999LL;
                click(Command::Joke);
                const Monitor compactMonitor{nullptr, {0, 0, 360, 480}, scale};
                panel.position(compactMonitor, {256, 0}, 104);
                require(life().days >= 1000000 && panel.below_ && panel.statusFits_ &&
                        panel.status_.find(L"喜欢被摸摸") != std::wstring::npos &&
                        !panel.nameFits_ && GetWindowRect(panel.window(), &card) &&
                        card.top == 104 && card.bottom <= 480 && card.right <= 360 &&
                        card.left + panel.tailX_ == 308, "small-screen chat layout");
                savePanel(panel, variants / L"small.png");
                click(Command::Greet);
                evidence.dialogue.longText = panel.text().find(app.core_.name()) == std::wstring::npos &&
                    panel.textFits_ && !panel.reading_ && panel.statusFits_;
                require(evidence.dialogue.longText, "reply injected nickname or failed to fit");
                const auto folder = output / L"bubbles";
                fs::create_directories(folder);
                savePanel(panel, folder / L"narrow.png");
            }
            click(Command::Dismiss);
        }
    }
}

void SelfTest::rewards() {
    command(Command::Pause);
    const auto initial = life();
    const auto binding = openContact(Command::Pat, true);
    require(app.endKeyboard(binding, app.menuSerial_, id(Command::Pat)), "menu pat dispatch");
    observe();
    require(frame().has(PV_FLAG_PAT) && !app.feedback_ && life().mood == initial.mood &&
            !life().reward_left_ms && !life().calm_habit, "menu pat rewarded or played effect");
    for (int i = 0; i < 20; ++i) directPat();
    const auto first = life();
    require(first.reward_left_ms == 5000 && first.mood == initial.mood + 5 &&
            first.calm_habit == 1 && first.play_habit == 0, "twenty pats bypassed cooldown");
    tick(4999);
    directPat();
    require(life().reward_left_ms == 1 && frame().mood == first.mood, "early reward");
    tick(1);
    directPat();
    require(life().calm_habit == 2 && frame().mood == first.mood + 5, "missing reward at 5 seconds");
    tick(5000);
    perform(test::shows[0]);
    tick(417);
    highFive();
    require(life().play_habit == 1 && life().calm_habit == 2, "confirmed high-five preference");
}

void SelfTest::startup(Core& core, Assets& assets, const fs::path& directory, Evidence& proof,
                       const fs::path& file) {
    // This fixed v5 profile is also exercised when winsqlite3.dll is absent.
    // No calls between sync and first bounds that can cancel a cold reunion.
    test::fixedProfile(core, file);
    constexpr Time secondOpen = 2000;
    constexpr Time returnAt = secondOpen + test::fourHours;
    for (int launch = 0; launch < 5; ++launch) {
        if (launch) core.open(file);
        App instance(core, assets, true);
        if (launch == 1) instance.testCalendar_.unixMs += secondOpen;
        if (launch == 2 || launch == 3) instance.testCalendar_.unixMs += returnAt;
        if (launch == 4) {
            instance.testCalendar_.unixMs += returnAt + test::fourHours;
            instance.testForeground_ = {{0, 0, 1000, 760}, true};
        }
        instance.start();
        SelfTest test{instance, directory, proof};
        const auto saved = test.life();
        if (launch < 2) {
            require(!(saved.flags & test::reunion) && saved.reward_left_ms == (launch ? 3000u : 0u),
                    "fake migration reunion or lost cooldown on restart");
            test.directPat();
            require(test.life().mood == 70 && test.life().calm_habit == 1, "restart duplicated reward");
        } else if (launch == 2) {
            require(saved.flags & PV_LIFE_REUNION_PENDING, "no offline reunion on cold start");
            test.tick(750);
            require((test.life().flags & PV_LIFE_REUNION_ACTIVE) && !test.life().reward_left_ms,
                    "missing offline reunion");
            test.pointer(WM_LBUTTONDOWN, test.grip(), 0);
            require(!(test.life().flags & test::reunion) && instance.gesture_.ticket(),
                    "real press did not interrupt reunion");
            test.send(WM_CAPTURECHANGED);
        } else {
            if (launch == 4) {
                require(saved.flags == PV_LIFE_SILENT && !test.delay(), "fullscreen startup");
                instance.testForeground_ = {};
                test.send(shellMessage, ABN_FULLSCREENAPP);
            }
            test.tick(751);
            require(!test.life().flags && test.life().mood == 70 && test.life().calm_habit == 1,
                    "offline reunion or reward replayed");
        }
        test.send(WM_CLOSE);
        require(instance.exitSaved_, "offline exit");
    }
    for (const bool noScreen : {false, true}) {
        core.open(L":memory:", PV_OPEN_PREVIEW);
        App preview(core, assets, true, true);
        const auto screen = preview.screen_;
        if (noScreen) preview.screen_ = {};
        else preview.testForeground_ = {screen.bounds, true};
        preview.start();
        SelfTest test{preview, directory, proof};
        require(!test.frame().adopted && !preview.panel_.window() && !test.delay() &&
                preview.visibility_.noScreen == noScreen, "silent preview adopted");
        preview.foregroundNotifications(true);
        const auto token = reinterpret_cast<HWINEVENTHOOK>(preview.pet_);
        const auto notify = [&] {
            App::onForeground(token, EVENT_SYSTEM_FOREGROUND, nullptr, 0, 0, 0, 0);
        };
        const auto drain = [&](Epoch origin) {
            MSG message{};
            require(PeekMessageW(&message, preview.pet_, foregroundMessage, foregroundMessage, PM_REMOVE) &&
                    message.hwnd == preview.pet_ && message.message == foregroundMessage &&
                    message.wParam == origin && !message.lParam, "preview foreground binding");
            DispatchMessageW(&message);
            test.observe();
        };
        const auto previous = preview.epoch_;
        notify(); // still queued when the shell restores the screen
        preview.screen_ = screen;
        preview.testForeground_ = {};
        if (noScreen) test.send(WM_DISPLAYCHANGE);
        else test.send(shellMessage, ABN_FULLSCREENAPP);
        require(test.frame().adopted && !preview.panel_.window() && test.delay() && preview.epoch_ &&
                preview.epoch_ != previous, "preview did not recover");
        preview.testForeground_ = {screen.bounds, true};
        notify();
        drain(previous);
        require(!preview.visibility_.hidden(), "old foreground event hid new preview");
        drain(preview.epoch_);
        require(preview.visibility_.fullscreen && !test.delay(), "preview failed to rebind foreground");
        preview.testForeground_ = {};
        notify();
        drain(preview.epoch_);
        require(!preview.visibility_.hidden() && test.delay(), "preview failed to resume");
        preview.foregroundNotifications(false);
    }
}

#include "companion_flow.hpp"
#include "menu_flow.hpp"
#include "adoption_flow.hpp"
#include "play_flow.hpp"
#include "roam_flow.hpp"
#include "ledge_flow.hpp"
#include "chain_flow.hpp"
#include "blow_flow.hpp"
#include "ground_flow.hpp"
#include "management_flow.hpp"
#include "journal_flow.hpp"
#include "desktop_flow.hpp"
#include "desktop_report.hpp"

void selfTest(Core& core, Assets& assets, const fs::path& output) {
    checkPortable();
    const auto checked = checkTiles(assets, core.info());
    Evidence evidence;
    Profiles profiles(core, output);
    DesktopTest desktop;
    desktop.run(profiles.root, output);
    ManagementTest management(output);
    management.guides(profiles.root);
    management.matrix(profiles.root);
    AdoptionTest adoption{executableDir(), profiles.root, output / L"adoption"};
    adoption.run();
    const auto play = PlayTest::run(profiles.root, output / L"play");
    const auto bubbles = BlowTest::run(profiles.root, output / L"bubble");
    const auto companion = GroundPlayTest::run(profiles.root, output);
    const auto roam = RoamTest::run(profiles.root, output / L"roam");
    const auto ledges = LedgeTest::run(profiles.root, output / L"ledge");
    const auto chains = ChainTest::run(profiles.root, output / L"chain", roam);
    const auto companions = SelfTest::companions(core, assets, profiles.root, output, evidence);
    const auto menuFile = profiles.root / L"菜单.sqlite3";
    test::fixedProfile(core, menuFile);
    {
        App instance(core, assets, true);
        instance.start();
        SelfTest test{instance, output, evidence};
        test.menuTouches();
        test.saveNotices(menuFile);
    }
    const auto speech = PromptTest::run(core, assets, profiles.root, output);
    const bool nativeStore = test::nativeStore(core, profiles.root);
    SelfTest::startup(core, assets, output, evidence, profiles.root / L"重开.sqlite3");
    for (int scenario = 0; scenario < 8; ++scenario) {
        core.open(L":memory:");
        App app(core, assets, true);
        app.start();
        SelfTest test{app, output, evidence};
        test.click(Command::Adopt);
        test.waitFor(15);
        switch (scenario) {
        case 0:
            test::dates(test, evidence.life);
            test.bubbles();
            break;
        case 1: test.reunion(); break;
        case 2: test::quietAndInterrupt(test); break;
        case 3: test.visibility(); break;
        case 4: test.rewards(); break;
        case 5: test::lockedWake(test, evidence.life); break;
        case 6: test::reunionHover(test, evidence.life); break;
        case 7: test.dialogue(); break;
        }
    }
    test::Autonomy routine;
    for (int run = 0; run < 2; ++run) {
        test::fixedProfile(core, profiles.root / (std::to_wstring(run) + L".sqlite3"));
        App app(core, assets, true);
        app.start();
        SelfTest test{app, output, evidence};
        test.area(test::work);
        auto stream = test::autonomy(test);
        if (run) require(stream.samples == routine.samples, "fixed adoption replay mismatch");
        else routine = std::move(stream);
        evidence.autonomous = routine.shows;
    }
    test::fixedProfile(core, profiles.root / L"过渡.sqlite3");
    {
        App app(core, assets, true);
        app.start();
        SelfTest test{app, output, evidence};
        test.transitions();
        require(evidence.transitions.size() == transitionTiles, "incomplete transition coverage");
        evidence.actions.reset(); // 原有回归仍须独立覆盖全部 32 个动作。
    }
    const auto fresh = profiles.root / L"新领养.sqlite3";
    core.open(fresh);
    {
        App app(core, assets, true);
        app.start();
        SelfTest test{app, output, evidence};
        test.adoption();
    }
    core.open(fresh);
    {
        App app(core, assets, true);
        app.start();
        require(core.name() == L"小星团" && core.life().days == 1, "new adoption reopen");
    }
    const auto file = profiles.root / L"星月档案.sqlite3";
    test::fixedProfile(core, file);
    {
        App app(core, assets, true);
        app.start();
        SelfTest test{app, output, evidence};
        test.waitFor(15);
        test.hover();
        test.gestures();
        test.interaction();
        test.falling();
        test.play();
        test.windows();
        test.localInput();
        test.performances();
        test.ledgeHighFive();
        test.zones();
        test.settings();
        for (unsigned i = 0; i < legacyActions; ++i)
            require(evidence.actions.test(i), "incomplete original action coverage");
        evidence.actions |= play.actions;
        evidence.actions |= roam.actions;
        evidence.actions |= ledges.actions;
        evidence.actions |= chains.actions;
        evidence.actions |= bubbles.actions;
        require(evidence.actions.all(), "incomplete action coverage");
    }
    for (int i = 0; i < 3; ++i) {
        core.open(file);
        App app(core, assets, true);
        app.start();
        const auto f = core.step();
        require(f.adopted && f.paused && f.reduced && f.size == 104 && core.name() == L"月亮糖",
                "profile reopen");
        ++evidence.reopens;
    }
    core.open(profiles.root / L"默认名称.sqlite3");
    {
        App app(core, assets, true);
        app.start();
        SelfTest test{app, output, evidence};
        test.click(Command::Adopt);
        require(core.name() == L"星月", "blank adoption should use default name");
        test.cursor(test.grip(), HTCLIENT, true);
        test.send(WM_CLOSE);
        require(!test.handActive(), "closed window retained hand cursor");
    }
    core.close();
    std::ofstream report(output / L"report.json");
    const auto& arc = evidence.paths.front();
    report << std::boolalpha << R"({"passed":true,"abi":)" << core.version() << ',';
    test::writeReport(report, checked, evidence.transitions, evidence.glides, evidence.gate, evidence.pointerDelay);
    evidence.life.report(report, core.lifeVersion());
    evidence.dialogue.report(report);
    speech.report(report);
    companions.report(report);
    adoption.report(report);
    play.report(report);
    roam.report(report);
    ledges.report(report);
    chains.report(report);
    bubbles.report(report);
    companion.report(report);
    management.report(report, ledges, bubbles, play);
    desktop.report(report);
    report << R"(,"autonomy_replay_samples":)" << routine.samples.size();
    report << R"(,"atlasCacheBytes":)" << assets.atlas.bytes()
           << R"(,"actions":)" << evidence.actions.count() << R"(,"native_store":)" << nativeStore
           << R"(,"replies":)" << evidence.replies << R"(,"reopens":)" << evidence.reopens
           << R"(,"panels":)" << evidence.panels << R"(,"hidden":)" << evidence.hidden
           << R"(,"clockTestMs":)" << evidence.idle << R"(,"pngs":)" << evidence.pngs
           << R"(,"autonomousShows":)" << evidence.autonomous
           << R"(,"firstFloorActivityMs":)" << evidence.activity
           << R"(,"windowLosses":)" << evidence.windows.losses
           << R"(,"flightTicks":)" << evidence.windows.flightTicks
           << R"(,"flightSamples":)" << evidence.windows.flightSamples
           << R"(,"floorSamples":)" << evidence.windows.floorSamples
           << R"(,"swatTiles":)" << evidence.swats.count()
           << R"(,"zoneTouches":)" << evidence.touches
           << R"(,"transitionTouches":)" << evidence.transitionTouches
           << R"(,"performanceTiles":)" << evidence.performanceTiles
           << R"(,"spreadMs":)" << arc.spread << R"(,"tossMs":)" << arc.duration
           << R"(,"glideSpeed":)" << arc.descent
           << R"(,"arcApex":[)" << arc.apex.x << ',' << arc.apex.y
           << R"(],"arcLanding":[)" << arc.landing.x << ',' << arc.landing.y << ']'
           << R"(,"throws":[)";
    for (std::size_t i = 0; i < evidence.paths.size(); ++i) {
        const auto& path = evidence.paths[i];
        if (i) report << ',';
        report << R"({"speed":)" << test::flicks[i].speed << R"(,"rise":)" << 624 - path.apex.y
               << R"(,"travel":)" << path.landing.x - 400 << R"(,"duration":)" << path.duration << '}';
    }
    report << "]}" << std::endl;
    report.close();
    require(report.good(), "test report");
    fs::copy_file(output / L"report.json", output / L"results.json", fs::copy_options::overwrite_existing);
}

} // namespace pv
