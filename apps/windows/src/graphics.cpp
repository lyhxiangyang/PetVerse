#include "graphics.hpp"
#include <fstream>

namespace pv {

namespace {
void checkManifest(const fs::path& path) {
    const auto module = GetModuleHandleW(nullptr);
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(2), RT_RCDATA);
    require(resource != nullptr, "missing embedded starmoon manifest");
    const auto size = SizeofResource(module, resource);
    const auto* data = static_cast<const BYTE*>(LockResource(LoadResource(module, resource)));
    // 清单原文紧接完整的 cellMap，前缀也包括最后一行的过渡格。
    require(data && size > tileCount, "invalid embedded starmoon manifest");
    for (unsigned i = 0; i < tileCount; ++i)
        require(data[i] < physicalTiles && data[i] == pv_physical_tile(i), "starmoon cellMap mismatch");

    // 只读取构建时校验过的清单长度，拒绝截断、多余字节或其他版本的图集。
    std::ifstream input(path, std::ios::binary);
    std::vector<char> bytes(size - tileCount);
    require(input.read(bytes.data(), static_cast<std::streamsize>(bytes.size())) &&
                input.peek() == std::char_traits<char>::eof() &&
                !std::memcmp(bytes.data(), data + tileCount, bytes.size()), "invalid starmoon/manifest.json");
}
} // namespace

Assets::Assets(const fs::path& folder) {
    checkManifest(folder / L"manifest.json");
    portrait.reset(g::Bitmap::FromFile((folder / L"portrait.png").c_str()));
    require(portrait && portrait->GetLastStatus() == g::Ok && portrait->GetWidth() > 0 &&
                portrait->GetHeight() > 0 && portrait->GetWidth() <= 4096 &&
                portrait->GetHeight() <= 4096, "invalid starmoon/portrait.png");
    g::Bitmap sheet((folder / L"atlas.png").c_str());
    require(sheet.GetLastStatus() == g::Ok && sheet.GetWidth() == columns * cell &&
                sheet.GetHeight() == rows * cell, "invalid starmoon/atlas.png");
    g::BitmapData data{};
    g::Rect rect(0, 0, columns * cell, rows * cell);
    require(sheet.LockBits(&rect, g::ImageLockModeRead, PixelFormat32bppPARGB, &data) == g::Ok,
            "atlas LockBits");
    try {
        atlas.decode(static_cast<const Pixel*>(data.Scan0), data.Stride / static_cast<int>(sizeof(Pixel)));
    } catch (...) {
        sheet.UnlockBits(&data);
        throw;
    }
    sheet.UnlockBits(&data);
    g::Bitmap badge(48, 48, PixelFormat32bppPARGB);
    {
        g::Graphics graphics(&badge);
        quality(graphics);
        graphics.Clear(g::Color(0, 0, 0, 0));
        drawPortrait(graphics, *portrait, 0, 0, 48);
    }
    badge.GetHICON(&icon);
}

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

void drawFeedback(Surface& surface, double phase) {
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
    heart(graphics, x, y, r + 1.25f, g::Color(alpha, 255, 246, 243));
    heart(graphics, x, y, r, g::Color(alpha, 245, 100, 143));
    spark(graphics, 34 - 6 * t, y + 5, r + .6f, g::Color(alpha, 255, 249, 226));
    spark(graphics, 34 - 6 * t, y + 5, r - .7f, g::Color(alpha, 255, 183, 42));
    spark(graphics, 63 + 9 * t, y + 10, r - 1.3f, g::Color(alpha, 255, 218, 109));
}

} // namespace pv
