#include "drum.hpp"
#include "panel_art.hpp"

namespace pv {
namespace {
using namespace art;

struct Paints {
    Tint paper, sky, cloud, edge, ink, rim, deep, focus;
};
Paints paints(DrumTheme theme) {
    switch (theme) {
    case DrumTheme::Moon: return {0xfffaff, 0xd2c7ff, 0xece6ff, 0x977cd5, 0x352457, 0x9979e6, 0x6647ab, 0x392684};
    case DrumTheme::Rain: return {0xf8fffd, 0xb9ecec, 0xd6f6f3, 0x50a9ac, 0x113f4a, 0x45b8b9, 0x13747d, 0x064c6b};
    default: return {0xfffcf5, 0xf4e3cc, 0xfff3e0, 0xbc8b63, 0x452c22, 0xce8653, 0x985536, 0x55301b};
    }
}

void oval(g::Graphics& c, Tint ink, float width, float x, float y, float rx, float ry) {
    g::Pen pen(color(ink), width);
    c.DrawEllipse(&pen, x - rx, y - ry, rx * 2, ry * 2);
}

void paw(g::Graphics& c, Tint pad, Tint outline) {
    Path palm(-19, 14);
    palm.bend(-19, 8, -10, 5, -8, 0);
    palm.bend(-4, -7, 4, -7, 8, 0);
    palm.bend(10, 5, 19, 8, 19, 14);
    palm.bend(19, 28, 7, 21, 0, 21);
    palm.bend(-7, 21, -19, 28, -19, 14);
    palm.close();
    fill(c, palm, pad);
    stroke(c, palm, outline, 2);
    for (const float sign : {-1.f, 1.f}) {
        for (const auto& pos : {g::PointF{9, -17}, g::PointF{23, -6}}) {
            const auto saved = c.Save();
            c.TranslateTransform(pos.X * sign, pos.Y);
            c.RotateTransform((pos.X == 9 ? 12.f : 27.f) * sign);
            dot(c, 0, 0, 6.1f, 8, pad);
            oval(c, outline, 1.8f, 0, 0, 6.1f, 8);
            dot(c, -1.5f, -3, 2, 1.6f, 0xffffff, 192);
            c.Restore(saved);
        }
    }
    line(c, 0xffffff, 2.8f, {{-13, 14}, {-10, 11}}, 200);
}

void boot(g::Graphics& c) {
    Path body(-18, -22);
    body.to(8, -22); body.to(8, 1);
    body.bend(21, 1, 29, 9, 25, 18);
    body.bend(20, 24, -10, 22, -17, 21);
    body.bend(-20, 10, -15, -4, -18, -22);
    body.close();
    wash(c, body, 0xffdf63, 0xf6a524, -23, 47);
    stroke(c, body, 0x974914, 2.2f);
    Path cuff(0, 0);
    cuff.rounded(-21, -26, 32, 9, 4);
    fill(c, cuff, 0xffec87);
    stroke(c, cuff, 0x974914, 2);
    Path sole(0, 0);
    sole.rounded(-19, 16, 46, 7, 3);
    fill(c, sole, 0xb6612d);
    stroke(c, sole, 0x75331b, 1.7f);
    line(c, 0xffface, 3, {{-12, -12}, {-12, 0}});
    line(c, 0xffface, 3, {{13, 6}, {18, 8}});
    glint(c, -1, -6, 5, 0xfffef7);
}

void mark(g::Graphics& c, DrumTheme theme, float x, float y, float zoom, bool reply) {
    const auto saved = c.Save();
    c.TranslateTransform(x, y);
    c.ScaleTransform(zoom, zoom);
    c.RotateTransform(-10);
    if (theme == DrumTheme::Moon) paw(c, reply ? 0xffcf59 : 0xf7a1c5, reply ? 0x98491e : 0x753779);
    else if (theme == DrumTheme::Rain) boot(c);
    else star(c, 0, 0, 25, 0x8b5517, 0xffe280);
    c.Restore(saved);
}

void sky(g::Graphics& c, DrumTheme theme, const Paints& p) {
    c.Clear(color(p.paper));
    Path card(0, 0);
    card.rounded(1, 1, drumWidth - 2, drumHeight - 2, 25);
    wash(c, card, p.paper, p.sky, 0, drumHeight);
    const auto saved = c.Save();
    c.SetClip(&card.shape);
    for (const auto& pos : {g::PointF{6, 213}, {34, 230}, {56, 252}, {253, 247}, {284, 224}, {304, 201}}) {
        dot(c, pos.X, pos.Y, 39, 34, p.paper, 164);
        dot(c, pos.X, pos.Y + 19, 40, 32, p.cloud);
    }
    if (theme == DrumTheme::Moon) {
        moon(c, 37, 29, 13);
        star(c, 50, 20, 5, 0xcd7627, 0xffed99);
        star(c, 44, 148, 10, 0xd28726, 0xffef9f);
        star(c, 246, 190, 8, 0xd28726, 0xffef9f);
        for (const auto& pos : {g::PointF{25, 108}, {52, 188}, {66, 128}, {238, 141}, {271, 112}, {269, 172}})
            glint(c, pos.X, pos.Y, 5, p.deep);
        for (const auto& pos : {g::PointF{50, 120}, {30, 173}, {252, 159}, {264, 141}, {72, 221}})
            dot(c, pos.X, pos.Y, 2.4f, 2.4f, 0xffffff);
    } else if (theme == DrumTheme::Rain) {
        dot(c, 44, 21, 9, 9, 0xffbf42);
        dot(c, 31, 26, 10, 10, 0x64b9cd);
        dot(c, 41, 29, 10, 7, 0x64b9cd);
        dot(c, 22, 30, 7, 6, 0x64b9cd);
        for (const auto& pos : {g::PointF{25, 39}, {38, 39}, {31, 110}, {50, 137}, {59, 172},
                              {26, 160}, {252, 113}, {276, 134}, {240, 160}, {267, 179}})
            line(c, 0x3496b2, 2.8f, {{pos.X, pos.Y}, {pos.X - 3, pos.Y + 6}}, 173);
        for (const auto& pos : {g::PointF{47, 207}, {242, 223}, {263, 202}}) {
            oval(c, 0xffffff, 2, pos.X, pos.Y, 16, 4);
            dot(c, pos.X, pos.Y - 3, 3, 4, p.rim);
        }
    } else star(c, 34, 27, 11, p.deep, 0xffdb7d);
    c.Restore(saved);
    stroke(c, card, p.edge, 2);
    for (const float x : {100.f, 200.f}) glint(c, x, 28, 4, p.rim);
}

void drumHead(g::Graphics& c, DrumTheme theme, const Paints& p, Key key, bool reply) {
    dot(c, 78, 123, 58, 15, p.deep, 49);
    if (key.focus) oval(c, p.focus, 2.5f, 78, 71, 74, 68);
    const auto saved = c.Save();
    c.TranslateTransform(78, key.pressed ? 65.f : 60.f);
    dot(c, 0, 17, 65, 52, p.deep);
    dot(c, 0, 12, 64, 53, p.rim);
    for (int i = -3; i <= 3; ++i) {
        const float x = static_cast<float>(i) * 17;
        const float high = 46 - x * x / 149;
        line(c, 0xffdd8c, 2.2f, {{x - 9, high + x * .15f}, {x, high + 15},
                                  {x + 9, high - x * .15f}});
        dot(c, x, high + 15, 2, 2, 0xffedb1);
    }
    dot(c, 0, 0, 65, 51, p.deep);
    dot(c, 0, -1, 63, 49, key.hover || reply ? 0xffd475 : p.rim);
    oval(c, 0xffffff, 1.4f, 0, -1, 59, 46);
    dot(c, 0, -1, 54, 42, reply ? 0xfff1c0 : 0xfffcf4);
    oval(c, p.deep, 1.6f, 0, -1, 54, 42);
    oval(c, 0xf4d1a2, 1, 0, -1, 49, 38);
    mark(c, theme, 0, -1, 1, reply);
    if (reply || key.hover) {
        glint(c, -36, 9, 5, 0xe09522);
        glint(c, 31, -19, 5, 0xe09522);
    }
    c.Restore(saved);
}
} // namespace

void Drum::paint() {
    const auto p = paints(theme_);
    art::vectors(background_, scale_, false, [&](g::Graphics& c) { sky(c, theme_, p); });
    require(drawLabel(background_.dc(), scale_, L"学节奏", 106, 10, 88, 34, 21,
                      art::rgb(p.ink), FW_BOLD, DT_CENTER, 16), "drum title");
}

void Drum::control(HWND child, HDC target, UINT flags) {
    RECT rect{};
    GetWindowRect(child, &rect);
    MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&rect), 2);
    const int w = rect.right - rect.left, h = rect.bottom - rect.top;
    if (w < 1 || h < 1) return;
    Surface local(w, h);
    BitBlt(local.dc(), 0, 0, w, h, background_.dc(), rect.left, rect.top, SRCCOPY);
    const auto p = paints(theme_);
    const bool reply = state_.phase == PV_ECHO_REPLAYING || state_.phase == PV_ECHO_READY;
    const bool pressed = (flags & ODS_SELECTED) != 0 || (child == pad_ && pressed_);
    const bool focused = (flags & ODS_FOCUS) != 0 || child == focus_;
    const bool hovered = child == hot_;
    art::vectors(local, scale_, true, [&](g::Graphics& c) {
        if (child == pad_) {
            drumHead(c, theme_, p, {true, pressed, hovered, focused}, reply);
        } else if (child == close_) {
            const float y = pressed ? 19.f : 17.f;
            if (focused) oval(c, p.focus, 2, 17, 17, 15, 15);
            dot(c, 17, y, 12, 12, hovered || pressed ? p.sky : p.cloud);
            line(c, p.ink, 2, {{13, y - 4}, {21, y + 4}});
            line(c, p.ink, 2, {{21, y - 4}, {13, y + 4}});
        } else {
            line(c, p.edge, 1.5f, {{87, 40}, {189, 40}});
            for (unsigned i = 0; i < 3; ++i) {
                const float x = 86.f + static_cast<float>(i) * 52;
                const bool sealed = i < state_.replay_count;
                const bool filled = !reply && i < state_.input_count;
                dot(c, x, 40, 15, 15, sealed ? 0xf1ab39 : filled ? p.deep : p.edge);
                dot(c, x, 40, 13.5f, 13.5f, sealed ? 0xfff6ce : filled ? p.deep : p.paper);
                if (sealed) mark(c, theme_, x, 40, .36f, true);
            }
        }
    });
    if (child == status_) {
        const auto lineText = state_.phase == PV_ECHO_LISTENING ? L"点鼓面或按空格，敲三下" :
                              state_.phase == PV_ECHO_READY ? L"再敲三下试试" : L"轮到我啦";
        require(drawLabel(local.dc(), scale_, lineText, 0, 0, 276, 22, 15, art::rgb(p.ink),
                          FW_SEMIBOLD, DT_CENTER, 12), "drum instruction");
        for (unsigned i = state_.replay_count; i < 3; ++i) {
            const auto ink = !reply && i < state_.input_count ? 0xffffffu : p.ink;
            drawLabel(local.dc(), scale_, std::to_wstring(i + 1), 72 + 52 * static_cast<int>(i),
                      26, 28, 28, 15, art::rgb(ink), FW_BOLD, DT_CENTER, 11);
        }
    }
    BitBlt(target, 0, 0, w, h, local.dc(), 0, 0, SRCCOPY);
}

void Drum::print(HDC dc, bool children) {
    BitBlt(dc, 0, 0, background_.width(), background_.height(), background_.dc(), 0, 0, SRCCOPY);
    if (!children) return;
    for (const auto child : {pad_, close_, status_}) {
        RECT rect{};
        GetWindowRect(child, &rect);
        MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&rect), 2);
        const auto saved = SaveDC(dc);
        SetViewportOrgEx(dc, rect.left, rect.top, nullptr);
        control(child, dc, 0);
        RestoreDC(dc, saved);
    }
}
} // namespace pv
