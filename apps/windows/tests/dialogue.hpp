#pragma once

#include "../src/panel.hpp"
#include <iomanip>
#include <ostream>
#include <set>

namespace pv::test {

// Export the complete native region once. Per-pixel calls into GDI can
// dominate a compatibility-layer replay with hundreds of full-size DIBs.
inline std::vector<BYTE> coverage(HRGN region, int width, int height) {
    const DWORD bytes = GetRegionData(region, 0, nullptr);
    require(bytes >= sizeof(RGNDATAHEADER), "window region data");
    std::vector<BYTE> storage(bytes);
    auto data = reinterpret_cast<RGNDATA*>(storage.data());
    require(GetRegionData(region, bytes, data) == bytes && data->rdh.iType == RDH_RECTANGLES &&
            data->rdh.dwSize == sizeof(RGNDATAHEADER) && data->rdh.nCount &&
            data->rdh.nCount <= (bytes - data->rdh.dwSize) / sizeof(RECT), "window region rectangles");
    std::vector<BYTE> mask(static_cast<size_t>(width) * height);
    const auto spans = reinterpret_cast<const RECT*>(data->Buffer);
    for (DWORD i = 0; i < data->rdh.nCount; ++i) {
        const auto& r = spans[i];
        const int left = std::clamp<int>(r.left, 0, width), right = std::clamp<int>(r.right, 0, width);
        for (int y = std::max(0L, r.top); y < std::min<int>(height, r.bottom); ++y) {
            auto line = mask.data() + y * width;
            std::fill(line + left, line + right, BYTE{255});
        }
    }
    // Check the exported shape independently against GDI.
    for (int y = 0; y < height; y += 29)
        for (int x = 0; x < width; x += 29)
            require(!!mask[y * width + x] == !!PtInRegion(region, x, y), "region mismatch");
    return mask;
}

struct Dialogue {
    static constexpr std::array<const wchar_t*, 6> names{
        L"cloud", L"ears", L"night", L"note", L"burst", L"mist"};
    static constexpr std::array<const wchar_t*, 3> groups{L"greet", L"affection", L"joke"};
    unsigned welcome = 0;
    std::array<std::array<unsigned, 4>, 3> replies{};
    std::array<std::wstring, 6> fonts{};
    bool stable = true;
    bool longText = false;
    unsigned formScales = 0;
    unsigned compositionChecks = 0;
    bool longHelp = false;
    bool keyboardReply = false;
    std::set<std::vector<BYTE>> silhouettes;

    // Compare the HWND hit regions independently of color, text and portrait.
    void shape(HWND window) {
        auto mask = CreateRectRgn(0, 0, 0, 0);
        require(mask && GetWindowRgn(window, mask) != ERROR, "native dialogue region");
        RECT box{};
        GetClientRect(window, &box);
        std::vector<BYTE> points;
        for (int y = 0; y < box.bottom; y += 6)
            for (int x = 0; x < box.right; x += 6)
                points.push_back(PtInRegion(mask, x, y) ? 1 : 0);
        DeleteObject(mask);
        require(silhouettes.insert(std::move(points)).second, "repeated bubble outline");
    }

    static void controls(HWND window) {
        auto mask = CreateRectRgn(0, 0, 0, 0);
        require(mask && GetWindowRgn(window, mask) != ERROR, "native control mask");
        bool inside = true;
        for (auto child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
            RECT r{};
            GetWindowRect(child, &r);
            MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&r), 2);
            const int pad = (r.right - r.left) / 10;
            const int mid = (r.top + r.bottom) / 2;
            inside &= (GetWindowLongPtrW(child, GWL_STYLE) & WS_TABSTOP) &&
                      r.right > r.left && r.bottom > r.top &&
                      PtInRegion(mask, r.left + pad, mid) && PtInRegion(mask, r.right - pad, mid);
        }
        DeleteObject(mask);
        require(inside, "control outside window region or unavailable to keyboard");
    }

    static std::array<RECT, 3> buttons(HWND window) {
        std::array<RECT, 3> result{};
        for (int n = 0; n < 3; ++n) {
            auto& r = result[n];
            require(GetWindowRect(GetDlgItem(window, id(Command::Greet) + n), &r) &&
                    r.right > r.left && r.bottom > r.top, "missing reply button");
        }
        return result;
    }

    void report(std::ostream& out) const {
        out << R"(,"bubbles":{"welcome":)" << welcome << R"(,"replies":[)";
        for (size_t i = 0; i < replies.size(); ++i) {
            if (i) out << ',';
            out << '[';
            for (size_t j = 0; j < replies[i].size(); ++j) {
                if (j) out << ',';
                out << replies[i][j];
            }
            out << ']';
        }
        out << R"(],"buttons_stable":)" << stable << R"(,"long_text_fits":)" << longText
            << R"(,"theme_fonts":[)";
        for (size_t i = 0; i < fonts.size(); ++i) {
            if (i) out << ',';
            out << std::quoted(utf8(fonts[i]));
        }
        out << R"(],"outlines":)" << silhouettes.size() << R"(,"keyboard_reply":)" << keyboardReply
            << R"(,"form_scales":)" << formScales << R"(,"composition_checks":)" << compositionChecks
            << R"(,"long_help_scroll":)" << longHelp << '}';
    }
};
} // namespace pv::test
