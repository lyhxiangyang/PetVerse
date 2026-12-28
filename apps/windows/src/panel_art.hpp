#pragma once

#include "panel.hpp"

namespace pv::art {

using Tint = unsigned; // 0xRRGGBB
inline g::Color color(Tint c, unsigned alpha = 255) { return g::Color((alpha << 24) | c); }
inline COLORREF rgb(Tint c) { return RGB(c >> 16, c >> 8, c); }
inline float factor(Scale scale) { return static_cast<float>(scale.dpi) / 96.f; }

struct Palette {
    Tint top, bottom, rim, ink, detail, accent;
};
Palette palette(unsigned theme);

struct Path {
    g::GraphicsPath shape;
    g::PointF cursor;
    Path(float x, float y) : cursor(x, y) {}
    void to(float x, float y) {
        shape.AddLine(cursor, {x, y});
        cursor = {x, y};
    }
    void bend(float x1, float y1, float x2, float y2, float x3, float y3) {
        shape.AddBezier(cursor, {x1, y1}, {x2, y2}, {x3, y3});
        cursor = {x3, y3};
    }
    void close() { shape.CloseFigure(); }
    void rounded(float x, float y, float w, float h, float r);
    HRGN region(Scale scale, int offsetY);
};
void merge(HRGN result, HRGN addition);
void stroke(g::Graphics& canvas, const Path& path, Tint ink, float width, unsigned alpha = 255);
void wash(g::Graphics& canvas, const Path& path, Tint top, Tint bottom, float y, float height);
void fill(g::Graphics& canvas, const Path& path, Tint ink, unsigned alpha = 255);
void dot(g::Graphics& canvas, float x, float y, float rx, float ry, Tint ink, unsigned alpha = 255);
void line(g::Graphics& canvas, Tint ink, float width, std::initializer_list<g::PointF> points,
          unsigned alpha = 255);
void moon(g::Graphics& canvas, float x, float y, float radius);
void star(g::Graphics& canvas, float x, float y, float radius, Tint edge, Tint inside);
void glint(g::Graphics& canvas, float x, float y, float r, Tint ink);
HRGN bubbleRegion(unsigned theme, Scale scale, bool below, int tail);
void bubble(g::Graphics& canvas, unsigned theme, Scale scale, bool below, int tail);

struct Key {
    bool active, pressed, hover, focus;
};
Tint drawKey(g::Graphics& canvas, unsigned theme, int index, float w, float h, Key key);
Tint closeKey(g::Graphics& canvas, unsigned theme, float w, float h, bool chat, Key key);

struct Form {
    int width, height;
    Point close;
    Area action;
    unsigned theme;
};
Form form(View view);
HRGN formRegion(View view, Scale scale);
Tint actionKey(g::Graphics& canvas, View view, float w, float h, Key key);
} // namespace pv::art
