#include "panel_art.hpp"

namespace pv {
namespace art {

Form form(View view) {
    switch (view) {
    case View::Identity: return {430, 460, {371, 18}, {113, 391, 317, 443}, PV_BUBBLE_NIGHT};
    case View::Another:
    case View::Adoption: return {416, 523, {353, 65}, {62, 437, 354, 493}, PV_BUBBLE_NIGHT};
    case View::Rename: return {416, 280, {352, 35}, {108, 196, 336, 248}, PV_BUBBLE_NOTE};
    case View::Help: return {524, 426, {463, 34}, {311, 350, 475, 397}, PV_BUBBLE_MIST};
    default: throw std::runtime_error("unknown form");
    }
}

namespace {
void cover(Path& p, View view) {
    if (view == View::Identity) {
        p.rounded(2, 2, 426, 456, 30);
        return;
    }
    if (view == View::Adoption || view == View::Another) {
        p.cursor = {3, 111};
        p.bend(3, 70, 20, 44, 83, 44);
        p.bend(127, -12, 289, -12, 333, 44);
        p.bend(396, 44, 413, 70, 413, 111);
        p.to(413, 461);
        p.bend(413, 504, 392, 520, 355, 520);
        p.to(61, 520);
        p.bend(24, 520, 3, 504, 3, 461);
    } else if (view == View::Rename) {
        p.cursor = {4, 114};
        p.to(62, 12); p.to(150, 12); p.to(155, 4); p.to(228, 4); p.to(231, 12);
        p.to(402, 12); p.to(414, 24); p.to(414, 231); p.to(367, 277);
        p.to(62, 277); p.to(4, 174);
    } else {
        // Open book with a raised bookmark, rounded fore edges and a spine.
        p.cursor = {3, 45};
        p.bend(3, 28, 14, 21, 31, 19);
        p.bend(103, 4, 208, 7, 262, 28);
        p.bend(317, 8, 369, 11, 404, 12);
        p.to(404, 2); p.to(434, 2); p.to(434, 14);
        p.bend(485, 17, 521, 20, 521, 48);
        p.to(521, 386);
        p.bend(521, 411, 496, 417, 471, 413);
        p.bend(403, 403, 329, 404, 262, 424);
        p.bend(195, 404, 121, 403, 53, 413);
        p.bend(28, 417, 3, 411, 3, 386);
    }
    p.close();
}

void theatre(g::Graphics& c, g::Bitmap& portrait, bool another) {
    Path frame(0, 0);
    cover(frame, View::Adoption);
    c.Clear(color(0xc08048));
    wash(c, frame, 0x252247, 0x48316a, -1, 525);
    stroke(c, frame, 0xeeb969, 5);
    const auto inset = c.Save();
    c.TranslateTransform(10, 10);
    c.ScaleTransform(396.f / 416, 503.f / 523);
    stroke(c, frame, 0xffdc8b, 1.15f);
    c.Restore(inset);
    for (int i = 0; i < 12; ++i) {
        const auto r = 111.f - static_cast<float>(i) * 3;
        dot(c, 208, 132, r, r, 0xffa96f, 11);
    }
    dot(c, 208, 132, 90, 90, 0xffedc7, 210);
    dot(c, 208, 132, 82, 82, 0xfff1d4);
    const auto orbit = c.Save();
    c.TranslateTransform(208, 132);
    c.RotateTransform(-13);
    g::Pen gold(color(0xffd985, 202), 1.25f);
    c.DrawEllipse(&gold, -152, -50, 304, 100);
    dot(c, -142, 18, 5, 5, 0xffc869);
    dot(c, 121, 30, 3, 3, 0xeeacd2);
    c.Restore(orbit);
    moon(c, 98, 90, 18);
    star(c, 113, 82, 7, 0xd39349, 0xffea9e);
    line(c, 0xf9ce91, 1, {{303, 78}, {333, 106}, {318, 133}, {349, 156}}, 154);
    for (const auto& p : {g::PointF(303, 78), {318, 133}, {349, 156}, {72, 130}, {116, 191},
                           {42, 171}, {337, 199}, {52, 103}, {266, 37}, {150, 37}})
        dot(c, p.X, p.Y, 2, 2, 0xffcc77);
    glint(c, 333, 106, 10, 0xffe492);
    glint(c, 295, 173, 9, 0xffdb9b);
    glint(c, 92, 157, 7, 0xfeb8c7);
    glint(c, 65, 213, 5, 0xffda76);
    drawPortrait(c, portrait, 122, 46, 172);
    for (float x : {45.f, 371.f}) glint(c, x, 464, 6, 0xfaca83);
    if (another) return;
    for (int i = 0; i < 4; ++i) {
        const float x = static_cast<float>(76 + 88 * i);
        dot(c, x, 361, 13, 13, 0xffffff, 29);
    }
}

void tag(g::Graphics& c, g::Bitmap& portrait) {
    Path p(0, 0);
    cover(p, View::Rename);
    c.Clear(color(0x805233));
    wash(c, p, 0xfffae9, 0xffdfab, 0, 280);
    stroke(c, p, 0xb77b47, 4);
    const auto inset = c.Save();
    c.TranslateTransform(14, 11);
    c.ScaleTransform(.937f, .92f);
    g::Pen thread(color(0xb38351), 1.25f);
    thread.SetDashStyle(g::DashStyleDash);
    c.DrawPath(&thread, &p.shape);
    c.Restore(inset);
    dot(c, 37, 143, 16, 16, 0xd19548);
    dot(c, 37, 143, 14, 14, 0xfff4bf);
    dot(c, 37, 143, 10, 10, 0x84552e);
    dot(c, 37, 145, 8, 8, 0x4f342a);
    // The loop comes back through the eyelet, with a short wrapped knot.
    Path cord(36, 140);
    cord.bend(18, 136, 10, 127, 10, 141);
    cord.bend(10, 154, 23, 147, 36, 146);
    stroke(c, cord, 0x894629, 5);
    stroke(c, cord, 0xf2b561, 2.5f);
    line(c, 0x8e492f, 7, {{25, 138}, {26, 147}});
    for (float y : {138.f, 142.f, 146.f})
        line(c, 0xffc471, 2.6f, {{23, y + 1}, {28, y}});
    Path tape(150, 5);
    tape.to(229, 5); tape.to(236, 28); tape.to(145, 28); tape.close();
    fill(c, tape, 0x72bca7, 210);
    for (float x = 152; x < 225; x += 10) line(c, 0xffffff, 3.5f, {{x + 4, 8}, {x, 25}}, 88);
    Path corner(367, 276);
    corner.to(371, 234); corner.to(413, 231); corner.close();
    wash(c, corner, 0xf5c982, 0xfff1cb, 230, 48);
    stroke(c, corner, 0xa5713a, 1.5f);
    dot(c, 100, 67, 36, 36, 0x2a8171);
    dot(c, 100, 67, 34, 34, 0xfff8dc);
    drawPortrait(c, portrait, 69, 36, 62);
    glint(c, 70, 85, 7, 0xdb9133);
    line(c, 0x7ea997, 1.75f, {{146, 90}, {258, 90}});
    star(c, 275, 89, 7, 0xd48736, 0xffe79d);
    line(c, 0x85afa0, 1.5f, {{292, 90}, {381, 90}});
}

void book(g::Graphics& c, g::Bitmap& portrait, bool hasTip, const PlayTips& tips) {
    Path binding(0, 0);
    cover(binding, View::Help);
    c.Clear(color(0x342f57));
    wash(c, binding, 0x7162a2, 0x433d76, 0, 426);
    stroke(c, binding, 0x372f5a, 3);
    for (const bool left : {true, false}) {
        const auto state = c.Save();
        if (!left) { c.TranslateTransform(524, 0); c.ScaleTransform(-1.f, 1.f); }
        Path leaf(13, 39);
        leaf.bend(49, 15, 197, 11, 262, 35);
        leaf.to(262, 410);
        leaf.bend(189, 384, 62, 393, 13, 402);
        leaf.close();
        wash(c, leaf, 0xfffef5, 0xfff4de, 0, 420);
        stroke(c, leaf, 0xd6ae7a, 1.2f);
        line(c, 0xb39a78, .85f, {{31, 150}, {233, 150}});
        line(c, 0xb39a78, .85f, {{31, 344}, {233, 344}});
        for (int i = 0; i < 8; ++i) {
            const float x = 262.f - static_cast<float>(i) * 2;
            line(c, 0x7b5132, 2, {{x, 36}, {x, 406}}, static_cast<unsigned>(41 - i * 5));
        }
        c.Restore(state);
    }
    Path bookmark(404, 3);
    bookmark.to(434, 3); bookmark.to(434, 77); bookmark.to(419, 67); bookmark.to(404, 77);
    bookmark.close();
    wash(c, bookmark, 0xfb805e, 0xb63753, 0, 78);
    stroke(c, bookmark, 0x99273f, 1);
    glint(c, 419, 41, 8, 0xffe69d);
    dot(c, 64, 69, 30, 30, 0xeee5ff);
    drawPortrait(c, portrait, 36, 41, 56);
    glint(c, 35, 56, 6, 0xf49938);
    dot(c, 78, 111, 13, 13, 0xeee5ff);
    if (!tips.rhythm()) dot(c, 186, 111, 13, 13, 0xeee5ff);
    if (!tips.travel()) for (const float x : {338.f, 446.f}) dot(c, x, 111, 13, 13, 0xeee5ff);
    if (hasTip) return; // Reserve this space even for a bubble-only preview.
    moon(c, 322, 65, 16);
    line(c, 0xe4a248, 1, {{342, 75}, {357, 56}, {381, 72}});
    glint(c, 342, 75, 5, 0xe4a248);
    glint(c, 357, 56, 8, 0xeb973c);
    glint(c, 381, 72, 5, 0xe4a248);
}
} // namespace

HRGN formRegion(View view, Scale scale) {
    Path border(0, 0);
    cover(border, view);
    return border.region(scale, 0);
}

Tint actionKey(g::Graphics& c, View view, float w, float h, Key key) {
    const bool stamp = view == View::Rename, adopt = view == View::Adoption || view == View::Another;
    const auto base = adopt ? 0x945121 : stamp ? 0x174039 : 0x3c3063;
    const auto top = adopt ? 0xffef9d : stamp ? 0x288575 : 0x7868ac;
    const auto bottom = adopt ? 0xffb34b : stamp ? 0x17584e : 0x534183;
    const auto label = adopt ? 0x532636 : 0xfffdf3;
    Path cap(0, 0), trim(0, 0);
    cap.rounded(3, 3, w - 6, h - 9, stamp ? 7.f : (h - 9) / 2);
    trim.rounded(7, 7, w - 14, h - 17, stamp ? 4.f : (h - 17) / 2);
    const auto state = c.Save();
    c.TranslateTransform(0, 3);
    fill(c, cap, base);
    c.Restore(state);
    if (key.pressed) c.TranslateTransform(0, 2);
    wash(c, cap, top, bottom, 0, h);
    if (key.pressed) fill(c, cap, base, 64);
    else if (key.hover) fill(c, cap, 0xffffff, 36);
    stroke(c, cap, adopt ? 0xffdc93 : base, 1.6f);
    stroke(c, trim, key.focus ? 0x10183a : label, key.focus ? 3.f : 1.f, key.focus ? 255 : 142);
    if (key.focus) stroke(c, trim, 0xffffff, 1.3f);
    const float middle = h / 2 - 1;
    if (adopt) {
        dot(c, 31, middle, 16, 16, 0x5a3669);
        moon(c, 30, middle, 10);
        glint(c, 36, middle - 4, 3, 0xffffff);
        glint(c, w - 29, middle, 9, 0xa64f22);
    } else if (stamp) {
        line(c, label, 2.25f, {{27, middle}, {32, middle + 5}, {41, middle - 6}});
        glint(c, w - 33, middle, 7, 0xffcc79);
    } else {
        line(c, label, 1.5f, {{w - 37, middle - 5}, {w - 31, middle}, {w - 37, middle + 5}});
    }
    return label;
}
} // namespace art

namespace {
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
        {
            art::Path speech(0, 0);
            speech.rounded(-8, -7, 16, 12, 5);
            graphics.DrawPath(&pen, &speech.shape);
        }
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
        {
            art::Path mouse(0, 0);
            mouse.rounded(-6, -8, 12, 16, 6);
            graphics.DrawPath(&pen, &mouse.shape);
        }
        graphics.DrawLine(&pen, 0, -8, 0, -1);
        graphics.DrawLine(&pen, -6, -1, 6, -1);
        graphics.DrawLine(&pen, 2, -5, 3, -4);
        break;
    }
    graphics.Restore(saved);
}
} // namespace

void Panel::formArt(g::Graphics& c) {
    using namespace art;
    const bool adopt = adopting();
    if (view_ == View::Identity) return identityArt(c);
    if (adopt) theatre(c, *assets_.portrait, view_ == View::Another);
    else if (view_ == View::Rename) tag(c, *assets_.portrait);
    else book(c, *assets_.portrait, assets_.visitsWindows || assets_.crossesWindows || assets_.blowsBubbles, assets_.tips);
    if (view_ == View::Adoption || view_ == View::Help) {
        constexpr std::array<float, 4> centers{78, 186, 338, 446};
        for (int i = 0; i < 4; ++i) {
            if (!adopt && ((i == 1 && assets_.tips.rhythm()) || (i >= 2 && assets_.tips.travel()))) continue;
            const float x = adopt ? static_cast<float>(76 + 88 * i) : centers[i];
            if (!i && !assets_.canPat) glint(c, x, adopt ? 361.f : 111.f, 7, adopt ? 0xffdf97 : 0x66448c);
            else symbol(c, i, x, adopt ? 361.f : 111.f, color(adopt ? 0xffdf97 : 0x66448c));
        }
    }
    if (edit_) {
        const auto x = static_cast<float>(fieldLeft()), y = static_cast<float>(fieldTop());
        const auto focused = !testing_ && GetFocus() == edit_;
        const auto edge = error_ ? 0xdd3756 : focused ? 0x338eab : adopt ? 0xffcc71 : 0x977042;
        Path frame(0, 0);
        frame.rounded(x, y, 384 - x, 45, adopt ? 13.f : 6.f);
        fill(c, frame, 0xffffff);
        stroke(c, frame, edge, focused || error_ ? 3.f : 1.5f);
    }
}

void Panel::formLabels(HDC dc) {
    using art::rgb;
    if (view_ == View::Identity) return identityLabels(dc);
    const bool adopt = adopting();
    const auto ink = rgb(adopt ? 0xffecad : 0x3f2b40);
    const auto detail = rgb(adopt ? 0xfff4ec : 0x365e56);
    if (edit_) {
        if (adopt) {
            const bool another = view_ == View::Another;
            label(dc, testing_ && another ? L"模拟领养" : L"PetVerse", 158, 15, 100, 24, 14, ink, FW_BOLD);
            label(dc, another ? L"再领养一位伙伴" : L"领养" + assets_.displayName, 27, 220, 362, 39, 23, ink,
                  FW_BOLD, DT_CENTER, 15);
        } else label(dc, L"换个昵称", 146, 43, 193, 40, 23, ink, FW_BOLD, DT_LEFT);
        label(dc, L"昵称", fieldLeft() + 2, fieldTop() - 32, 47, 26, 14, ink, FW_SEMIBOLD, DT_LEFT);
        const auto hint = error_ ? error_ :
                          adopt ? L"选填，默认昵称为「" + assets_.defaultName + L"」" : L"最多 24 个字符";
        label(dc, hint, fieldLeft() + 50, fieldTop() - 32, 332 - fieldLeft(), 26, 13,
              error_ ? rgb(adopt ? 0xffbfcb : 0xa21d44) : detail, FW_NORMAL, DT_RIGHT, 11);
        if (view_ == View::Another) {
            label(dc, L"原伙伴与相伴记录都会保留", 26, 355, 364, 32, 17, ink, FW_BOLD);
            label(dc, L"随时可以从「我的伙伴」切回", 26, 386, 364, 31, 15, detail);
        } else if (adopt) {
            textFits_ = label(dc, assets_.compact, 28, 376, 360, 58, 13, detail, FW_NORMAL,
                              DT_CENTER | DT_WORDBREAK, 11);
        }
    } else {
        const auto& tips = assets_.tips;
        const int topName = tips.rhythm() ? 34 : 40;
        label(dc, assets_.displayName, 102, topName, 142, 30, 19, ink, FW_BOLD, DT_LEFT, 14);
        const auto listen = rgb(0x64488f);
        bool fits = label(dc, tips.bubble() ? PlayTips::lift : L"手势与互动", 102, topName + 30, 142,
                          19, 13, listen, FW_NORMAL, DT_LEFT, 11);
        if (tips.rhythm()) {
            fits &= label(dc, PlayTips::watch, 102, 83, 142, 19, 13, listen, FW_NORMAL, DT_LEFT, 11);
            fits &= label(dc, PlayTips::beat, 102, 102, 142, 19, 13, listen, FW_NORMAL, DT_LEFT, 11);
        }
        if (tips.travel()) {
            // The bookmark ends at y=77. Full-width manual tips start below
            // it. The original body text still owns both pages, unchanged.
            fits &= label(dc, PlayTips::jump, 275, 34, 124, 18, 13, ink, FW_SEMIBOLD, DT_CENTER, 11);
            fits &= label(dc, PlayTips::stay, 275, 52, 124, 18, 13, detail, FW_NORMAL, DT_CENTER, 11);
            fits &= label(dc, PlayTips::grab, 275, 70, 124, 18, 13, detail, FW_NORMAL, DT_CENTER, 11);
            fits &= label(dc, L"右键「一起玩」相邻窗沿可选方向跳", 277, 88, 222, 18, 12,
                          detail, FW_NORMAL, DT_CENTER, 11);
            if (assets_.blowsBubbles)
                fits &= label(dc, L"空格吹泡泡，松开送风", 277, 106, 222, 18, 12,
                              detail, FW_NORMAL, DT_CENTER, 11);
        } else if (assets_.blowsBubbles) {
            // Keep clear of the spine at 262 and the bookmark at 404,
            // with room for a third line above the icons at 98.
            const int top = assets_.crossesWindows ? 34 : 41;
            const bool titleFits = label(dc, L"右键「一起玩」", 275, top, 124, 21, 14, ink,
                                         FW_SEMIBOLD, DT_CENTER, 12);
            const bool blowFits = label(dc, L"空格吹泡泡，松开送风", 275, top + 21, 124, 19, 12,
                                        detail, FW_NORMAL, DT_CENTER, 11);
            const bool jumpFits = !assets_.crossesWindows ||
                label(dc, L"相邻窗沿可选方向跳", 275, 74, 124, 19, 12, detail, FW_NORMAL, DT_CENTER, 11);
            if (testing_) require(titleFits && blowFits && jumpFits, "play tip overflow in help book");
        } else if (assets_.crossesWindows) {
            label(dc, L"右键「一起玩」", 280, 41, 120, 24, 15, ink, FW_SEMIBOLD);
            label(dc, L"相邻窗沿可选方向跳", 278, 67, 124, 22, 13, detail);
        } else if (assets_.visitsWindows) {
            label(dc, L"闲时会上窗", 286, 41, 110, 24, 15, ink, FW_SEMIBOLD);
            label(dc, L"稍后自己下来", 286, 67, 110, 22, 13, detail);
        }
        label(dc, L"基础操作", 31, 125, 202, 22, 13, rgb(0x563e80), FW_SEMIBOLD);
        label(dc, L"互动与设置", 289, 125, 202, 22, 13, rgb(0x563e80), FW_SEMIBOLD);
        if (testing_ && tips.enabled) require(fits, "companion tip overflow in help book");
        paragraph(dc, assets_.help, 29, 155, 212, 182, 15);
        label(dc, L"找回伙伴", 29, 349, 212, 21, 13, rgb(0x824438), FW_BOLD);
        label(dc, L"单击任务栏通知区域的头像。", 29, 369, 212, 23, 13, detail);
    }
}

} // namespace pv
