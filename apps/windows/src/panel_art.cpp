#include "panel_art.hpp"

namespace pv::art {

Palette palette(unsigned theme) {
    switch (theme) {
    case PV_BUBBLE_CLOUD: return {0xfffef6, 0xffedba, 0xd89034, 0x592d19, 0x855025, 0xee9e19};
    case PV_BUBBLE_EARS:  return {0xfff6f9, 0xffd9e6, 0xd95885, 0x801842, 0x933750, 0xf5779c};
    case PV_BUBBLE_NIGHT: return {0x363764, 0x1c1b43, 0xffd68b, 0xffefc4, 0xf8d59c, 0xffcb69};
    case PV_BUBBLE_NOTE:  return {0xfffbef, 0xffefc8, 0x99673d, 0x493326, 0x22615d, 0x408679};
    case PV_BUBBLE_BURST: return {0xfffdeb, 0xffed83, 0x41203e, 0x381438, 0x72243b, 0xff6138};
    case PV_BUBBLE_MIST:  return {0xf9fcff, 0xd5e6ff, 0x8099db, 0x222f59, 0x435882, 0x7063c2};
    default: throw std::runtime_error("invalid bubble theme");
    }
}

void Path::rounded(float x, float y, float w, float h, float r) {
    const float d = r * 2;
    shape.AddArc(x, y, d, d, 180.f, 90.f);
    shape.AddArc(x + w - d, y, d, d, 270.f, 90.f);
    shape.AddArc(x + w - d, y + h - d, d, d, 0.f, 90.f);
    shape.AddArc(x, y + h - d, d, d, 90.f, 90.f);
    close();
}

// Flatten the very same contour used by the painter. The popup owns only
// the shape's interior. Its native EDITs and BUTTONs stay separate HWNDs.
HRGN Path::region(Scale scale, int offsetY) {
    const float k = factor(scale);
    g::Matrix transform(k, 0, 0, k, 0, static_cast<float>(offsetY));
    require(shape.Flatten(&transform, .0625f) == g::Ok, "flatten panel shape");
    const int count = shape.GetPointCount();
    std::vector<g::PointF> source(count);
    require(count >= 3 && shape.GetPathPoints(source.data(), count) == g::Ok, "panel path points");
    std::vector<POINT> points;
    points.reserve(count);
    for (const auto& p : source) points.push_back({std::lround(p.X), std::lround(p.Y)});
    auto region = CreatePolygonRgn(points.data(), count, WINDING);
    require(region != nullptr, "panel region");
    return region;
}

void merge(HRGN result, HRGN addition) {
    const auto status = CombineRgn(result, result, addition, RGN_OR);
    DeleteObject(addition);
    require(status != ERROR, "panel region union");
}

void fill(g::Graphics& canvas, const Path& path, Tint ink, unsigned alpha) {
    g::SolidBrush brush(color(ink, alpha));
    canvas.FillPath(&brush, &path.shape);
}
void stroke(g::Graphics& canvas, const Path& path, Tint ink, float width, unsigned alpha) {
    g::Pen pen(color(ink, alpha), width);
    pen.SetLineJoin(g::LineJoinRound);
    pen.SetLineCap(g::LineCapRound, g::LineCapRound, g::DashCapRound);
    canvas.DrawPath(&pen, &path.shape);
}
void wash(g::Graphics& canvas, const Path& path, Tint top, Tint bottom, float y, float height) {
    g::LinearGradientBrush brush(g::PointF(0, y), g::PointF(0, y + height), color(top), color(bottom));
    canvas.FillPath(&brush, &path.shape);
}
void dot(g::Graphics& canvas, float x, float y, float rx, float ry, Tint ink, unsigned alpha) {
    g::SolidBrush brush(color(ink, alpha));
    canvas.FillEllipse(&brush, x - rx, y - ry, rx * 2, ry * 2);
}
void line(g::Graphics& canvas, Tint ink, float width, std::initializer_list<g::PointF> points,
          unsigned alpha) {
    g::Pen pen(color(ink, alpha), width);
    pen.SetLineJoin(g::LineJoinRound);
    pen.SetLineCap(g::LineCapRound, g::LineCapRound, g::DashCapRound);
    canvas.DrawLines(&pen, points.begin(), static_cast<int>(points.size()));
}

void moon(g::Graphics& canvas, float x, float y, float r) {
    const auto saved = canvas.Save();
    canvas.TranslateTransform(x, y);
    canvas.ScaleTransform(r / 16, r / 16);
    Path crescent(-1, -16);
    crescent.bend(-23, -14, -19, 17, 1, 16);
    crescent.bend(11, 16, 16, 8, 16, 1);
    crescent.bend(3, 9, -8, -3, -1, -16);
    crescent.close();
    wash(canvas, crescent, 0xfff395, 0xf09a2d, -17, 34);
    stroke(canvas, crescent, 0xe7932d, 1);
    Path glaze(-6, -11);
    glaze.bend(-12, -7, -14, 1, -9, 7);
    stroke(canvas, glaze, 0xffffff, 2);
    dot(canvas, -6, 10, 1.5f, 1.5f, 0xfffcc9);
    canvas.Restore(saved);
}

void star(g::Graphics& canvas, float x, float y, float r, Tint edge, Tint inside) {
    Path p(x + .14f * r, y - r);
    for (int i = 1; i < 10; ++i) {
        const float a = -1.43f + .62831853f * static_cast<float>(i);
        const float d = (i % 2 ? .56f : 1.f) * r;
        p.to(x + d * std::cos(a), y + d * std::sin(a));
    }
    p.close();
    wash(canvas, p, inside, 0xffb945, y - r - 1, r * 2 + 2);
    stroke(canvas, p, edge, 1.3f);
    dot(canvas, x - r * .23f, y - r * .24f, r * .16f, r * .1f, 0xffffff);
}

void glint(g::Graphics& canvas, float x, float y, float r, Tint ink) {
    spark(canvas, x, y, r, color(ink));
    dot(canvas, x - r * .8f, y - r * .87f, r * .16f, r * .16f, ink);
}

} // namespace pv::art
