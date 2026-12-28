#include "panel_art.hpp"

namespace pv::art {
namespace {

void arch(Path& p, float inset) {
    const float l = 8 + inset, t = 23 + inset, r = 364 - inset, b = 230 - inset;
    p.cursor = {l, t + 32};
    p.bend(l, t + 12, l + 11, t, l + 31, t);
    p.to(99 + inset * .35f, t);
    p.bend(127, inset - 6, 245, inset - 6, 273 - inset * .35f, t);
    p.to(r - 31, t);
    p.bend(r - 11, t, r, t + 12, r, t + 32);
    p.to(r, b - 33);
    p.bend(r, b - 11, r - 10, b, r - 33, b);
    p.to(l + 33, b);
    p.bend(l + 10, b, l, b - 11, l, b - 33);
    p.close();
}

void silhouette(Path& p, unsigned theme) {
    switch (theme) {
    case PV_BUBBLE_CLOUD:
        p.cursor = {30, 58};
        p.bend(25, 27, 55, 8, 83, 18);
        p.bend(99, 4, 118, 3, 135, 11);
        p.bend(162, -2, 217, -1, 247, 13);
        p.bend(270, 2, 299, 6, 308, 26);
        p.bend(333, 17, 357, 39, 350, 66);
        p.bend(372, 75, 378, 107, 360, 130);
        p.bend(379, 157, 367, 183, 354, 188);
        p.bend(352, 212, 331, 227, 308, 218);
        p.bend(288, 236, 259, 229, 247, 221);
        p.bend(211, 235, 171, 236, 147, 223);
        p.bend(118, 235, 94, 232, 80, 219);
        p.bend(51, 230, 22, 214, 24, 193);
        p.bend(0, 185, -3, 151, 13, 130);
        p.bend(-6, 102, 4, 65, 30, 58);
        break;
    case PV_BUBBLE_EARS:
        p.cursor = {27, 62};
        p.bend(19, 19, 25, -4, 43, 3);
        p.bend(59, 7, 75, 17, 89, 26);
        p.bend(134, 14, 238, 14, 283, 26);
        p.bend(307, 8, 333, -6, 341, 6);
        p.bend(349, 14, 350, 31, 345, 62);
        p.bend(365, 83, 370, 115, 365, 151);
        p.bend(358, 210, 334, 228, 286, 228);
        p.bend(244, 228, 210, 232, 186, 231);
        p.bend(145, 231, 120, 228, 86, 228);
        p.bend(38, 228, 14, 210, 7, 151);
        p.bend(2, 115, 7, 83, 27, 62);
        break;
    case PV_BUBBLE_NIGHT:
        arch(p, 0);
        return;
    case PV_BUBBLE_NOTE:
        p.cursor = {8, 24};
        p.to(23, 23); p.to(24, 12); p.to(86, 14);
        p.to(83, 11); p.to(170, 2); p.to(173, 8); p.to(170, 12); p.to(174, 16);
        p.to(345, 19); p.to(360, 18); p.to(360, 33); p.to(366, 35);
        p.to(359, 230); p.to(250, 226); p.to(14, 230); p.to(14, 222);
        p.to(7, 222); p.to(11, 141);
        break;
    case PV_BUBBLE_BURST:
        p.cursor = {5, 49};
        for (const auto& pt : {g::PointF(40, 48), {32, 10}, {82, 26}, {110, 5},
            {144, 17}, {167, 1}, {197, 17}, {229, 4}, {253, 20}, {308, 6}, {310, 27},
            {358, 20}, {345, 61}, {371, 72}, {352, 105}, {371, 132}, {350, 151},
            {369, 190}, {346, 188}, {353, 226}, {313, 215}, {276, 232}, {252, 217},
            {214, 229}, {181, 218}, {144, 232}, {111, 216}, {65, 232}, {63, 216},
            {17, 225}, {24, 195}, {3, 192}, {16, 165}, {1, 143}, {22, 120},
            {1, 94}, {23, 87}}) p.to(pt.X, pt.Y);
        break;
    case PV_BUBBLE_MIST:
        p.cursor = {14, 80};
        p.bend(17, 17, 69, 4, 124, 12);
        p.bend(192, 22, 222, 0, 274, 5);
        p.bend(334, 10, 356, 47, 355, 90);
        p.bend(354, 124, 374, 159, 354, 191);
        p.bend(325, 243, 257, 220, 196, 226);
        p.bend(137, 233, 87, 240, 46, 218);
        p.bend(-14, 192, 12, 132, 14, 80);
        break;
    }
    p.close();
}

// The tip changes sides independently of the artwork. Both roots extend
// safely inside even the lowest cloud scallop or the shoulders of the arch.
void pointer(Path& p, unsigned theme, float x, bool below, float length) {
    // Sweep past the ears or a lightning bolt from the outside. Keep the
    // point aimed at the pet even in the corner of a narrow work area.
    if (below && (theme == PV_BUBBLE_EARS || theme == PV_BUBBLE_BURST) &&
        (x < 103 || x > 269)) {
        const auto side = [x](float pos) { return x < 103 ? pos : 372 - pos; };
        const float local = side(x);
        const float bow = theme == PV_BUBBLE_EARS && x > 269 ? 29.f : 0.f;
        p.cursor = {side(110 + bow), 36};
        p.bend(side(108 + bow), 5, side(local + 16), 0, x, -length);
        p.bend(side(local + 35), -8, side(137 + bow), 2, side(147 + bow), 36);
        return;
    }
    const float s = below ? -1.f : 1.f, tip = below ? -length : 233.f + length;
    const float base = below ? 44.f : 201.f;
    const float left = std::max(below ? 41.f : 37.f, x - 28);
    const float right = std::min(below ? 331.f : 335.f, x + 28);
    p.cursor = {left, base};
    if (theme == PV_BUBBLE_CLOUD || theme == PV_BUBBLE_MIST || theme == PV_BUBBLE_EARS) {
        p.bend(x - 6, tip - 17 * s, x - 6, tip, x, tip);
        p.bend(x + 6, tip, x + 8, tip - 17 * s, right, base);
    } else {
        p.to(x, tip);
        p.to(right, base);
    }
}

void trail(g::Graphics& canvas, float x, float y, float x1, float y1,
           float x2, float y2, float endX, float endY, Tint c, float width) {
    Path p(x, y);
    p.bend(x1, y1, x2, y2, endX, endY);
    stroke(canvas, p, c, width);
}

// Keep circular ornaments round on the two shorter cards. The outline
// stretches to fit its text, the moons and stars retain their aspect ratio.
class Ornament {
    g::Graphics& canvas_;
    g::GraphicsState saved_;
public:
    Ornament(g::Graphics& canvas, Proportions fit, float x, float y)
        : canvas_(canvas), saved_(canvas.Save()) {
        canvas_.TranslateTransform(x, y);
        canvas_.ScaleTransform(1, fit.x / fit.y);
        canvas_.TranslateTransform(-x, -y);
    }
    ~Ornament() { canvas_.Restore(saved_); }
};

void cloud(g::Graphics& c, Proportions fit) {
    trail(c, 37, 50, 37, 28, 61, 19, 75, 24, 0xffffff, 4);
    trail(c, 15, 100, 16, 83, 21, 74, 34, 70, 0xffffff, 5);
    trail(c, 317, 34, 332, 32, 344, 46, 342, 58, 0xffffff, 4);
    trail(c, 268, 16, 278, 14, 292, 17, 297, 24, 0xffffff, 3);
    {
        const float x = fit.x == 1 ? 159.f : 185.f;
        const float y = fit.x == 1 ? 18.f : 18.f / fit.y;
        Ornament accent(c, fit, x, y);
        moon(c, x, y, 13);
        star(c, x + 10, y - 5, 5, 0xea9b19, 0xffef8e);
        glint(c, x - 20, y + 5, 6, 0xf3b441);
    }
    glint(c, 25, 117, 8, 0xf4b032);
    glint(c, 340, 80, 6, 0xf1a535);
    trail(c, 342, 121, 353, 118, 345, 150, 326, 156, 0xebae43, 1.25f);
    trail(c, 350, 137, 348, 149, 340, 156, 336, 158, 0xf7be57, 1.25f);
    {
        Ornament accent(c, fit, 339, 147);
        star(c, 339, 147, 11, 0xd68b1e, 0xffed87);
    }
    dot(c, 26, 147, 3, 3, 0xffcb70);
    trail(c, 20, 157, 13, 151, 18, 139, 22, 136, 0xffca69, 1.1f);
}

void ears(g::Graphics& c) {
    for (const bool left : {true, false}) {
        const auto saved = c.Save();
        if (!left) { c.TranslateTransform(372, 0); c.ScaleTransform(-1.f, 1.f); }
        Path ear(35, 48);
        ear.bend(32, 28, 34, 13, 40, 13);
        ear.bend(47, 12, 61, 21, 71, 27);
        ear.bend(56, 28, 43, 36, 35, 48);
        wash(c, ear, 0xf786a5, 0xffb9ca, 10, 43);
        dot(c, 24, 136, 12, 5, 0xf69db1, 170);
        line(c, 0xba5575, 1.5f, {{7, 141}, {23, 144}});
        line(c, 0xba5575, 1.5f, {{11, 154}, {24, 148}});
        heart(c, 27, 89, 7, color(0xef6388));
        dot(c, 24, 87, 1.3f, 1.3f, 0xffffff);
        Path stitch(17, 166);
        stitch.bend(28, 224, 64, 217, 139, 220);
        g::Pen pen(color(0xe66d8d), 1.25f);
        pen.SetDashStyle(g::DashStyleDash);
        c.DrawPath(&pen, &stitch.shape);
        c.Restore(saved);
    }
    trail(c, 114, 29, 149, 22, 218, 22, 243, 27, 0xffffff, 3);
    const auto saved = c.Save();
    c.TranslateTransform(264, 34);
    c.RotateTransform(9);
    for (const int side : {-1, 1}) {
        const auto mirrored = c.Save();
        c.ScaleTransform(static_cast<float>(side), 1.f);
        Path loop(2, -3);
        loop.bend(21, -18, 24, -12, 23, 1);
        loop.bend(22, 14, 15, 13, 3, 4);
        loop.close();
        wash(c, loop, 0xffa3be, 0xf17694, -14, 29);
        stroke(c, loop, 0xa93860, 1.3f);
        line(c, 0xca4f77, 1.6f, {{4, 1}, {13, -2}});
        c.Restore(mirrored);
    }
    dot(c, 0, 0, 7, 7, 0xb74460);
    dot(c, 0, 0, 5.5f, 5.5f, 0xffbed1);
    dot(c, -1, -2, 2, 1.5f, 0xfff6ff);
    c.Restore(saved);
}

void night(g::Graphics& c, Proportions fit) {
    Path trim(0, 0);
    arch(trim, 7);
    stroke(c, trim, 0xffd389, 1);
    {
        const float y = fit.x == 1 ? 21.f : 20.f / fit.y;
        Ornament accent(c, fit, 186, y);
        moon(c, 186, y, 14);
        glint(c, 198, y - 6, 5, 0xffdf83);
    }
    line(c, 0xffdc94, .85f, {{21, 107}, {32, 119}, {20, 144}, {31, 151}}, 180);
    line(c, 0xffdc94, .85f, {{338, 85}, {350, 105}, {340, 117}, {350, 145}}, 170);
    for (const auto& p : {g::PointF(21, 107), {20, 144}, {31, 151}, {350, 105}, {350, 145},
                         {152, 20}, {164, 16}, {216, 20}, {228, 24}}) {
        dot(c, p.X, p.Y, 2, 2, 0xffdb80);
    }
    glint(c, 32, 119, 6, 0xffe1a1);
    glint(c, 341, 86, 7, 0xfff4c6);
    star(c, 340, 117, 6, 0xffcd66, 0xfff2b6);
    line(c, 0xffdf9d, 1, {{43, 31}, {43, 62}});
    star(c, 43, 66, 6, 0xffcd66, 0xfff5c5);
}

void note(g::Graphics& c, Proportions fit) {
    Path sheet(9, 25);
    sheet.to(359, 18); sheet.to(358, 187);
    sheet.to(326, 224); sheet.to(14, 230); sheet.close();
    wash(c, sheet, 0xfffdf0, 0xfff4d9, 10, 225);
    stroke(c, sheet, 0x925835, 1.6f);
    for (const float y : {68.f, 94.f, 167.f, 216.f}) {
        if (fit.x < 1 && (y == 94 || y == 167 || (y == 68 && fit.y > .8f))) continue;
        line(c, 0x619b94, .85f, {{13, y}, {332, y - 2}}, 66);
    }
    line(c, 0xd47e61, 1, {{35, 25}, {38, 227}}, 120);
    for (int n = 0; n < 6; ++n) {
        const float y = 52.f + static_cast<float>(n) * 31;
        dot(c, 23, y, 4, 4, 0xb89070);
        dot(c, 23, y + 1, 3.3f, 3.3f, 0xd4b194);
    }
    Path fold(326, 224);
    fold.to(330, 191); fold.to(358, 187); fold.close();
    wash(c, fold, 0xffde8e, 0xf3b769, 181, 48);
    stroke(c, fold, 0xad7046, 1.3f);
    const auto saved = c.Save();
    c.TranslateTransform(83, 11);
    c.RotateTransform(-6);
    Path tape(1, 0);
    tape.to(87, 0); tape.to(83, 5); tape.to(87, 10); tape.to(83, 15); tape.to(87, 20);
    tape.to(0, 20); tape.to(4, 15); tape.to(0, 10); tape.to(4, 5); tape.close();
    fill(c, tape, 0x69b79e, 220);
    for (float x = 5; x < 77; x += 12) line(c, 0xffffff, 5, {{x + 8, 3}, {x + 1, 17}}, 95);
    c.Restore(saved);
    Ornament sticker(c, fit, 255, 46);
    if (fit.x < 1) c.TranslateTransform(21, 2);
    dot(c, 255, 46, 10, 10, 0xf8bd7c);
    dot(c, 252, 43, 1.3f, 1.5f, 0x713720); dot(c, 258, 43, 1.3f, 1.5f, 0x713720);
    trail(c, 250, 48, 253, 53, 257, 53, 260, 48, 0x713720, 1.5f);
}

void burst(g::Graphics& c, Proportions fit) {
    for (const bool left : {true, false}) {
        const auto saved = c.Save();
        if (!left) { c.TranslateTransform(372, 0); c.ScaleTransform(-1.f, 1.f); }
        for (int col = 0; col < 3; ++col) {
            const float x = 24 + static_cast<float>(col) * 5;
            const float r = 1.9f - static_cast<float>(col) * .45f;
            for (int n = 0; n < 9; ++n) {
                const float y = 99 + static_cast<float>(n) * 6 + static_cast<float>(col % 2) * 3;
                dot(c, x, y, r, r, 0xff692c, 150);
            }
        }
        Path bolt(25, 65);
        bolt.to(43, 72); bolt.to(33, 74); bolt.to(36, 88); bolt.to(23, 74);
        bolt.to(30, 73); bolt.close();
        fill(c, bolt, left ? 0xff7637 : 0xfc4052);
        stroke(c, bolt, 0x47203b, 1.85f);
        line(c, 0x592043, 2, {{26, 160}, {38, 153}});
        c.Restore(saved);
    }
    {
        Ornament accent(c, fit, 250, 42);
        if (fit.x < 1) c.TranslateTransform(18, 4);
        star(c, 250, 42, 11, 0x47203b, 0xffde63);
        glint(c, 267, 52, 6, 0xfd5223);
    }
    glint(c, 56, 29, 5, 0xffb73d);
}

void mist(g::Graphics& c, Proportions fit) {
    const auto saved = c.Save();
    c.TranslateTransform(7, 6);
    c.ScaleTransform(.962f, .947f);
    Path inset(0, 0);
    silhouette(inset, PV_BUBBLE_MIST);
    stroke(c, inset, 0xffffff, 4.5f);
    stroke(c, inset, 0x9eafe6, .9f);
    c.Restore(saved);
    const auto waves = c.Save();
    if (fit.x < 1) c.TranslateTransform(0, fit.y < .6f ? 47.f : 2.f);
    trail(c, 32, 169, 86, 149, 176, 178, 244, 156, 0xffffff, 1.8f);
    trail(c, 173, 162, 246, 179, 298, 136, 352, 164, 0x96bae8, 1.3f);
    trail(c, 213, 169, 282, 167, 307, 148, 354, 173, 0xffffff, 2);
    c.Restore(waves);
    for (const auto& p : {g::PointF(32, 109), {44, 141}, {341, 124}, {323, 28}, {49, 163}}) {
        const auto x = fit.x < 1 && p.X < 60 ? p.X - 11 : p.X;
        dot(c, x, p.Y, 4, 4, 0x93afe6);
        dot(c, x, p.Y, 3, 3, 0xcceaff);
        dot(c, x - 1, p.Y - 1, 1.7f, 1.7f, 0xffffff);
    }
    glint(c, 341, 99, 7, 0x7297d0);
    glint(c, 255, 28, 9, 0x8478cc);
    glint(c, 244, 31, 4, 0x6e9ce5);
    glint(c, 267, 24, 4, 0x8d6ad5);
}
} // namespace

HRGN bubbleRegion(unsigned theme, Scale scale, bool below, int tail, Proportions fit) {
    const int offset = below ? scale.pixels(bubbleTail) : 0;
    Path body(0, 0), tip(0, 0);
    silhouette(body, theme);
    pointer(tip, theme, static_cast<float>(scale.points(tail)) / fit.x, below, 14 / fit.y);
    g::Matrix shapeScale(fit.x, 0, 0, fit.y, 0, 0);
    body.shape.Transform(&shapeScale);
    tip.shape.Transform(&shapeScale);
    auto result = body.region(scale, offset);
    merge(result, tip.region(scale, offset));
    return result;
}

void bubble(g::Graphics& c, unsigned theme, Scale scale, bool below, int tail, Proportions fit) {
    Path body(0, 0), tip(0, 0);
    silhouette(body, theme);
    pointer(tip, theme, static_cast<float>(scale.points(tail)) / fit.x, below, 14 / fit.y);
    c.ScaleTransform(fit.x, fit.y);
    const auto p = palette(theme);
    const float border = theme == PV_BUBBLE_BURST ? 6.f : theme == PV_BUBBLE_NOTE ? 3.f : 4.f;
    c.Clear(color(p.rim));
    wash(c, body, p.top, theme == PV_BUBBLE_NOTE ? 0xf4c294 : p.bottom, -15, 264);
    stroke(c, body, p.rim, border);
    wash(c, tip, p.top, p.bottom, -15, 264);
    const auto saved = c.Save();
    c.SetClip(&body.shape, g::CombineModeExclude);
    stroke(c, tip, p.rim, border);
    c.Restore(saved);
    switch (theme) {
    case PV_BUBBLE_CLOUD: cloud(c, fit); break;
    case PV_BUBBLE_EARS: ears(c); break;
    case PV_BUBBLE_NIGHT: night(c, fit); break;
    case PV_BUBBLE_NOTE: note(c, fit); break;
    case PV_BUBBLE_BURST: burst(c, fit); break;
    case PV_BUBBLE_MIST: mist(c, fit); break;
    }
}

} // namespace pv::art
