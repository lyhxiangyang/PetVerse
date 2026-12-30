#pragma once

#include "windows.hpp"
#include <deque>
#include <tuple>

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
    bool tryPresent(HWND window, Point origin) const {
        POINT target{origin.x, origin.y}, source{};
        SIZE size{width_, height_};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        return UpdateLayeredWindow(window, nullptr, &target, &size, dc_, &source, 0,
                                   &blend, ULW_ALPHA) != FALSE;
    }
    void present(HWND window, Point origin) const {
        require(tryPresent(window, origin), "UpdateLayeredWindow");
    }
};

// Shared only within one immutable asset set. Keep text, names, condition,
// IDs, live button states, and input stamps out of these pixel caches.
template<class Key>
class PixelCache {
    struct Entry {
        Key key;
        std::vector<Pixel> data;
    };
    std::deque<Entry> entries_;
    size_t used_ = 0;
    static constexpr size_t limit = 8 * 1024 * 1024 / sizeof(Pixel);
public:
    template<class Paint>
    void draw(Surface& target, const Key& key, Paint paint) {
        const auto count = static_cast<size_t>(target.width()) * target.height();
        for (const auto& entry : entries_) {
            if (entry.key != key) continue;
            require(entry.data.size() == count, "cached bitmap dimensions");
            GdiFlush();
            std::copy_n(entry.data.data(), count, target.pixels());
            return;
        }
        paint();
        if (count > limit) return;
        while (used_ + count > limit) {
            used_ -= entries_.front().data.size();
            entries_.pop_front();
        }
        GdiFlush();
        entries_.push_back({key, std::vector<Pixel>(target.pixels(), target.pixels() + count)});
        used_ += count;
    }
};

// The chooser needs two verified portraits, but no atlas or session.
struct Portrait {
    std::unique_ptr<g::Bitmap> portrait;
    std::wstring displayName, defaultName;
    void load(Core& core, const fs::path& folder, const char* expectedId, Atlas* tiles = nullptr);
};

// Only advertise the independent abilities actually confirmed by ENABLE.
// The same sentences are used by the painted book and its accessible name.
struct PlayTips {
    unsigned enabled = 0;
    bool bubble() const { return (enabled & PV_COMPANION_BUBBLE) != 0; }
    bool rhythm() const { return (enabled & PV_COMPANION_RHYTHM) != 0; }
    bool travel() const { return (enabled & PV_COMPANION_CROSS) != 0; }
    static constexpr auto lift = L"碰泡泡帮它托起。";
    static constexpr auto watch = L"看它敲完，轻点一下，";
    static constexpr auto beat = L"再在亮圈里敲三下。";
    static constexpr auto jump = L"它会自己跳到邻窗";
    static constexpr auto stay = L"起跳前摸摸就留下";
    static constexpr auto grab = L"跳起后还能拖住它";

    std::wstring text() const {
        std::wstring result;
        if (bubble()) result += lift;
        if (rhythm()) result.append(watch).append(beat);
        if (travel()) result.append(jump).append(L"。").append(stay).append(L"。").append(grab).append(L"。");
        return result;
    }
};

struct Assets : Portrait {
    PixelCache<std::tuple<int, unsigned, bool, bool>> sprites;
    PixelCache<std::tuple<unsigned, unsigned, int, int, bool, int, bool>> balloons;
    Atlas atlas;
    HICON icon = nullptr;
    std::wstring welcome, help, compact;
    PlayTips tips;
    unsigned checkedDpi = 0;
    bool bodySupported = false;
    std::array<std::wstring, 3> choices{};
    void loadSpeech(const Core& core);
    unsigned welcomeBubble = 0;
    bool canPat = false, catchesLedges = false, previewExamples = false;
    bool visitsWindows = false, crossesWindows = false, blowsBubbles = false;
    Assets(Core& core, const fs::path& folder, const char* expectedId = nullptr);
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
void drawFeedback(Surface& surface, double phase, int effect);
void drawPortrait(g::Graphics& graphics, g::Bitmap& portrait, float x, float y, float size);

} // namespace pv
