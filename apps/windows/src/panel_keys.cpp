#include "panel_art.hpp"

namespace pv::art {
namespace {

struct Finish {
    Tint top, bottom, rim, label;
};

Finish finish(unsigned theme, int choice, bool active) {
    switch (theme) {
    case PV_BUBBLE_CLOUD: {
        constexpr Finish shades[]{
            {0xffef9d, 0xffb93b, 0xb26817, 0x592808},
            {0xffe3cc, 0xffab8b, 0xaf5142, 0x6f2425},
            {0xfff8c4, 0xffd46c, 0xb97616, 0x623215}};
        return active ? Finish{0xb95b15, 0x883810, 0x672609, 0xfff9de} : shades[choice];
    }
    case PV_BUBBLE_EARS:
        return active ? Finish{0xc53165, 0x931443, 0x791135, 0xffffff} :
               Finish{0xfffafd, 0xffc5d7, 0xc44c77, 0x861941};
    case PV_BUBBLE_NIGHT:
        return active ? Finish{0xffedb1, 0xf3b954, 0xd79431, 0x342350} :
               Finish{0x545289, 0x252347, 0xffce78, 0xffedc0};
    case PV_BUBBLE_NOTE:
        return active ? Finish{0x2a7b6f, 0x175448, 0x174938, 0xffffff} :
               Finish{0xfffef1, 0xffeab4, 0x996139, 0x5b3118};
    case PV_BUBBLE_BURST:
        return active ? Finish{0xd43c2f, 0xb91c2f, 0x401334, 0xffffff} :
               Finish{0xfff999, 0xffb735, 0x401334, 0x401334};
    default:
        return active ? Finish{0x4168ba, 0x393576, 0x383477, 0xffffff} :
               Finish{0xecfbff, 0xb8d5fc, 0x6483c7, 0x253c70};
    }
}

void keyShape(Path& p, unsigned theme, int choice, float w, float h, float pad) {
    const float l = 3 + pad, t = 3 + pad, r = w - 3 - pad, b = h - 6 - pad;
    if (theme == PV_BUBBLE_BURST || theme == PV_BUBBLE_NIGHT || theme == PV_BUBBLE_NOTE) {
        const float cut = theme == PV_BUBBLE_NOTE ? 4.f : choice == 1 ? 10.f : 6.f;
        const float slant = theme == PV_BUBBLE_BURST ? 4.f : 0.f;
        p.cursor = {l + cut + slant, t};
        p.to(r - cut, t); p.to(r, t + cut); p.to(r - slant, b - cut);
        p.to(r - cut - slant, b); p.to(l + cut, b); p.to(l, b - cut);
        p.to(l + slant, t + cut); p.close();
    } else {
        const float radius = choice == 1 ? 20.f :
                             theme == PV_BUBBLE_MIST ? 13.f : choice == 2 ? 8.f : 12.f;
        p.rounded(l, t, r - l, b - t, std::min(radius - pad, (b - t) / 2));
    }
}

void pictogram(g::Graphics& c, int index, float x, float y, Tint ink) {
    const auto state = c.Save();
    c.TranslateTransform(x, y);
    if (index == 0) {
        spark(c, -1, 1, 8, color(ink));
        spark(c, 6, -6, 4, color(ink));
        dot(c, -8, -5, 1.4f, 1.4f, ink);
    } else if (index == 1) {
        heart(c, 0, 3, 5.8f, color(ink));
        dot(c, -6, -3, 1.8f, 2.4f, ink);
        dot(c, 0, -6, 2.1f, 2.6f, ink);
        dot(c, 6, -3, 1.8f, 2.4f, ink);
    } else {
        g::Pen pen(color(ink), 1.5f);
        c.DrawEllipse(&pen, -7, -7, 14, 14);
        dot(c, -3, -2, 1, 1.5f, ink);
        line(c, ink, 1.4f, {{2, -1}, {4, -2}});
        Path grin(-3, 1);
        grin.bend(-2, 5, 2, 5, 3, 1);
        stroke(c, grin, ink, 1.4f);
    }
    c.Restore(state);
}
} // namespace

Tint drawKey(g::Graphics& c, unsigned theme, int index, float w, float h, Key key, bool invitation) {
    const auto f = finish(theme, index, key.active);
    const bool comic = theme == PV_BUBBLE_BURST;
    const bool velvet = theme == PV_BUBBLE_NIGHT;
    const float weight = comic ? 2.2f : 1.25f;
    const float depress = key.pressed ? 2.f : 0.f;
    Path base(0, 0), trim(0, 0);
    keyShape(base, theme, index, w, h, 0);
    keyShape(trim, theme, index, w, h, 3);
    const auto raised = c.Save();
    c.TranslateTransform(comic ? 2.f : 0.f, 3.f);
    fill(c, base, velvet ? 0x0d0d2a : f.rim);
    stroke(c, base, velvet ? 0x0d0d2a : f.rim, weight);
    c.Restore(raised);
    c.TranslateTransform(0, depress);
    wash(c, base, f.top, f.bottom, 2, h - 5);
    if (key.pressed) fill(c, base, f.rim, 64);
    else if (key.hover) fill(c, base, 0xffffff, key.active ? 24 : 95);
    stroke(c, base, f.rim, key.hover ? weight + 1 : weight);
    if (theme == PV_BUBBLE_EARS) {
        g::Pen thread(color(key.active ? 0xffb7cc : 0xde7196), 1);
        thread.SetDashStyle(g::DashStyleDash);
        c.DrawPath(&thread, &trim.shape);
    } else if (velvet || theme == PV_BUBBLE_MIST) {
        stroke(c, trim, velvet ? f.rim : 0xffffff, .85f);
        if (!velvet) {
            dot(c, w - 13, 10, 2.3f, 2.3f, 0xffffff, 205);
            dot(c, w - 18, 12, 1.1f, 1.1f, 0xffffff, 225);
        }
    } else if (theme == PV_BUBBLE_CLOUD) {
        Path light(11, 10);
        light.bend(15, 5, 24, 7, 32, 7);
        stroke(c, light, 0xffffff, 2.4f, 165);
        dot(c, 37, 7, 1.3f, 1.3f, 0xffffff, 180);
    } else if (theme == PV_BUBBLE_NOTE) {
        line(c, f.rim, 1, {{10, h - 10}, {w - 11, h - 10}}, 110);
    }
    if (key.focus) {
        stroke(c, trim, 0xffffff, 3);
        stroke(c, trim, 0x202150, 1.5f);
    }
    if (invitation && !key.active) {
        for (const float x : {16.f, 21.f, 26.f}) dot(c, x, h / 2 - 1, 1.6f, 1.6f, f.label);
    } else if (invitation) {
        pictogram(c, theme == PV_BUBBLE_EARS ? 1 : 0, 22, h / 2 - 1, f.label);
    } else pictogram(c, index, w / 2 - 27, h / 2 - 1, f.label);
    if (key.active || key.hover) {
        const auto mark = key.active ? 6.f : 4.f;
        if (theme == PV_BUBBLE_EARS) {
            heart(c, w - 10, 7, mark + 1, color(0xfff6ef));
            heart(c, w - 10, 7, mark, color(0xff7089));
        } else star(c, w - 10, 7, mark, f.rim, 0xffef86);
    }
    return f.label;
}

Tint closeKey(g::Graphics& c, unsigned theme, float w, float h, bool chat, Key key) {
    const auto p = palette(theme);
    const auto fg = key.pressed || key.hover ? p.top : p.ink;
    Path pill(0, 0);
    pill.rounded(2, 2, w - 4, h - 4, (h - 4) / 2);
    if (key.pressed || key.hover) fill(c, pill, key.pressed ? p.ink : p.detail);
    if (key.focus) {
        stroke(c, pill, 0xffffff, 3);
        stroke(c, pill, 0x242042, 1.5f);
    }
    const float x = chat ? 14.f : w / 2, y = h / 2 + (key.pressed ? 1 : 0);
    line(c, fg, 1.9f, {{x - 4, y - 4}, {x + 4, y + 4}});
    line(c, fg, 1.9f, {{x - 4, y + 4}, {x + 4, y - 4}});
    return fg;
}

} // namespace pv::art
