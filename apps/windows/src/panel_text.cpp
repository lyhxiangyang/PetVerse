#include "panel.hpp"
#include "panel_art.hpp"
#include <cwchar>

namespace pv {
namespace {
HFONT makeFont(const wchar_t* family, int pixels, int weight) {
    return CreateFontW(-pixels, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, family);
}

// Probe the selected face rather than assuming a requested font was
// installed. Wine and Windows can both substitute a Latin-only family.
const wchar_t* familyFor(HDC dc, unsigned theme, const std::wstring& text) {
    const auto choose = [&](std::initializer_list<const wchar_t*> candidates) -> const wchar_t* {
        for (const auto* name : candidates) {
            auto face = makeFont(name, 22, FW_NORMAL);
            if (!face) continue;
            const auto old = SelectObject(dc, face);
            std::vector<WORD> glyphs(text.size());
            const auto count = GetGlyphIndicesW(dc, text.c_str(), static_cast<int>(text.size()),
                                                glyphs.data(), GGI_MARK_NONEXISTING_GLYPHS);
            SelectObject(dc, old);
            DeleteObject(face);
            if (count == text.size() && std::all_of(glyphs.begin(), glyphs.end(),
                    [](WORD glyph) { return glyph && glyph != 0xffff; })) return name;
        }
        return nullptr;
    };
    switch (theme) {
    case PV_BUBBLE_CLOUD: return choose({L"YouYuan", L"Yuanti SC", L"幼圆", L"STYuanti-SC-Bold"});
    case PV_BUBBLE_EARS:  return choose({L"FZShuTi", L"Wawati SC", L"STXingkai", L"KaiTi", L"Kaiti SC"});
    case PV_BUBBLE_NIGHT: return choose({L"KaiTi", L"Kaiti SC", L"楷体", L"STKaiti", L"SimSun"});
    case PV_BUBBLE_NOTE:  return choose({L"FangSong", L"Hannotate SC", L"STFangsong", L"SimSun", L"Songti SC"});
    case PV_BUBBLE_BURST: return choose({L"SimHei", L"Heiti SC", L"Microsoft YaHei", L"PingFang SC"});
    default: return nullptr;
    }
}

// GDI sometimes treats a CJK sentence as one unbreakable word. Use actual
// cumulative advances, prefer a break after punctuation, keep pairs together
// and avoid an orphaned closing mark, glyph or low surrogate.
std::vector<std::wstring> wrap(HDC dc, const std::wstring& text, int width, bool balance) {
    if (width <= 0) return {};
    std::vector<std::wstring> rows;
    constexpr auto punctuation = L"。，、！？；：…）』」】”’.,!?;:";
    size_t start = 0;
    while (start < text.size()) {
        const auto end = std::min(text.find_first_of(L"\r\n", start), text.size());
        if (end == start) rows.emplace_back();
        while (start < end) {
            if (rows.size() >= 64) return {}; // Native scrolling handles longer text.
            const int length = static_cast<int>(end - start);
            std::vector<int> advances(length);
            SIZE size{};
            int fit = 0;
            if (!GetTextExtentExPointW(dc, text.data() + start, length, width, &fit, advances.data(), &size) ||
                !fit) return {};
            int count = fit;
            if (count < length) {
                const int lines = std::max(2L, (size.cx + width - 1) / width);
                // Avoid a final book row with just one character and a full stop.
                const bool even = balance || (lines == 2 && size.cx < width * 3 / 2);
                const int ideal = even ? size.cx / lines : width;
                int best = -1;
                for (int i = 1; i <= fit; ++i) {
                    const auto previous = text[start + i - 1], next = text[start + i];
                    if (IS_HIGH_SURROGATE(previous) || IS_LOW_SURROGATE(next) ||
                        std::wcschr(punctuation, next) || std::wcschr(L"（「『【‘“", previous) ||
                        (i == length - 1 && fit > 1) ||
                        (even && (i < 2 || size.cx - advances[i - 1] > width * (lines - 1)))) continue;
                    const bool stop = std::wcschr(punctuation, previous) != nullptr || previous == L' ';
                    const int penalty = std::abs(ideal - advances[i - 1]) +
                                        (stop ? 0 : even ? width / 2 : width / 11);
                    if (best < 0 || penalty < best) { best = penalty; count = i; }
                }
            }
            if (!count || IS_HIGH_SURROGATE(text[start + count - 1])) return {};
            rows.push_back(text.substr(start, count));
            start += count;
        }
        if (start == text.size()) break;
        if (text[start++] == L'\r' && start < text.size() && text[start] == L'\n') ++start;
    }
    return rows;
}

// Break the book at the sentence boundary nearest the middle, then wrap
// each page independently. If that would overflow, use the even row split.
int splitPages(HDC dc, const std::wstring& text, int width, int capacity, std::vector<std::wstring>& rows) {
    const int fallback = static_cast<int>((rows.size() + 1) / 2);
    if (fallback > capacity || rows.size() < 2) return fallback;
    const auto middle = text.size() / 2;
    size_t split = 0;
    for (size_t i = 1; i < text.size(); ++i) {
        if (!std::wcschr(L"。！？!?\n", text[i - 1])) continue;
        const auto distance = i > middle ? i - middle : middle - i;
        if (distance > text.size() / 6) continue;
        if (!split || distance < (split > middle ? split - middle : middle - split)) split = i;
    }
    if (!split) return fallback;
    auto left = wrap(dc, text.substr(0, split), width, false);
    auto right = wrap(dc, text.substr(split), width, false);
    if (left.empty() || right.empty() || static_cast<int>(std::max(left.size(), right.size())) > capacity)
        return fallback;
    const int column = static_cast<int>(left.size());
    rows = std::move(left);
    rows.insert(rows.end(), right.begin(), right.end());
    return column;
}
} // namespace

HFONT uiFont(int pixels, int weight) {
    // CreateFont can silently substitute a Latin-only family. Check the actual
    // glyphs once, using only locally installed fonts and an offscreen DC.
    static const wchar_t* family = [] {
        constexpr wchar_t probe[] = L"伙伴领养昵称关闭互动";
        WORD glyphs[std::size(probe) - 1]{};
        const auto dc = CreateCompatibleDC(nullptr);
        const wchar_t* found = L"Microsoft YaHei UI";
        for (auto candidate : {L"Microsoft YaHei UI", L"Microsoft YaHei", L"DengXian",
                               L"SimHei", L"SimSun", L"Noto Sans CJK SC", L"Source Han Sans SC",
                               L"PingFang SC", L"Heiti SC", L"Arial Unicode MS"}) {
            auto face = makeFont(candidate, 16, FW_NORMAL);
            if (!face) continue;
            auto old = SelectObject(dc, face);
            const auto n = GetGlyphIndicesW(dc, probe, static_cast<int>(std::size(glyphs)), glyphs,
                                             GGI_MARK_NONEXISTING_GLYPHS);
            SelectObject(dc, old);
            DeleteObject(face);
            if (n == std::size(glyphs) && std::all_of(std::begin(glyphs), std::end(glyphs),
                                                      [](WORD g) { return g && g != 0xffff; })) {
                found = candidate;
                break;
            }
        }
        DeleteDC(dc);
        return found;
    }();
    return makeFont(family, pixels, weight);
}

bool drawLabel(HDC dc, Scale scale, const std::wstring& text, int x, int y, int width, int height, int points,
                  COLORREF color, int weight, UINT align, int minimumPoints) {
    const auto px = [scale](int n) { return scale.pixels(n); };
    auto face = uiFont(px(points), weight);
    const auto old = SelectObject(dc, face);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT rect{px(x), px(y), px(x + width), px(y + height)};
    UINT flags = DT_NOPREFIX | align;
    bool fits = true;
    if (align & DT_WORDBREAK) {
        RECT measured = rect;
        const auto measure = [&] {
            measured = rect;
            return DrawTextW(dc, text.c_str(), -1, &measured, flags | DT_CALCRECT) &&
                   measured.right <= rect.right && measured.bottom <= rect.bottom;
        };
        fits = measure();
        while (!fits && minimumPoints && points > minimumPoints) {
            SelectObject(dc, old);
            DeleteObject(face);
            face = uiFont(px(--points), weight);
            SelectObject(dc, face);
            fits = measure();
        }
        rect.top += std::max(0L, (rect.bottom - measured.bottom) / 2);
    } else {
        flags |= DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS;
        const auto fitsLine = [&] {
            SIZE extent{};
            return GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &extent) &&
                   extent.cx <= rect.right - rect.left && extent.cy <= rect.bottom - rect.top;
        };
        fits = fitsLine();
        while (!fits && minimumPoints && points > minimumPoints) {
            SelectObject(dc, old);
            DeleteObject(face);
            face = uiFont(px(--points), weight);
            SelectObject(dc, face);
            fits = fitsLine();
        }
    }
    fits &= DrawTextW(dc, text.c_str(), -1, &rect, flags) != 0;
    SelectObject(dc, old);
    DeleteObject(face);
    return fits;
}

bool drawParagraph(HDC dc, Scale scale, unsigned theme, std::wstring& typeface,
                   const std::wstring& text, int x, int y, int w, int h, int pt, bool compact, int lift) {
    const auto px = [scale](int n) { return scale.pixels(n); };
    const bool chat = theme != 0;
    const int weight = theme == PV_BUBBLE_BURST ? FW_BOLD :
                       theme == PV_BUBBLE_CLOUD ? FW_SEMIBOLD : FW_NORMAL;
    const bool shortLine = chat && text.size() <= 28;
    const auto* family = shortLine ? familyFor(dc, theme, text) : nullptr;
    const int first = shortLine ? (theme == PV_BUBBLE_MIST || theme == PV_BUBBLE_CLOUD ? 18 :
                      theme == PV_BUBBLE_BURST ? 19 : 20) : chat ? 16 : pt;
    typeface.clear();
    for (int points = first; points >= (compact ? 15 : 12); --points) {
        auto face = family ? makeFont(family, px(points), weight) : uiFont(px(points), shortLine ? weight : FW_NORMAL);
        if (!face) continue;
        const auto old = SelectObject(dc, face);
        const auto lineWidth = px(w) - 2;
        auto rows = wrap(dc, text, lineWidth, chat);
        TEXTMETRICW tm{};
        const bool measured = GetTextMetricsW(dc, &tm) != FALSE;
        const int spacing = px(compact ? 4 : shortLine ? 6 : 2);
        const int step = std::max(1L, tm.tmHeight + spacing);
        const int split = chat ? static_cast<int>(rows.size()) :
            splitPages(dc, text, lineWidth, (px(h) + spacing) / step, rows);
        const int height = std::max(split, static_cast<int>(rows.size()) - split) * step - spacing;
        bool fits = measured && height <= px(h) && !rows.empty() && (!compact || rows.size() <= 2);
        for (const auto& row : rows) {
            SIZE extent{};
            if (!GetTextExtentPoint32W(dc, row.c_str(), static_cast<int>(row.size()), &extent) ||
                extent.cx > px(w) || extent.cy > tm.tmHeight) fits = false;
        }
        if (fits) {
            wchar_t actual[LF_FACESIZE]{};
            GetTextFaceW(dc, LF_FACESIZE, actual);
            typeface = actual;
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, chat ? art::rgb(art::palette(theme).ink) : RGB(54, 38, 82));
            const int start = px(y) + std::max(0, (px(h) - height) / 2 - px(lift));
            for (size_t n = 0; n < rows.size(); ++n) {
                const auto& row = rows[n];
                const int i = static_cast<int>(n);
                const int left = x + (i < split ? 0 : 254);
                const int top = start + (i < split ? i : i - split) * step;
                RECT rect{px(left), top, px(left + w), top + tm.tmHeight};
                fits &= DrawTextW(dc, row.c_str(), -1, &rect, DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER |
                          (chat ? DT_CENTER : DT_LEFT)) != 0;
            }
        }
        SelectObject(dc, old);
        DeleteObject(face);
        if (fits) return true;
    }
    return false;
}

void Panel::paragraph(HDC dc, const std::wstring& text, int x, int y, int w, int h, int pt) {
    const bool chat = view_ == View::Chat;
    textFits_ = drawParagraph(dc, scale_, chat ? bubble_ : 0u, typeface_, text, x, y, w, h, pt, false);
    if (textFits_) {
        if (reading_) DestroyWindow(std::exchange(reading_, nullptr));
        return;
    }
    // Unusually long framework text stays fully accessible with a native reading control.
    auto face = uiFont(px(15), FW_NORMAL);
    if (!reading_) {
        reading_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                    WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                    0, 0, 0, 0, window_, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(reading_ != nullptr, "long text control");
    }
    SetWindowPos(reading_, nullptr, px(x), px(y), px(chat ? w : w + 254), px(h),
                 SWP_NOACTIVATE | SWP_NOZORDER);
    SendMessageW(reading_, WM_SETFONT, reinterpret_cast<WPARAM>(face), FALSE);
    if (editFont_) DeleteObject(editFont_);
    editFont_ = face;
    SetWindowTextW(reading_, text.c_str());
}

} // namespace pv
