#pragma once

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define NOMINMAX
#include <algorithm>
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <objidl.h>
// Some versions of the Windows SDK still use unqualified min/max in GDI+.
using std::max;
using std::min;
#include <gdiplus.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "desktop.hpp"
#include "sprite.hpp"

namespace pv {
namespace fs = std::filesystem;
namespace g = Gdiplus;

inline void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

inline std::string utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const auto length = static_cast<int>(text.size());
    const int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), length,
                                      nullptr, 0, nullptr, nullptr);
    require(n > 0, "invalid UTF-16");
    std::string result(n, '\0');
    require(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), length,
                                result.data(), n, nullptr, nullptr) == n, "UTF-8 conversion");
    return result;
}

inline std::wstring wide(const char* text, int bytes) {
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, bytes, nullptr, 0);
    require(n > 0, "invalid UTF-8");
    std::wstring result(n, L'\0');
    require(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, bytes, result.data(), n) == n,
            "UTF-16 conversion");
    return result;
}

inline fs::path executableDir() {
    std::wstring path(32768, L'\0');
    const DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    require(n > 0 && n < path.size(), "executable path");
    path.resize(n);
    return fs::path(path).parent_path();
}

struct Monitor {
    HMONITOR id{};
    Area work{};
    Scale scale{};
};

WindowSnapshot desktopWindows(const Monitor& screen);

inline Monitor monitorAt(Point p = {0, 0}) {
    auto monitor = MonitorFromPoint({p.x, p.y}, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    require(GetMonitorInfoW(monitor, &info) != FALSE, "monitor work area");
    UINT x = 96, y = 96;
    if (FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y)) || !x) x = 96;
    auto r = info.rcWork;
    return {monitor, {static_cast<int>(r.left), static_cast<int>(r.top),
                      static_cast<int>(r.right), static_cast<int>(r.bottom)}, {x}};
}

inline Point clientToScreen(HWND hwnd, LPARAM lp) {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ClientToScreen(hwnd, &p);
    return {static_cast<int>(p.x), static_cast<int>(p.y)};
}

static_assert(sizeof(void*) == 8 && sizeof(PvFrame) == 56, "PetVerse requires the 64-bit v1 ABI");
static_assert(sizeof(PvWindow) == 40, "unexpected window ABI");

class Core {
    struct Free {
        void operator()(HMODULE module) const { FreeLibrary(module); }
    };
    std::unique_ptr<std::remove_pointer_t<HMODULE>, Free> dll_;
    template <typename F> F bind(const char* symbol) {
        FARPROC proc = GetProcAddress(dll_.get(), symbol);
        require(proc != nullptr, symbol);
        static_assert(sizeof(F) == sizeof(proc));
        F entry;
        std::memcpy(&entry, &proc, sizeof(entry));
        return entry;
    }

    // Use the official declarations for calling convention and parameter types.
    decltype(&pv_open) open_ = bind<decltype(&pv_open)>("pv_open");
    decltype(&pv_close) close_ = bind<decltype(&pv_close)>("pv_close");
    decltype(&pv_adopt) adopt_ = bind<decltype(&pv_adopt)>("pv_adopt");
    decltype(&pv_rename) rename_ = bind<decltype(&pv_rename)>("pv_rename");
    decltype(&pv_name) name_ = bind<decltype(&pv_name)>("pv_name");
    decltype(&pv_bounds) bounds_ = bind<decltype(&pv_bounds)>("pv_bounds");
    decltype(&pv_windows) windows_ = bind<decltype(&pv_windows)>("pv_windows");
    decltype(&pv_support) support_ = bind<decltype(&pv_support)>("pv_support");
    decltype(&pv_pointer) pointer_ = bind<decltype(&pv_pointer)>("pv_pointer");
    decltype(&pv_pointer_delay) pointerDelay_ = bind<decltype(&pv_pointer_delay)>("pv_pointer_delay");
    decltype(&pv_drag) drag_ = bind<decltype(&pv_drag)>("pv_drag");
    decltype(&pv_release) release_ = bind<decltype(&pv_release)>("pv_release");
    decltype(&pv_release_2d) release2d_ = bind<decltype(&pv_release_2d)>("pv_release_2d");
    decltype(&pv_event) event_ = bind<decltype(&pv_event)>("pv_event");
    decltype(&pv_reply) reply_ = bind<decltype(&pv_reply)>("pv_reply");
    decltype(&pv_step) step_ = bind<decltype(&pv_step)>("pv_step");
    void* session_ = nullptr;

    static HMODULE load(const fs::path& path) {
        auto dll = LoadLibraryExW(path.c_str(), nullptr,
                                  LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        require(dll != nullptr, "cannot load pet_core.dll");
        return dll;
    }

public:
    explicit Core(const fs::path& path) : dll_(load(path)) {
        require(version() == 1, "pet_core.dll ABI mismatch");
    }
    unsigned version() { return bind<decltype(&pv_version)>("pv_version")(); }
    ~Core() { close(); }
    void close() {
        if (session_) close_(std::exchange(session_, nullptr));
    }
    void open(const fs::path& file) {
        close();
        session_ = open_(utf8(file.wstring()).c_str());
        require(session_ != nullptr, "pv_open");
    }
    bool namePet(bool rename, const std::wstring& name) {
        return (rename ? rename_ : adopt_)(session_, utf8(name).c_str()) == 0;
    }
    std::wstring name() const {
        char text[512]{};
        const auto n = name_(session_, text, sizeof(text));
        require(n > 0 && n < sizeof(text) && !text[n], "pv_name");
        return wide(text, static_cast<int>(n));
    }
    std::wstring reply(unsigned category) {
        char text[512]{};
        const auto n = reply_(session_, category, text, sizeof(text));
        require(n > 0 && n < sizeof(text) && !text[n], "pv_reply");
        return wide(text, static_cast<int>(n));
    }
    void bounds(const Monitor& screen) {
        auto s = screen.scale;
        auto area = screen.work;
        bounds_(session_, s.points(area.left), s.points(area.top),
                s.points(area.right), s.points(area.bottom));
    }
    void windows(const WindowSnapshot& list) { windows_(session_, list.data(), list.count()); }
    std::uint64_t support() const { return support_(session_); }
    Time pointerDelay() const { return pointerDelay_(session_); }
    void pointer(PointerSample p) {
        pointer_(session_, p.point.x, p.point.y, static_cast<std::uint32_t>(p.kind));
    }
    void event(Command cmd) { event_(session_, id(cmd)); }
    void drag(double x, double y) { drag_(session_, x, y); }
    void release(Vector velocity) { release2d_(session_, velocity.x, velocity.y); }
    void cancelDrag() { release_(session_, 0); } // No edge attachment after capture loss.
    PvFrame step(Time delta = 0) {
        PvFrame frame{};
        require(step_(session_, delta, &frame) == 0, "pv_step");
        require(validPose(frame) && std::isfinite(frame.x) && std::isfinite(frame.y) &&
                    (frame.size == 96 || frame.size == 104), "invalid frame");
        return frame;
    }
};
} // namespace pv
