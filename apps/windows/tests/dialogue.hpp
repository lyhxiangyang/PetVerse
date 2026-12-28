#pragma once

#include "../src/panel.hpp"
#include <iomanip>
#include <ostream>

namespace pv::test {
struct Dialogue {
    static constexpr std::array<const wchar_t*, 6> names{
        L"cloud", L"ears", L"night", L"note", L"burst", L"mist"};
    static constexpr std::array<const wchar_t*, 3> groups{L"greet", L"affection", L"joke"};
    unsigned welcome = 0;
    std::array<std::array<unsigned, 4>, 3> replies{};
    std::array<std::wstring, 6> fonts{};
    bool stable = true;
    bool longText = false;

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
        out << "]}";
    }
};
} // namespace pv::test
