#include "graphics.hpp"

namespace pv {
void drawPortrait(g::Graphics& graphics, g::Bitmap& portrait, float x, float y, float size) {
    const float w = static_cast<float>(portrait.GetWidth());
    const float h = static_cast<float>(portrait.GetHeight());
    const float scale = size / std::max(w, h);
    graphics.DrawImage(&portrait, x + (size - scale * w) / 2, y + (size - scale * h) / 2,
                       scale * w, scale * h);
}

void spark(g::Graphics& graphics, float cx, float cy, float r, g::Color color) {
    g::GraphicsPath path;
    path.AddBezier(cx, cy - r, cx + r * .16f, cy - r * .24f, cx + r * .25f, cy - r * .15f,
                   cx + r * .88f, cy);
    path.AddBezier(cx + r * .88f, cy, cx + r * .25f, cy + r * .15f, cx + r * .16f,
                   cy + r * .24f, cx, cy + r);
    path.AddBezier(cx, cy + r, cx - r * .16f, cy + r * .24f, cx - r * .25f, cy + r * .15f,
                   cx - r * .88f, cy);
    path.AddBezier(cx - r * .88f, cy, cx - r * .25f, cy - r * .15f, cx - r * .16f,
                   cy - r * .24f, cx, cy - r);
    path.CloseFigure();
    g::SolidBrush brush(color);
    graphics.FillPath(&brush, &path);
}

void heart(g::Graphics& graphics, float x, float y, float r, g::Color color) {
    g::GraphicsPath path;
    path.AddBezier(x, y - .42f * r, x + .76f * r, y - 1.52f * r, x + 1.85f * r,
                   y - .18f * r, x, y + r);
    path.AddBezier(x, y + r, x - 1.85f * r, y - .18f * r, x - .76f * r, y - 1.52f * r,
                   x, y - .42f * r);
    path.CloseFigure();
    g::SolidBrush brush(color);
    graphics.FillPath(&brush, &path);
}

void drawFeedback(Surface& surface, double phase, int effect) {
    auto image = surface.image();
    g::Graphics graphics(&image);
    quality(graphics);
    graphics.Clear(g::Color(0, 0, 0, 0));
    const float k = static_cast<float>(surface.width()) / 96.0f;
    graphics.ScaleTransform(k, k);
    const auto t = static_cast<float>(phase);
    const float lift = t * (2 - t);
    const BYTE alpha = static_cast<BYTE>(255 * std::min(1.0f, (1 - t) * 2.1f));
    const float r = 4.5f + 2.2f * std::sin(3.14159f * t);
    const float x = 52 + 4 * t;
    const float y = 31 - 20 * lift;
    if (effect == PV_EFFECT_SPARK) {
        spark(graphics, x, y, r * 1.6f, g::Color(alpha, 255, 251, 225));
        spark(graphics, x, y, r * 1.3f, g::Color(alpha, 255, 185, 45));
        spark(graphics, 37 - 8 * t, y + 7, r, g::Color(alpha, 155, 217, 255));
        spark(graphics, 64 + 9 * t, y - 4, r * .8f, g::Color(alpha, 255, 223, 125));
        spark(graphics, 61 + 5 * t, y + 10, r * .53f, g::Color(alpha, 255, 242, 191));
        return;
    }
    if (effect != PV_EFFECT_HEART) return;
    heart(graphics, x, y, r + 1.25f, g::Color(alpha, 255, 246, 243));
    heart(graphics, x, y, r, g::Color(alpha, 245, 100, 143));
    spark(graphics, 34 - 6 * t, y + 5, r + .6f, g::Color(alpha, 255, 249, 226));
    spark(graphics, 34 - 6 * t, y + 5, r - .7f, g::Color(alpha, 255, 183, 42));
    spark(graphics, 63 + 9 * t, y + 10, r - 1.3f, g::Color(alpha, 255, 218, 109));
}

} // namespace pv
