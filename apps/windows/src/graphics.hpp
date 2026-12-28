#pragma once

#include "windows.hpp"

namespace pv {

// Owned DIBs only. The test encoder and UpdateLayeredWindow consume the same
// storage. There is no screen DC or readback from another window.
class Surface {
    HDC dc_ = CreateCompatibleDC(nullptr);
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ original_ = nullptr;
    Pixel* pixels_ = nullptr;
    int width_ = 0;
    int height_ = 0;

public:
    Surface() { require(dc_ != nullptr, "CreateCompatibleDC"); }
    Surface(int width, int height) : Surface() { resize(width, height); }
    Surface(const Surface&) = delete;
    Surface& operator=(const Surface&) = delete;
    ~Surface() {
        if (bitmap_) {
            SelectObject(dc_, original_);
            DeleteObject(bitmap_);
        }
        DeleteDC(dc_);
    }
    void resize(int width, int height) {
        if (width == width_ && height == height_) return;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bytes = nullptr;
        auto next = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &bytes, nullptr, 0);
        require(next && bytes, "CreateDIBSection");
        const auto previous = SelectObject(dc_, next);
        if (bitmap_) DeleteObject(bitmap_);
        else original_ = previous;
        bitmap_ = next;
        pixels_ = static_cast<Pixel*>(bytes);
        width_ = width;
        height_ = height;
    }
    int width() const { return width_; }
    int height() const { return height_; }
    HDC dc() const { return dc_; }
    Pixel* pixels() const { return pixels_; }
    g::Bitmap image() const {
        return g::Bitmap(width_, height_, width_ * 4, PixelFormat32bppPARGB,
                         reinterpret_cast<BYTE*>(pixels_));
    }
    void present(HWND window, Point origin) const {
        POINT target{origin.x, origin.y}, source{};
        SIZE size{width_, height_};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        require(UpdateLayeredWindow(window, nullptr, &target, &size, dc_, &source, 0,
                                    &blend, ULW_ALPHA) != FALSE, "UpdateLayeredWindow");
    }
};

struct Assets {
    Atlas atlas;
    std::unique_ptr<g::Bitmap> portrait;
    HICON icon = nullptr;
    std::wstring displayName, defaultName, welcome, help;
    unsigned welcomeBubble = 0;
    Assets(Core& core, const fs::path& folder);
    ~Assets() {
        if (icon) DestroyIcon(icon);
    }
};

inline void quality(g::Graphics& graphics) {
    graphics.SetSmoothingMode(g::SmoothingModeAntiAlias);
    graphics.SetInterpolationMode(g::InterpolationModeHighQualityBicubic);
    graphics.SetPixelOffsetMode(g::PixelOffsetModeHighQuality);
}

void spark(g::Graphics& graphics, float cx, float cy, float radius, g::Color color);
void heart(g::Graphics& graphics, float cx, float cy, float radius, g::Color color);
void drawFeedback(Surface& surface, double phase);
void drawPortrait(g::Graphics& graphics, g::Bitmap& portrait, float x, float y, float size);

} // namespace pv
