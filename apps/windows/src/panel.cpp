#include "panel.hpp"

namespace pv {
namespace {

constexpr auto panelClass = L"PetVerse.Starmoon.Card";
constexpr COLORREF ink = RGB(54, 38, 82);
constexpr COLORREF muted = RGB(105, 92, 128);
constexpr COLORREF purple = RGB(98, 64, 159);
constexpr COLORREF white = RGB(255, 255, 255);
constexpr int editId = 100;
constexpr std::array<const wchar_t*, 3> choices{L"打招呼", L"撒个娇", L"讲笑话"};
constexpr std::array<const wchar_t*, 4> gestures{
    L"单击摸摸", L"双击互动", L"按住拖动", L"右键菜单"};
constexpr int helpFooter = 390;

HFONT makeFont(const wchar_t* family, int pixels, int weight) {
    return CreateFontW(-pixels, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, family);
}

HFONT font(int pixels, int weight) {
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

void rounded(g::Graphics& graphics, float x, float y, float w, float h, float radius,
             g::Color fill, g::Color stroke = g::Color(0, 0, 0, 0), float line = 1.f) {
    g::GraphicsPath path;
    const float d = radius * 2;
    path.AddArc(x, y, d, d, 180.f, 90.f);
    path.AddArc(x + w - d, y, d, d, 270.f, 90.f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.f, 90.f);
    path.AddArc(x, y + h - d, d, d, 90.f, 90.f);
    path.CloseFigure();
    g::SolidBrush brush(fill);
    graphics.FillPath(&brush, &path);
    if (stroke.GetAlpha()) {
        g::Pen pen(stroke, line);
        graphics.DrawPath(&pen, &path);
    }
}

void symbol(g::Graphics& graphics, int index, float x, float y, g::Color color) {
    g::Pen pen(color, 1.7f);
    pen.SetLineCap(g::LineCapRound, g::LineCapRound, g::DashCapRound);
    const auto saved = graphics.Save();
    graphics.TranslateTransform(x, y);
    switch (index) {
    case 0:
        heart(graphics, 0, 0, 7, color);
        break;
    case 1:
        rounded(graphics, -8, -7, 16, 12, 5, g::Color(0, 0, 0, 0), color, 1.7f);
        graphics.DrawLine(&pen, -1, 5, -4, 8);
        for (int i : {-4, 0, 4}) graphics.DrawLine(&pen, i, -1, i, 0);
        break;
    case 2:
        for (int i = 0; i < 4; ++i) {
            graphics.DrawLine(&pen, 0, 0, 0, -8);
            graphics.DrawLine(&pen, 0, -8, -3, -5);
            graphics.DrawLine(&pen, 0, -8, 3, -5);
            graphics.RotateTransform(90.f);
        }
        break;
    case 3:
        rounded(graphics, -6, -8, 12, 16, 6, g::Color(0, 0, 0, 0), color, 1.7f);
        graphics.DrawLine(&pen, 0, -8, 0, -1);
        graphics.DrawLine(&pen, -6, -1, 6, -1);
        graphics.DrawLine(&pen, 2, -5, 3, -4);
        break;
    }
    graphics.Restore(saved);
}

void hero(g::Graphics& graphics, g::Bitmap& portrait, float center, float top, float size) {
    const float middle = top + size / 2;
    const float ratio = size / 176.f;
    const auto saved = graphics.Save();
    graphics.TranslateTransform(center, middle);
    graphics.ScaleTransform(ratio, ratio);
    g::SolidBrush halo(g::Color(100, 224, 212, 255));
    g::SolidBrush inner(g::Color(172, 255, 252, 252));
    graphics.FillEllipse(&halo, -91, -91, 182, 182);
    graphics.FillEllipse(&inner, -80, -80, 160, 160);
    const auto orbit = graphics.Save();
    graphics.RotateTransform(-15.f);
    g::Pen thread(g::Color(174, 196, 169, 233), 1.15f);
    graphics.DrawEllipse(&thread, -140, -52, 280, 104);
    graphics.Restore(orbit);
    for (int i = 0; i < 7; ++i) {
        g::SolidBrush shadow(g::Color(11, 87, 48, 126));
        graphics.FillEllipse(&shadow, -65 + i * 4, 72 + i, 130 - i * 8, 20 - 2 * i);
    }
    spark(graphics, -118, -45, 11, g::Color(255, 247, 173, 60));
    spark(graphics, -103, -57, 5, g::Color(255, 255, 198, 81));
    spark(graphics, 105, 45, 9, g::Color(255, 250, 182, 66));
    spark(graphics, 132, -41, 7, g::Color(255, 150, 109, 222));
    spark(graphics, -99, 61, 6, g::Color(255, 173, 145, 228));
    graphics.Restore(saved);
    drawPortrait(graphics, portrait, center - size / 2, top, size);
}

} // namespace

bool Panel::label(HDC dc, const std::wstring& text, int x, int y, int width, int height, int points,
                  COLORREF color, int weight, UINT align, int minimumPoints) const {
    auto face = font(px(points), weight);
    const auto old = SelectObject(dc, face);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT rect{px(x), px(y), px(x + width), px(y + height)};
    UINT flags = DT_NOPREFIX | align;
    bool fits = true;
    if (align & DT_WORDBREAK) {
        RECT measured = rect;
        DrawTextW(dc, text.c_str(), -1, &measured, flags | DT_CALCRECT);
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
            face = font(px(--points), weight);
            SelectObject(dc, face);
            fits = fitsLine();
        }
    }
    DrawTextW(dc, text.c_str(), -1, &rect, flags);
    SelectObject(dc, old);
    DeleteObject(face);
    return fits;
}

void Panel::background() {
    HDC dc = background_.dc();
    const bool adopt = view_ == View::Adoption;
    const bool form = adopt || view_ == View::Rename;
    const int top = cardTop();
    {
        g::Graphics graphics(dc);
        quality(graphics);
        const float factor = static_cast<float>(scale_.dpi) / 96.f;
        graphics.ScaleTransform(factor, factor);
        graphics.Clear(g::Color(255, 255, 252, 248));
        if (form) {
            g::LinearGradientBrush sky(g::Point(0, 0), g::Point(0, 311),
                                       g::Color(255, 237, 230, 255), g::Color(255, 255, 252, 248));
            graphics.FillRectangle(&sky, 0, 0, 416, 311);
            hero(graphics, *assets_.portrait, 208, adopt ? 39.f : 35.f, adopt ? 176.f : 110.f);
            spark(graphics, 31, 28, 9, g::Color(255, 130, 88, 194));
            const auto border = error_ ? g::Color(255, 204, 74, 89) :
                GetFocus() == edit_ ? g::Color(255, 128, 88, 195) : g::Color(255, 218, 209, 231);
            rounded(graphics, 32, static_cast<float>(fieldTop()), 352, 45, 12,
                    g::Color(255, 255, 255, 255), border, 1.5f);
            if (adopt) {
                for (int i = 0; i < 4; ++i) {
                    symbol(graphics, i, static_cast<float>(76 + 88 * i), 380, g::Color(255, 126, 78, 181));
                }
            }
        } else if (view_ == View::Chat) {
            graphics.TranslateTransform(0.f, static_cast<float>(top));
            const auto cream = g::Color(255, 255, 251, 240);
            const auto edge = g::Color(255, 235, 193, 125);
            rounded(graphics, 1, 1, bubbleWidth - 2, bubbleCard - 2, 23, cream, edge, 1.5f);
            const float n = static_cast<float>(scale_.points(tailX_));
            const float rim = below_ ? 1.f : bubbleCard - 1.f;
            const float sign = below_ ? -1.f : 1.f;
            const g::PointF arrow[]{{n - 16.f, rim - sign}, {n, rim + 13.f * sign},
                                     {n + 16.f, rim - sign}};
            g::SolidBrush brush(cream);
            g::Pen pen(edge, 1.5f);
            graphics.FillPolygon(&brush, arrow, 3);
            graphics.DrawLines(&pen, arrow, 3);
            drawPortrait(graphics, *assets_.portrait, 20, 14, 43);
            spark(graphics, 278, 32, 6, g::Color(160, 249, 179, 55));
            spark(graphics, 287, 23, 3, g::Color(190, 245, 178, 66));
            if (!status_.empty())
                rounded(graphics, 20, 64, 332, 29, 10, g::Color(255, 242, 235, 255));
        } else {
            drawPortrait(graphics, *assets_.portrait, 29, 20, 65);
            rounded(graphics, 24, 98, 368, 78, 16, g::Color(255, 242, 235, 255),
                    g::Color(255, 233, 222, 251), 1.f);
            for (int i = 0; i < static_cast<int>(gestures.size()); ++i)
                symbol(graphics, i, static_cast<float>(76 + 88 * i), 123, g::Color(255, 121, 80, 180));
        }
    }

    if (form) {
        label(dc, L"PetVerse", 46, 14, 130, 28, 15, purple, FW_BOLD, DT_LEFT);
        label(dc, adopt ? L"你好呀，我是" + assets_.defaultName : L"换个昵称", 16, adopt ? 221 : 155,
              384, 37, 24, ink, FW_BOLD);
        label(dc, L"昵称", 34, fieldTop() - 31, 50, 25, 14, ink, FW_SEMIBOLD, DT_LEFT);
        const auto hint = error_ ? L"请输入 1 到 24 个有效字符，再试一次" :
                          adopt ? L"选填，留空就叫我「" + assets_.defaultName + L"」" : L"最多 24 个字符";
        label(dc, hint, 82, fieldTop() - 31, 300, 25, 13, error_ ? RGB(176, 43, 63) : muted,
              FW_NORMAL, DT_RIGHT);
        if (adopt) {
            for (int i = 0; i < 4; ++i)
                label(dc, gestures[i], 32 + 88 * i, 394, 88, 27, 14, ink);
        }
    } else if (view_ == View::Chat) {
        nameFits_ = label(dc, name_, 75, top + 12, 193, 25, 17, ink, FW_BOLD, DT_LEFT);
        label(dc, L"本地互动", 75, top + 37, 196, 21, 13, muted, FW_NORMAL, DT_LEFT);
        statusFits_ = !status_.empty() &&
            label(dc, status_, 26, top + 64, 320, 29, 14, purple, FW_SEMIBOLD, DT_CENTER, 11);
        paragraph(dc, text_, 20, top + 96, 332, 72, 16);
    } else {
        label(dc, assets_.displayName, 109, 20, 244, 35, 22, ink, FW_BOLD, DT_LEFT);
        label(dc, L"手势与互动", 109, 55, 244, 22, 14, muted, FW_NORMAL, DT_LEFT);
        for (int i = 0; i < static_cast<int>(gestures.size()); ++i)
            label(dc, gestures[i], 32 + 88 * i, 136, 88, 27, 14, purple, FW_SEMIBOLD);
        paragraph(dc, assets_.help, 32, 190, 352, 194, 15);
        label(dc, L"找不到我？单击任务栏通知区域的头像。", 18, helpFooter, 380, 36, 14, purple);
    }
}

// Short copy stays on the painted card. Provide a native scrollable reading
// surface for long localized help and replies, without cutting text mid-line.
void Panel::paragraph(HDC dc, const std::wstring& text, int x, int y, int w, int h, int pt) {
    auto face = font(px(pt), FW_NORMAL);
    const auto old = SelectObject(dc, face);
    auto copy = text;
    const auto measure = [&] {
        RECT bounds{0, 0, px(w), 0};
        DrawTextW(dc, copy.c_str(), -1, &bounds, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
        return bounds;
    };
    auto needed = measure();
    // Some fonts report a Chinese sentence as one unbreakable word. Try a
    // balanced break at punctuation before using the native scrolling edit.
    if (view_ == View::Chat && needed.right > px(w)) {
        const auto middle = copy.size() / 2;
        const auto before = copy.find_last_of(L"。！？、，：；…", middle);
        const auto after = copy.find_first_of(L"。！？、，：；…", middle);
        const auto split = before != std::wstring::npos && middle - before < after - middle ? before : after;
        if (split != std::wstring::npos && split + 1 < copy.size()) {
            copy.insert(split + 1, 1, L'\n');
            needed = measure();
        }
    }
    SelectObject(dc, old);
    if (needed.bottom <= px(h) && needed.right <= px(w)) {
        if (reading_) DestroyWindow(std::exchange(reading_, nullptr));
        DeleteObject(face);
        label(dc, copy, x, y, w, h, pt, ink, FW_NORMAL,
              (view_ == View::Chat ? DT_CENTER : DT_LEFT) | DT_WORDBREAK);
        return;
    }
    if (!reading_) {
        reading_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                    WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                    0, 0, 0, 0, window_, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(reading_ != nullptr, "long text control");
    }
    SetWindowPos(reading_, nullptr, px(x), px(y), px(w), px(h), SWP_NOACTIVATE | SWP_NOZORDER);
    SendMessageW(reading_, WM_SETFONT, reinterpret_cast<WPARAM>(face), FALSE);
    if (editFont_) DeleteObject(editFont_);
    editFont_ = face;
    SetWindowTextW(reading_, text.c_str());
}

void Panel::button(HWND control, HDC target, UINT state) {
    const int code = GetDlgCtrlID(control);
    RECT rect{};
    GetWindowRect(control, &rect);
    MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&rect), 2);
    const int width = rect.right - rect.left, height = rect.bottom - rect.top;
    if (width < 1 || height < 1) return;
    Surface local(width, height);
    BitBlt(local.dc(), 0, 0, width, height, background_.dc(), rect.left, rect.top, SRCCOPY);
    const int w = static_cast<int>(std::lround(scale_.points(width)));
    const int h = static_cast<int>(std::lround(scale_.points(height)));
    const bool close = code == id(Command::Dismiss);
    const bool options = view_ == View::Chat && !close;
    const int index = code - id(Command::Greet);
    const bool active = !close && (!options || index == choice_);
    const bool pressed = (state & ODS_SELECTED) != 0;
    const bool hover = control == hot_;
    const bool focus = (state & ODS_FOCUS) != 0 && !(state & ODS_NOFOCUSRECT);
    const auto emphasis = pressed ? g::Color(255, 82, 50, 143) :
                          hover ? g::Color(255, 127, 87, 197) : g::Color(255, 107, 70, 175);
    const auto soft = pressed ? g::Color(255, 223, 208, 249) :
                      hover ? g::Color(255, 239, 227, 255) : g::Color(255, 255, 253, 249);
    {
        g::Graphics graphics(local.dc());
        quality(graphics);
        const float factor = static_cast<float>(scale_.dpi) / 96.f;
        graphics.ScaleTransform(factor, factor);
        const float radius = close || options ? static_cast<float>(h - 4) / 2 : 14.f;
        if (!close || hover || pressed) {
            const auto edge = active ? emphasis : g::Color(255, 220, 204, 233);
            rounded(graphics, 2, 2, static_cast<float>(w - 4), static_cast<float>(h - 4), radius,
                    active ? emphasis : soft, edge);
        }
        if (focus) {
            rounded(graphics, 5, 5, static_cast<float>(w - 10), static_cast<float>(h - 10),
                    radius - 3.f, g::Color(0, 0, 0, 0),
                    active ? g::Color(255, 232, 216, 255) : g::Color(255, 130, 87, 194));
        }
        if (close) {
            g::Pen x(g::Color(255, 99, 77, 123), 1.8f);
            x.SetLineCap(g::LineCapRound, g::LineCapRound, g::DashCapRound);
            const int center = view_ == View::Chat ? 16 : w / 2;
            graphics.DrawLine(&x, center - 4, h / 2 - 4, center + 4, h / 2 + 4);
            graphics.DrawLine(&x, center - 4, h / 2 + 4, center + 4, h / 2 - 4);
        } else if (options) {
            const auto accent = active ? g::Color(255, 255, 238, 174) : g::Color(255, 134, 89, 190);
            if (index == 2) spark(graphics, 26, 22, 8, accent);
            else symbol(graphics, index == 1 ? 0 : 1, 26, 22, accent);
        }
    }
    if (close && view_ == View::Chat) label(local.dc(), L"关闭", 24, 0, w - 30, h, 13, muted);
    else if (!close) {
        wchar_t value[64]{};
        GetWindowTextW(control, value, static_cast<int>(std::size(value)));
        label(local.dc(), value, options ? 17 : 0, pressed ? 1 : 0, options ? w - 14 : w, h,
              options ? 14 : 17, active ? white : purple, FW_BOLD);
    }
    BitBlt(target, 0, 0, width, height, local.dc(), 0, 0, SRCCOPY);
}

void Panel::refresh() {
    if (!window_ || layout_ || !background_.width()) return;
    background();
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void Panel::setShape() {
    const int w = background_.width(), h = background_.height();
    const int top = px(cardTop());
    const int bottom = view_ == View::Chat ? top + px(bubbleCard) : h;
    const int corner = view_ == View::Chat ? px(46) : px(40);
    const auto region = CreateRoundRectRgn(0, top, w + 1, bottom + 1, corner, corner);
    if (view_ == View::Chat) {
        const int rim = below_ ? top + px(3) : bottom - px(3);
        const POINT points[]{{tailX_ - px(17), rim}, {tailX_, below_ ? 0 : h},
                             {tailX_ + px(17), rim}};
        const auto arrow = CreatePolygonRgn(points, 3, WINDING);
        CombineRgn(region, region, arrow, RGN_OR);
        DeleteObject(arrow);
    }
    if (!SetWindowRgn(window_, region, TRUE)) DeleteObject(region);
}

// Opening chat releases a clinging pet. Move the bubble with it, reusing the
// painted card and controls until the tail needs to switch sides or shift.
void Panel::follow(Monitor screen, Point pet, int size) {
    if (!window_ || layout_ || view_ != View::Chat) return;
    const auto location = placeBubble(screen.work, pet, size, background_.width(),
                                      background_.height(), px(bubbleMargin));
    if (location.below != below_ || location.tailX != tailX_) {
        position(screen, pet, size);
        return;
    }
    SetWindowPos(window_, nullptr, location.origin.x, location.origin.y, 0, 0,
                 SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
}

void Panel::position(Monitor screen, Point pet, int size) {
    if (!window_ || layout_) return;
    layout_ = true;
    const bool chat = view_ == View::Chat;
    const int width = chat ? bubbleWidth : 416;
    const int height = chat ? bubbleHeight : view_ == View::Adoption ? 523 : view_ == View::Rename ? 390 : helpFooter + 127;
    const auto area = screen.work;
    const int fit = std::min((area.width() - 12) * 96 / width, (area.height() - 12) * 96 / height);
    scale_.dpi = std::min(screen.scale.dpi, static_cast<unsigned>(std::max(48, fit)));
    const int w = px(width), h = px(height);
    Point pos = area.fit(area.left + (area.width() - w) / 2, area.top + (area.height() - h) / 2, w, h);
    below_ = false;
    if (chat) {
        const auto location = placeBubble(area, pet, size, w, h, px(bubbleMargin));
        pos = location.origin;
        below_ = location.below;
        tailX_ = location.tailX;
    }
    background_.resize(w, h);
    SetWindowPos(window_, nullptr, pos.x, pos.y, w, h, SWP_NOACTIVATE | SWP_NOZORDER);
    setShape();
    const auto place = [this](int code, int x, int y, int itemWidth, int itemHeight) {
        SetWindowPos(GetDlgItem(window_, code), nullptr, px(x), px(y), px(itemWidth), px(itemHeight),
                     SWP_NOACTIVATE | SWP_NOZORDER);
    };
    if (chat) {
        place(id(Command::Dismiss), 294, cardTop() + 16, 65, 34);
        for (int i = 0; i < 3; ++i)
            place(id(Command::Greet) + i, 16 + 115 * i, cardTop() + 171, 110, 44);
    } else {
        place(id(Command::Dismiss), 366, 10, 36, 36);
        if (edit_) {
            HFONT previous = editFont_;
            editFont_ = font(px(17), FW_NORMAL);
            SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), FALSE);
            if (previous) DeleteObject(previous);
            place(editId, 46, fieldTop() + 10, 324, 26);
            const bool adopt = view_ == View::Adoption;
            place(id(adopt ? Command::Adopt : Command::Save), 30, adopt ? 441 : 302, 356, 54);
        } else {
            place(id(Command::Close), 30, helpFooter + 52, 356, 51);
        }
    }
    layout_ = false;
    refresh();
}

void Panel::addButton(Command command, const wchar_t* text) {
    auto control = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                   0, 0, 0, 0, window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id(command))),
                                   GetModuleHandleW(nullptr), nullptr);
    require(control && SetWindowSubclass(control, childProcedure, 1, reinterpret_cast<DWORD_PTR>(this)),
            "button creation");
}

void Panel::open(HWND owner, View view, const std::wstring& name, Monitor screen, Point pet, int size,
                 std::wstring status) {
    close();
    owner_ = owner;
    view_ = view;
    name_ = name;
    status_ = std::move(status);
    text_ = assets_.welcome;
    bubble_ = assets_.welcomeBubble;
    choice_ = -1;
    error_ = false;
    layout_ = true;
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW info{};
    info.cbSize = sizeof(info);
    info.hInstance = instance;
    info.lpszClassName = panelClass;
    info.style = CS_DROPSHADOW;
    info.lpfnWndProc = procedure;
    info.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    require(RegisterClassExW(&info) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS, "panel class");
    const std::wstring title = view == View::Adoption ? L"领养" + assets_.displayName : view == View::Rename ? L"修改昵称" :
                       view == View::Help ? L"手势帮助" : L"本地互动";
    const DWORD style = WS_EX_CONTROLPARENT | WS_EX_TOPMOST |
                        (view == View::Adoption ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW);
    window_ = CreateWindowExW(style, panelClass, title.c_str(), WS_POPUP | WS_SYSMENU | WS_CLIPCHILDREN,
                              screen.work.left, screen.work.top, 1, 1, owner_, nullptr, instance, this);
    require(window_ != nullptr, "panel creation");
    if (assets_.icon) SendMessageW(window_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(assets_.icon));
    if (view == View::Adoption || view == View::Rename) {
        edit_ = CreateWindowExW(0, L"EDIT", view == View::Rename ? name.c_str() : L"",
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                0, 0, 0, 0, window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(editId)), instance, nullptr);
        require(edit_ && SetWindowSubclass(edit_, childProcedure, 1, reinterpret_cast<DWORD_PTR>(this)),
                "nickname edit");
        SendMessageW(edit_, EM_SETLIMITTEXT, 128, 0);
        SendMessageW(edit_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(assets_.defaultName.c_str()));
        if (view == View::Adoption) addButton(Command::Adopt, title.c_str());
        else addButton(Command::Save, L"保存昵称");
    } else if (view == View::Chat) {
        for (int i = 0; i < 3; ++i)
            addButton(static_cast<Command>(id(Command::Greet) + i), choices[i]);
    } else {
        addButton(Command::Close, L"知道啦");
    }
    addButton(Command::Dismiss, L"关闭");
    layout_ = false;
    position(screen, pet, size);
    activate();
}

void Panel::activate() {
    if (!window_ || testing_) return;
    ShowWindow(window_, SW_SHOWNORMAL);
    SetForegroundWindow(window_);
    SetFocus(edit_ ? edit_ : GetNextDlgTabItem(window_, nullptr, FALSE));
    if (edit_) SendMessageW(edit_, EM_SETSEL, 0, -1);
}

void Panel::close() {
    layout_ = true;
    if (window_) DestroyWindow(window_);
    if (editFont_) DeleteObject(editFont_);
    editFont_ = nullptr;
    window_ = edit_ = reading_ = hot_ = nullptr;
    composing_ = false;
    view_ = View::Hidden;
    layout_ = false;
}

std::wstring Panel::nickname() const {
    wchar_t name[130]{};
    if (edit_) GetWindowTextW(edit_, name, 130);
    return name;
}

void Panel::invalid() {
    error_ = true;
    refresh();
    if (!testing_) SetFocus(edit_);
}

void Panel::reply(int category, Speech speech, std::wstring status) {
    status_ = std::move(status);
    choice_ = category;
    text_ = std::move(speech.text);
    if (bubble_ != speech.bubble) {
        bubble_ = speech.bubble;
        setShape();
    }
    refresh();
}

void Panel::updateStatus(std::wstring status) {
    if (view_ != View::Chat || status == status_) return;
    status_ = std::move(status);
    refresh();
}

bool Panel::translate(const MSG& message) {
    if (!window_ || (message.hwnd != window_ && !IsChild(window_, message.hwnd)) ||
        message.message != WM_KEYDOWN || composing_) return false;
    if (message.wParam == VK_ESCAPE) {
        SendMessageW(window_, WM_CLOSE, 0, 0);
        return true;
    }
    if (message.wParam == VK_TAB) {
        HWND next = GetNextDlgTabItem(window_, message.hwnd, GetKeyState(VK_SHIFT) < 0);
        if (next && !testing_) SetFocus(next);
        return true;
    }
    if (message.wParam != VK_RETURN) return false;
    if (message.hwnd == edit_) {
        const auto action = view_ == View::Adoption ? Command::Adopt : Command::Save;
        SendMessageW(owner_, WM_COMMAND, id(action), 0);
    } else if (IsChild(window_, message.hwnd)) {
        SendMessageW(message.hwnd, BM_CLICK, 0, 0);
    }
    return true;
}

LRESULT CALLBACK Panel::childProcedure(HWND child, UINT message, WPARAM wp, LPARAM lp,
                                       UINT_PTR, DWORD_PTR ref) {
    auto& panel = *reinterpret_cast<Panel*>(ref);
    if (message == WM_IME_STARTCOMPOSITION) panel.composing_ = true;
    if (message == WM_IME_ENDCOMPOSITION) panel.composing_ = false;
    if (child != panel.edit_ && message == WM_MOUSEMOVE && panel.hot_ != child) {
        panel.hot_ = child;
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, child, 0};
        TrackMouseEvent(&track);
        InvalidateRect(child, nullptr, FALSE);
    }
    if (message == WM_MOUSELEAVE) {
        if (panel.hot_ == child) panel.hot_ = nullptr;
        InvalidateRect(child, nullptr, FALSE);
    }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(child, childProcedure, 1);
    return DefSubclassProc(child, message, wp, lp);
}

LRESULT CALLBACK Panel::procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto* panel = reinterpret_cast<Panel*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        panel = static_cast<Panel*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(panel));
    }
    if (!panel) return DefWindowProcW(window, message, wp, lp);
    try {
        return panel->handle(window, message, wp, lp);
    } catch (...) {
        panel->failed_ = true;
        if (!panel->testing_) PostQuitMessage(1);
        return 0;
    }
}

LRESULT Panel::handle(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_COMMAND:
        if (reinterpret_cast<HWND>(lp) == edit_ && edit_) {
            if (HIWORD(wp) == EN_CHANGE) error_ = false;
            if (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS)
                refresh();
        } else if (reinterpret_cast<HWND>(lp) != reading_ && HIWORD(wp) == BN_CLICKED) {
            SendMessageW(owner_, WM_COMMAND, LOWORD(wp), 0);
        }
        return 0;
    case WM_CLOSE:
        SendMessageW(owner_, WM_COMMAND, id(Command::Dismiss), 0);
        return 0;
    case WM_LBUTTONDOWN:
        if (edit_ && GET_Y_LPARAM(lp) >= px(fieldTop()) && GET_Y_LPARAM(lp) <= px(fieldTop() + 45)) {
            if (!testing_) SetFocus(edit_);
        } else if (view_ != View::Chat && !testing_) {
            SendMessageW(window, WM_NCLBUTTONDOWN, HTCAPTION, lp);
        }
        return 0;
    case WM_DPICHANGED:
        if (!testing_ && !layout_) {
            const auto& suggested = *reinterpret_cast<RECT*>(lp);
            const Point point{static_cast<int>(suggested.left), static_cast<int>(suggested.top)};
            if (view_ != View::Chat) {
                const auto monitor = screenNear(point);
                if (!monitor) return 0;
                position(*monitor, {}, 0);
                const auto origin = monitor->work.fit(point.x, point.y, background_.width(), background_.height());
                SetWindowPos(window, nullptr, origin.x, origin.y, 0, 0,
                             SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE);
            }
        }
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        auto dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, ink);
        SetBkColor(dc, white);
        return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
    }
    case WM_ERASEBKGND:
        return TRUE;
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (!layout_) button(item.hwndItem, item.hDC, item.itemState);
        return TRUE;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        auto dc = BeginPaint(window, &paint);
        BitBlt(dc, 0, 0, background_.width(), background_.height(), background_.dc(), 0, 0, SRCCOPY);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_PRINTCLIENT: {
        // Paint directly from the persistent card and the real child controls.
        // This also works with a hidden HWND in a noninteractive test session.
        auto dc = reinterpret_cast<HDC>(wp);
        BitBlt(dc, 0, 0, background_.width(), background_.height(), background_.dc(), 0, 0, SRCCOPY);
        if (lp & PRF_CHILDREN) {
            for (auto child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
                RECT rect{};
                GetWindowRect(child, &rect);
                MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&rect), 2);
                Surface image(rect.right - rect.left, rect.bottom - rect.top);
                if (child == edit_ || child == reading_) {
                    SendMessageW(child, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(image.dc()), PRF_CLIENT);
                } else {
                    button(child, image.dc(), 0);
                }
                BitBlt(dc, rect.left, rect.top, image.width(), image.height(), image.dc(), 0, 0, SRCCOPY);
            }
        }
        return TRUE;
    }
    default:
        return DefWindowProcW(window, message, wp, lp);
    }
}

} // namespace pv
