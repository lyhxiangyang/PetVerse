#include "app.hpp"
#include "panel_art.hpp"

namespace pv {
namespace {
using namespace art;

void pearl(g::Graphics& c, float x, float y, float r) {
    const auto saved = c.Save();
    c.TranslateTransform(x, y);
    c.ScaleTransform(r / 32, r / 32);
    dot(c, 0, 0, 32, 32, 0x57cce9, 170);
    dot(c, 0, -1, 30, 30, 0xb6f6ff);
    dot(c, 0, -4, 29, 26, 0xebfaff, 208);
    dot(c, 4, 3, 23, 23, 0xe6ceff, 110);
    g::Pen edge(color(0x287aaf), 1.7f);
    c.DrawEllipse(&edge, -32, -32, 64, 64);
    Path shine(-24, 0);
    shine.bend(-24, -11, -16, -22, -4, -24);
    stroke(c, shine, 0xffffff, 5);
    dot(c, 5, -23, 2.5f, 2.5f, 0xffffff);
    Path glow(-11, 25);
    glow.bend(3, 31, 24, 23, 26, 7);
    stroke(c, glow, 0xf7a4bd, 4);
    glint(c, 15, 16, 6, 0xffffff);
    c.Restore(saved);
}

void illustration(g::Graphics& c, float width, const PvBubbleState& state) {
    c.Clear(color(0xeffbff));
    Path card(0, 0);
    card.rounded(1, 1, width - 2, 202, 23);
    wash(c, card, 0xbdeeff, 0xfffbf3, 0, 124);
    const auto saved = c.Save();
    c.SetClip(&card.shape);
    const float mid = width / 2;
    for (const bool right : {false, true}) {
        const auto edge = c.Save();
        if (right) {
            c.TranslateTransform(width, 0);
            c.ScaleTransform(-1, 1);
        }
        dot(c, 5, 71, 35, 35, 0xffffff, 153);
        dot(c, 43, 90, 42, 32, 0xffffff, 153);
        glint(c, 26, 26, 6, 0xffffff);
        glint(c, 48, 46, 4, 0x4382b7);
        c.Restore(edge);
    }
    moon(c, mid - 63, 27, 11);
    star(c, mid + 61, 29, 9, 0xb97222, 0xfff5ae);
    dot(c, mid, 82, 33, 3, 0x5375ad, 35);
    if (state.phase == PV_BUBBLE_POPPING) {
        for (int i = 0; i < 8; ++i) {
            const auto save = c.Save();
            c.TranslateTransform(mid, 46);
            c.RotateTransform(static_cast<float>(i) * 45);
            line(c, i % 2 ? 0x3f8fc3 : 0xde8430, 3, {{0, 17}, {0, 25}});
            dot(c, 3, 31, 2, 2, 0x64b7d8);
            c.Restore(save);
        }
        glint(c, mid, 46, 11, 0xf19b2a);
    } else {
        const bool idle = !state.size_permille;
        const bool lifted = state.phase == PV_BUBBLE_LIFTING;
        const float r = idle ? 19.f : 7.f + 26.f * static_cast<float>(state.size_permille) / 1000.f;
        if (idle || state.phase == PV_BUBBLE_BLOWING) {
            line(c, 0x8c592e, 7, {{mid - 58, 80}, {mid - 23, 57}});
            line(c, 0xffc859, 4, {{mid - 58, 80}, {mid - 23, 57}});
            dot(c, mid - 19, 55, 12, 12, 0x9f6231);
            dot(c, mid - 19, 55, 10.5f, 10.5f, 0xffde7a);
            dot(c, mid - 19, 55, 7, 7, 0xc2eaff);
        }
        pearl(c, mid, lifted ? 40.f : 48.f, r);
        if (idle || lifted) {
            pearl(c, mid + 40, 57, 9);
            pearl(c, mid + 26, 24, 6);
        }
        if (state.phase == PV_BUBBLE_WAIT_WIND || lifted) {
            Path breeze(mid - 79, 64);
            breeze.bend(mid - 64, 69, mid - 37, 51, mid - 47, 43);
            breeze.bend(mid - 53, 38, mid - 59, 43, mid - 56, 49);
            stroke(c, breeze, 0x4885ae, 2);
            line(c, 0x4885ae, 2, {{mid - 64, 72}, {mid - 40, 66}});
        }
    }
    c.Restore(saved);
    stroke(c, card, 0x5375ad, 2);
}
} // namespace

void BlowPanel::paint() {
    art::vectors(backdrop_, scale_, false, [&](g::Graphics& c) {
        illustration(c, static_cast<float>(layout_.width), state_);
    });
}

void BlowPanel::control(HWND child, HDC dc) {
    RECT rect{};
    GetWindowRect(child, &rect);
    MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&rect), 2);
    const int w = rect.right - rect.left, h = rect.bottom - rect.top;
    if (w < 1 || h < 1) return;
    Surface local(w, h);
    BitBlt(local.dc(), 0, 0, w, h, backdrop_.dc(), rect.left, rect.top, SRCCOPY);
    const int width = static_cast<int>(std::lround(scale_.points(w)));
    const auto label = [&](const wchar_t* text, int y, int height, int size, COLORREF ink, int weight) {
        const bool fit = drawLabel(local.dc(), scale_, text, 2, y, width - 4, height, size, ink,
                                   weight, DT_CENTER, 11);
        if (app_->testing_) require(fit, "bubble label overflow");
    };
    wchar_t name[64]{};
    GetWindowTextW(child, name, static_cast<int>(std::size(name)));
    const bool enabled = IsWindowEnabled(child) != FALSE;
    const bool focusedKey = child == focus_;
    if (contrast_) {
        RECT area{0, 0, w, h};
        FillRect(local.dc(), &area, GetSysColorBrush(COLOR_WINDOW));
        if (child != status_) {
            FrameRect(local.dc(), &area, GetSysColorBrush(COLOR_WINDOWTEXT));
            if (focusedKey) {
                InflateRect(&area, -px(3), -px(3));
                DrawFocusRect(local.dc(), &area);
            }
        }
    }
    if (child == status_) {
        const auto ink = contrast_ ? GetSysColor(COLOR_WINDOWTEXT) : art::rgb(0x203559);
        const auto detail = contrast_ ? ink : art::rgb(0x435882);
        label(name, 0, 27, 17, ink, FW_BOLD);
        const auto tip = state_.phase == PV_BUBBLE_WAIT_WIND ? L"用触摸板？直接点送风" :
                         state_.phase == PV_BUBBLE_BLOWING ? L"轻点吹小泡，长按吹大泡" :
                         precise() ? L"等伙伴玩好，再吹一颗" : L"回车吹中泡  ·  Esc 关闭";
        label(tip, 27, 23, 13, detail, FW_NORMAL);
    } else {
        const bool pressed = press_.active() && button(press_.key) == child && inside_;
        const bool primary = child == wind_ || (child == blow_ && !IsWindowEnabled(wind_));
        COLORREF ink = GetSysColor(enabled ? COLOR_WINDOWTEXT : COLOR_GRAYTEXT);
        if (!contrast_) {
            ink = art::rgb(!enabled ? 0x617083 : primary ? 0xffffff : 0x243d64);
            art::vectors(local, scale_, true, [&](g::Graphics& c) {
                const auto fw = static_cast<float>(width);
                art::Path keyShape(0, 0);
                keyShape.rounded(4, 4, fw - 8, 36, 14);
                const auto base = !enabled ? 0xe1e9f0 : primary ?
                    (pressed ? 0x124764 : hot_ == child ? 0x2464a4 : 0x205b8b) :
                    (pressed ? 0xbed7f1 : hot_ == child ? 0xd9f3ff : 0xffffff);
                art::fill(c, keyShape, base);
                art::stroke(c, keyShape, enabled ? 0x38628c : 0xbac9d9, 1.2f);
                if (focusedKey) {
                    art::Path outline(0, 0);
                    outline.rounded(1, 1, fw - 2, 42, 17);
                    art::stroke(c, outline, 0x553177, 2);
                }
            });
        }
        label(name, pressed ? 1 : 0, 44, 16, ink, FW_BOLD);
    }
    BitBlt(dc, 0, 0, w, h, local.dc(), 0, 0, SRCCOPY);
}

void BlowPanel::print(HDC dc, bool children) {
    BitBlt(dc, 0, 0, backdrop_.width(), backdrop_.height(), backdrop_.dc(), 0, 0, SRCCOPY);
    if (!children) return;
    for (const auto child : {status_, blow_, wind_, close_}) {
        RECT rect{};
        GetWindowRect(child, &rect);
        MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&rect), 2);
        const auto saved = SaveDC(dc);
        SetViewportOrgEx(dc, rect.left, rect.top, nullptr);
        control(child, dc);
        RestoreDC(dc, saved);
    }
}
} // namespace pv
