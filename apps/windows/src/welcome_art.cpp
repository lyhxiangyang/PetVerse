#include "welcome.hpp"
#include "panel_art.hpp"

namespace pv {
namespace {
using namespace art;
constexpr Tint paper = 0xfff9ef, ink = 0x352856, detail = 0x645469;
constexpr Tint plum = 0x6545ab, jade = 0x11695f;

void ring(g::Graphics& c, float w, float h, float corner) {
    Path outline(0, 0);
    outline.rounded(2, 2, w - 4, h - 4, corner);
    stroke(c, outline, 0xffffff, 3.5f);
    stroke(c, outline, 0x2a2455, 1.8f);
}

void weather(g::Graphics& c, bool rain, float w, float floor, bool compactLayout) {
    const float x = compactLayout ? 25.f : 34.f, y = compactLayout ? 33.f : 40.f;
    if (rain) {
        const auto saved = c.Save();
        c.TranslateTransform(x, y);
        if (compactLayout) c.ScaleTransform(.72f, .72f);
        dot(c, -7, 0, 10, 8, 0xffffff);
        dot(c, 1, -5, 11, 11, 0xffffff);
        dot(c, 10, 0, 9, 8, 0xffffff);
        line(c, 0x54b4b6, 2.4f, {{-8, 14}, {-11, 19}});
        line(c, 0x54b4b6, 2.4f, {{4, 14}, {1, 19}});
        c.Restore(saved);
        glint(c, w - x, floor * .54f, 6, 0xeab141);
        glint(c, x + 3, floor * .66f, 4, 0x5aafac);
        dot(c, w * .5f, floor, w * .32f, 7, 0x5cbaba, 47);
        g::Pen water(color(0xffffff, 205), 1.4f);
        c.DrawEllipse(&water, w * .23f, floor - 5, w * .54f, 10.f);
        line(c, 0x72c6c3, 1.8f, {{w * .75f, floor - 7}, {w * .79f, floor - 12}});
        dot(c, w * .82f, floor - 6, 2, 2, 0x83d0cc);
    } else {
        moon(c, x, y, compactLayout ? 10.f : 14.f);
        star(c, x + 14, y - 7, compactLayout ? 4.f : 6.f, 0xe9ac44, 0xffedaa);
        glint(c, w - x, floor * .43f, 7, 0xfffcf2);
        glint(c, x - 3, floor * .52f, 5, 0xffffff);
        dot(c, w - x - 11, floor * .32f, 2, 2, 0xfff6aa);
        dot(c, w * .5f, floor, w * .32f, 7, 0x8055bb, 41);
    }
}

void card(g::Graphics& c, g::Bitmap& portrait, bool rain, bool compactLayout, float w, float h, Key key) {
    const auto shade = rain ? jade : plum;
    Path frame(0, 0);
    frame.rounded(6, 6, w - 12, h - 12, compactLayout ? 17.f : 22.f);
    const auto saved = c.Save();
    c.TranslateTransform(0, key.pressed ? 1.5f : 3.f);
    fill(c, frame, shade, key.active ? 70 : 36);
    c.Restore(saved);
    if (key.pressed) c.TranslateTransform(0, 1);
    wash(c, frame, rain ? 0xc9ede9 : 0xdcd7ff, rain ? 0xecfaf0 : 0xf3edff, 4, h - 6);
    if (key.hover) fill(c, frame, 0xffffff, 40);
    const float floor = compactLayout ? 117.f : 157.f;
    weather(c, rain, w, floor, compactLayout);
    const float size = (compactLayout ? 108.f : 144.f) + (rain ? 6.f : 0.f);
    drawPortrait(c, portrait, (w - size) / 2, floor - size + 3, size);
    stroke(c, frame, key.active || key.hover ? shade : rain ? 0xa6d5c9 : 0xcabcea,
           key.active ? 3.2f : key.hover ? 2.f : 1.3f);
    if (key.active) {
        const float cx = w - (compactLayout ? 22.f : 27.f), cy = compactLayout ? 23.f : 28.f;
        dot(c, cx, cy, 13, 13, 0xffffff);
        dot(c, cx, cy, 11.4f, 11.4f, shade);
        line(c, 0xffffff, 2.6f, {{cx - 5, cy}, {cx - 1.5f, cy + 3.5f}, {cx + 5, cy - 4}});
    }
    if (key.focus) ring(c, w, h, compactLayout ? 20.f : 25.f);
}
} // namespace

Area Welcome::rect(int code) const {
    const int w = width();
    switch (code) {
    case Star: return compact_ ? Area{10, 57, 157, 245} : Area{22, 70, 246, 305};
    case Rain: return compact_ ? Area{161, 57, 308, 245} : Area{254, 70, 478, 305};
    case NameLabel: return compact_ ? Area{12, 251, 104, 291} : Area{27, 315, 143, 359};
    case Name: return compact_ ? Area{114, 258, 291, 284} : Area{157, 323, 456, 351};
    case Confirm: return compact_ ? Area{33, 334, 285, 391} : Area{85, 401, 415, 461};
    case Cancel: return {w - 49, 10, w - 13, 46};
    default: throw std::runtime_error("unknown welcome control");
    }
}

void Welcome::position() {
    layout_ = true;
    const auto area = screen_.work;
    const auto dpi = screen_.scale.dpi;
    compact_ = area.width() < screen_.scale.pixels(512) || area.height() < screen_.scale.pixels(492);
    const int fit = std::min((area.width() - 8) * 96 / width(), (area.height() - 8) * 96 / height());
    scale_.dpi = std::min(dpi, static_cast<unsigned>(std::max(1, fit)));
    const int w = px(width()), h = px(height());
    const auto origin = area.fit(area.left + (area.width() - w) / 2,
                                 area.top + (area.height() - h) / 2, w, h);
    background_.resize(w, h);
    constexpr UINT flags = SWP_NOACTIVATE | SWP_NOZORDER;
    SetWindowPos(window_, nullptr, origin.x, origin.y, w, h, flags);
    Path shape(0, 0);
    shape.rounded(1, 1, static_cast<float>(width() - 2), static_cast<float>(height() - 2), 27);
    auto region = shape.region(scale_, 0);
    if (!SetWindowRgn(window_, region, FALSE)) {
        DeleteObject(region);
        throw std::runtime_error("welcome window shape");
    }
    auto previous = font_;
    font_ = uiFont(px(compact_ ? 14 : 16), FW_NORMAL);
    SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
    if (previous) DeleteObject(previous);
    for (int code = Star; code <= Cancel; ++code) {
        const auto r = rect(code);
        SetWindowPos(child(code), nullptr, px(r.left), px(r.top),
                     px(r.right) - px(r.left), px(r.bottom) - px(r.top), flags);
    }
    layout_ = false;
    paint();
}

void Welcome::paint() {
    if (layout_ || !background_.width()) return;
    const int w = width(), h = height();
    const auto accent = choice_ == 1 ? jade : plum;
    vectors(background_, scale_, false, [&](g::Graphics& c) {
        c.Clear(color(paper));
        Path page(0, 0);
        page.rounded(1, 1, static_cast<float>(w - 2), static_cast<float>(h - 2), 27);
        stroke(c, page, 0xc9b7ac, 2.4f);
        // A tiny paw next to the wordmark. The two cards share the rest of the page.
        const float x = compact_ ? 27.f : 37.f;
        const float y = compact_ ? 22.f : 27.f;
        dot(c, x, y + 3, 5.6f, 4.3f, plum);
        for (int i = -1; i <= 1; ++i)
            dot(c, x + 5.8f * static_cast<float>(i), y - (i ? 3.f : 6.f), 2.1f, 2.7f, plum);
        const auto field = rect(Name);
        Path bezel(0, 0);
        bezel.rounded(static_cast<float>(field.left - 12), compact_ ? 251.f : 315.f,
                      static_cast<float>(field.width() + 24), compact_ ? 40.f : 44.f, 12);
        fill(c, bezel, 0xffffff);
        stroke(c, bezel, error_ ? 0xb13d48 : focused_ == edit_ ? accent : 0xbfb3c8,
               focused_ == edit_ || error_ ? 2.1f : 1.25f);
    });
    const auto dc = background_.dc();
    if (!compact_) drawLabel(dc, scale_, L"PetVerse", 51, 14, 82, 26, 15, rgb(plum), FW_BOLD, DT_LEFT, 13);
    drawLabel(dc, scale_, L"选一位桌面伙伴", 45, compact_ ? 12 : 28, w - 90, 36,
              compact_ ? 21 : 24, rgb(ink), FW_BOLD, DT_CENTER, 18);
    if (error_) drawLabel(dc, scale_, error_, 8, compact_ ? 291 : 359, w - 16, 21,
                          13, rgb(0xa21d44), FW_SEMIBOLD, DT_CENTER, 11);
    drawLabel(dc, scale_, L"领养后暂时不能更换伙伴", 8,
              (compact_ ? 300 : 367) + (error_ ? 10 : 0), w - 16, 24,
              compact_ ? 13 : 14, rgb(detail), FW_NORMAL, DT_CENTER, 12);
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void Welcome::button(HWND control, HDC dc, UINT state) {
    const int code = GetDlgCtrlID(control);
    const auto r = rect(code);
    const int w = r.width(), h = r.height();
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    Surface local(px(r.right) - px(r.left), px(r.bottom) - px(r.top));
    BitBlt(local.dc(), 0, 0, local.width(), local.height(), background_.dc(), px(r.left), px(r.top), SRCCOPY);
    const bool pressed = (state & ODS_SELECTED) != 0;
    const bool hover = hot_ == control;
    const bool focus = keyboard_ && focused_ == control;
    if (code == NameLabel) {
        drawLabel(local.dc(), scale_, L"昵称（选填）", 0, 0, w, h, compact_ ? 13 : 16,
                  rgb(ink), FW_SEMIBOLD, DT_CENTER, 12);
    } else if (code == Star || code == Rain) {
        const int index = code - Star;
        const auto& face = portraits_[static_cast<size_t>(index)];
        const auto& pack = bundledPacks[static_cast<size_t>(index)];
        vectors(local, scale_, true, [&](g::Graphics& c) {
            card(c, *face.portrait, index == 1, compact_, fw, fh, {choice_ == index, pressed, hover, focus});
        });
        drawLabel(local.dc(), scale_, face.displayName, 10, compact_ ? 121 : 162, w - 20, 29,
                  compact_ ? 17 : 19, rgb(index ? 0x174f4e : ink), FW_BOLD, DT_CENTER, 15);
        drawLabel(local.dc(), scale_, compact_ ? pack.shortText : pack.description,
                  10, compact_ ? 149 : 193, w - 20, 24, compact_ ? 13 : 14,
                  rgb(index ? 0x305a54 : detail), FW_NORMAL, DT_CENTER, 12);
    } else if (code == Confirm) {
        const bool enabled = IsWindowEnabled(control) != FALSE;
        const auto accent = choice_ == 1 ? jade : plum;
        vectors(local, scale_, true, [&](g::Graphics& c) {
            Path pill(0, 0);
            pill.rounded(6, 6, fw - 12, fh - 15, (fh - 15) / 2);
            if (enabled) {
                const auto raised = c.Save();
                c.TranslateTransform(0, 3);
                fill(c, pill, choice_ == 1 ? 0x0e4c43 : 0x493282);
                c.Restore(raised);
            }
            if (pressed) c.TranslateTransform(0, 2);
            fill(c, pill, enabled ? accent : 0xe4dfe1);
            if (enabled && hover) fill(c, pill, 0xffffff, 24);
            if (enabled) {
                glint(c, 35, fh / 2 - 2, 6, 0xffe6a3);
                glint(c, fw - 35, fh / 2 - 2, 6, 0xffe6a3);
            }
            if (focus) ring(c, fw, fh, (fh - 4) / 2);
        });
        wchar_t caption[64]{};
        GetWindowTextW(control, caption, static_cast<int>(std::size(caption)));
        drawLabel(local.dc(), scale_, caption, 40, pressed ? 0 : -2, w - 80, h, 18,
                  rgb(enabled ? 0xffffff : 0x716877), FW_BOLD, DT_CENTER, 15);
    } else {
        vectors(local, scale_, true, [&](g::Graphics& c) {
            if (hover || pressed) dot(c, 18, 18, 15, 15, 0xede5e0);
            line(c, detail, 2.1f, {{13, 13}, {23, 23}});
            line(c, detail, 2.1f, {{23, 13}, {13, 23}});
            if (focus) ring(c, fw, fh, 16);
        });
    }
    BitBlt(dc, 0, 0, local.width(), local.height(), local.dc(), 0, 0, SRCCOPY);
}

void Welcome::hint(HDC dc) {
    const auto field = rect(Name);
    RECT box{};
    GetClientRect(edit_, &box);
    FillRect(dc, &box, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    drawLabel(dc, scale_, cue(), 1, 0, field.width() - 2, field.height(), compact_ ? 13 : 15,
              rgb(0x776d7f), FW_NORMAL, DT_LEFT, 11);
}

// Render the exact control surfaces into the caller's memory DC. No screen
// readback, parent activation or desktop coordinates are needed.
void Welcome::print(HDC dc) {
    BitBlt(dc, 0, 0, background_.width(), background_.height(), background_.dc(), 0, 0, SRCCOPY);
    for (int code = Star; code <= Cancel; ++code) {
        const auto handle = child(code);
        const auto r = rect(code);
        Surface image(px(r.right) - px(r.left), px(r.bottom) - px(r.top));
        if (handle == edit_) {
            SendMessageW(edit_, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(image.dc()), PRF_CLIENT);
        } else {
            const auto state = SendMessageW(handle, BM_GETSTATE, 0, 0);
            button(handle, image.dc(), state & BST_PUSHED ? ODS_SELECTED : 0);
        }
        BitBlt(dc, px(r.left), px(r.top), image.width(), image.height(), image.dc(), 0, 0, SRCCOPY);
    }
}
} // namespace pv
