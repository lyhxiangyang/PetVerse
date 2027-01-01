#include "prompt.hpp"
#include "dialogue.hpp"
#include "../src/panel_art.hpp"
#include <fstream>

namespace pv {
namespace {
using Action = PromptAction;

void encode(Surface& view, const fs::path& path) {
    constexpr CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
    require(view.image().Save(path.c_str(), &png, nullptr) == g::Ok, "save speech PNG");
    g::Bitmap check(path.c_str());
    require(check.GetLastStatus() == g::Ok && check.GetWidth() == static_cast<UINT>(view.width()) &&
            check.GetHeight() == static_cast<UINT>(view.height()), "read speech PNG");
}

Area bounds(HWND window, HWND child) {
    RECT rect{};
    require(child && GetWindowRect(child, &rect), "missing speech child");
    MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&rect), 2);
    return pixelsOf(rect);
}

void writeRect(std::ostream& out, Area rect) {
    out << '[' << rect.left / 2 << ',' << rect.top / 2 << ',' << rect.width() / 2 << ',' << rect.height() / 2 << ']';
}
}

HWND PromptTest::child(Action key) const {
    return GetDlgItem(surface().window(), static_cast<int>(key));
}

void PromptTest::checkControls() const {
    auto& prompt = surface();
    const auto window = prompt.window();
    const auto entry = prompt.entry();
    const auto& layout = prompt.layout_;
    require(window && !IsWindowVisible(window) && prompt.visible(), "hidden speech presentation");
    const auto region = CreateRectRgn(0, 0, 0, 0);
    require(region && GetWindowRgn(window, region) != ERROR, "speech region");
    const bool asking = entry.kind == PV_PRO_ASK;
    require(child(Action::Body) && child(Action::Close) && (!!child(Action::Accept) == asking) &&
            (!!child(Action::Later) == asking) && (!!child(Action::Another) == prompt.preview()) &&
            (!!child(Action::Journal) == (prompt.preview() && app.formal())),
            "missing or surplus speech controls");
    std::vector<Area> used;
    for (const auto action : {Action::Body, Action::Accept, Action::Later, Action::Close, Action::Another, Action::Journal}) {
        const auto control = child(action);
        if (!control) continue;
        wchar_t caption[PV_PRO_TEXT_CAPACITY]{}, role[32]{};
        require(GetWindowTextW(control, caption, static_cast<int>(std::size(caption))) &&
                GetClassNameW(control, role, static_cast<int>(std::size(role))), "speech accessible name");
        const bool body = action == Action::Body;
        require(lstrcmpiW(role, body ? L"STATIC" : L"BUTTON") == 0 &&
                (body || (GetWindowLongPtrW(control, GWL_STYLE) & WS_TABSTOP)), "speech role or keyboard path");
        const auto field = body ? (entry.kind == PV_PRO_REPLY ? PV_PRO_RESPONSE : PV_PRO_TEXT) :
                           action == Action::Accept ? PV_PRO_ACCEPT : action == Action::Later ? PV_PRO_DEFER : 0;
        if (field && contextual) {
            const auto key = body ? PV_DESK_LINE : action == Action::Accept ? PV_DESK_LABEL_A : PV_DESK_LABEL_B;
            require(app.core_.deskText(app.epoch_, prompt.ticket(), key) == caption, "stale desktop label");
        } else if (field) require(app.core_.line(entry.line_id, field) == caption, "speech text changed");
        const auto r = bounds(window, control);
        for (const auto rect : used)
            require(r.right <= rect.left || r.left >= rect.right || r.bottom <= rect.top || r.top >= rect.bottom,
                    "overlapping speech controls");
        used.push_back(r);
        const int pad = layout.scale.pixels(4);
        for (const int x : {r.left + pad, r.right - pad})
            for (const int y : {r.top + pad, r.bottom - pad})
                require(PtInRegion(region, x, y) != FALSE, "clipped speech control");
        if (!prompt.preview()) require(SendMessageW(control, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE,
                                       "child requested activation");
    }
    DeleteObject(region);
    if (!prompt.preview()) require((GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_NOACTIVATE) &&
                                    SendMessageW(window, WM_MOUSEACTIVATE, 0, 0) == MA_NOACTIVATE,
                                    "automatic speech requested activation");
}

void PromptTest::save(const fs::path& path, const fs::path& dark) const {
    checkControls();
    const auto window = surface().window();
    RECT size{};
    require(GetClientRect(window, &size) != FALSE, "speech rectangle");
    Surface image(size.right, size.bottom);
    require(SendMessageW(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(image.dc()),
                         PRF_CLIENT | PRF_CHILDREN) != 0, "speech print");
    const auto mask = CreateRectRgn(0, 0, 0, 0);
    require(mask && GetWindowRgn(window, mask) != ERROR, "speech mask");
    GdiFlush();
    const auto pixels = test::coverage(mask, image.width(), image.height());
    int clear = 0, ink = 0;
    const auto body = bounds(window, child(Action::Body));
    const bool lightText = surface().entry().bubble == PV_BUBBLE_NIGHT;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            auto& p = image.pixels()[y * image.width() + x];
            if (!pixels[y * image.width() + x]) {
                ++clear;
                p = {};
            } else {
                p.a = 255;
                if (x > body.left && x < body.right && y > body.top && y < body.bottom &&
                    (lightText ? p.g > 150 : p.g < 100)) ++ink;
            }
        }
    }
    DeleteObject(mask);
    require(clear > image.width() && ink > 30, "speech transparency or text missing");
    if (!path.empty()) encode(image, path);
    if (dark.empty()) return;
    Surface board(image.width() + 64, image.height() + 64);
    {
        auto bitmap = board.image();
        g::Graphics canvas(&bitmap);
        canvas.Clear(g::Color(0, 0, 0, 0));
        art::Path backdrop(0, 0);
        backdrop.rounded(0, 0, static_cast<float>(board.width()), static_cast<float>(board.height()), 24);
        art::wash(canvas, backdrop, 0x14182b, 0x333351, 0, static_cast<float>(board.height()));
    }
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const auto p = image.pixels()[y * image.width() + x];
            if (p.a) board.pixels()[(y + 32) * board.width() + x + 32] = p;
        }
    encode(board, dark);
}

void PromptTest::saveDesk(const std::string& name, std::ostream& positions) const {
    auto& prompt = surface();
    require(contextual && prompt.ticket() && prompt.layout_.scale.dpi == 192, "desk evidence scale");
    save(folder / (name + ".png"));
    positions << '"' << name << R"(":{"width":)" << prompt.background_.width() / 2
              << R"(,"height":)" << prompt.background_.height() / 2 << R"(,"close":)";
    writeRect(positions, bounds(prompt.window(), child(Action::Close)));
    if (prompt.entry().kind == PV_PRO_ASK) {
        positions << R"(,"accept":)";
        writeRect(positions, bounds(prompt.window(), child(Action::Accept)));
        positions << R"(,"later":)";
        writeRect(positions, bounds(prompt.window(), child(Action::Later)));
    }
    positions << '}';
}

void PromptTest::catalogue() {
    for (const auto dir : {L"lines", L"dark", L"compact", L"scales"})
        fs::create_directories(folder / dir);
    auto& prompt = surface();
    const auto render = [&](PvProactiveExample entry, unsigned dpi, int size, bool narrow) {
        const Scale scale{dpi};
        const Area area{-scale.pixels(narrow ? 322 : 800), -scale.pixels(550), 0, 0};
        const Point pet{narrow ? area.left : area.left / 2 - scale.pixels(size) / 2,
                        narrow ? area.top : -scale.pixels(size)};
        const auto layout = promptLayout(area, scale, pet, scale.pixels(size), false, entry.kind == PV_PRO_ASK);
        require(layout && layout->place.below == narrow && prompt.prepare(entry, 0, *layout) &&
                prompt.present(), "speech layout or hidden presentation");
    };
    std::ofstream positions(folder / L"layout.json");
    positions << R"({"scale":2,"units":"x,y,width,height","lines":{)";
    for (unsigned number = 1; number <= PV_PRO_MAX_LINES; ++number) {
        auto entry = app.core_.example(0, number);
        if (!entry.line_id) continue;
        require(entry.line_id == number, "unstable speech ID");
        ++proof.lines;
        for (const bool reply : {false, true}) {
            if (reply && entry.kind != PV_PRO_ASK) break;
            if (reply) {
                entry.kind = PV_PRO_REPLY;
                ++proof.invitations;
            }
            const auto name = std::wstring(number < 10 ? L"B0" : L"B") +
                              std::to_wstring(number) + (reply ? L"-yes" : L"");
            render(entry, 192, 104, false);
            save(folder / L"lines" / (name + L".png"));
            if (reply || proof.lines > 1) positions << ',';
            positions << '"' << utf8(name) << R"(":{"width":)" << prompt.background_.width() / 2
                      << R"(,"height":)" << prompt.background_.height() / 2 << R"(,"close":)";
            writeRect(positions, bounds(prompt.window(), child(Action::Close)));
            if (entry.kind == PV_PRO_ASK) {
                positions << R"(,"accept":)";
                writeRect(positions, bounds(prompt.window(), child(Action::Accept)));
                positions << R"(,"later":)";
                writeRect(positions, bounds(prompt.window(), child(Action::Later)));
            }
            positions << '}';
        }
    }
    positions << "}}" << std::endl;
    require(positions.good(), "speech geometry");
    test::Dialogue shapes;
    for (const auto theme : exampleOrder) {
        constexpr unsigned representatives[]{3, 7, 13, 19, 26, 33};
        const auto number = representatives[theme - 1];
        const auto entry = app.core_.example(0, number);
        require(entry.line_id == number && entry.bubble == theme, "missing theme representative");
        const auto name = std::wstring(test::Dialogue::names[theme - 1]);
        render(entry, 192, 104, false);
        shapes.shape(prompt.window());
        save(folder / (name + L".png"), folder / L"dark" / (name + L".png"));
        for (const auto dpi : {96u, 144u, 192u}) {
            render(entry, dpi, 96, false);
            save(folder / L"scales" / (name + L"-" + std::to_wstring(dpi) + L".png"));
            render(entry, dpi, 104, true);
            save(folder / L"compact" / (name + L"-" + std::to_wstring(dpi) + L".png"));
        }
        ++proof.variants;
    }
    prompt.close();
    require(proof.lines == 36 && proof.invitations == 16 && proof.variants == 6, "incomplete speech coverage");
}

} // namespace pv
