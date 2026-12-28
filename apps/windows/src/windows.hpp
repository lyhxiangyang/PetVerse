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
    Area bounds{};
};

WindowSnapshot desktopWindows(const Monitor& screen);
Foreground foregroundWindow(const Monitor& screen);

inline Area pixelsOf(RECT rect) {
    return {static_cast<int>(rect.left), static_cast<int>(rect.top),
            static_cast<int>(rect.right), static_cast<int>(rect.bottom)};
}

inline std::optional<Monitor> screenNear(Point p) {
    auto monitor = MonitorFromPoint({p.x, p.y}, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!monitor || !GetMonitorInfoW(monitor, &info) ||
        info.rcWork.right <= info.rcWork.left || info.rcWork.bottom <= info.rcWork.top) return {};
    UINT x = 96, y = 96;
    if (FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y)) || !x) x = 96;
    return Monitor{monitor, pixelsOf(info.rcWork), {x}, pixelsOf(info.rcMonitor)};
}

inline Calendar systemCalendar() {
    FILETIME utc{};
    GetSystemTimeAsFileTime(&utc);
    const auto ticks = (static_cast<std::uint64_t>(utc.dwHighDateTime) << 32) | utc.dwLowDateTime;
    TIME_ZONE_INFORMATION zone{};
    const auto mode = GetTimeZoneInformation(&zone);
    const auto bias = mode == TIME_ZONE_ID_INVALID ? 0L : zone.Bias +
                      (mode == TIME_ZONE_ID_DAYLIGHT ? zone.DaylightBias :
                       mode == TIME_ZONE_ID_STANDARD ? zone.StandardBias : 0L);
    return {static_cast<std::int64_t>(ticks / 10000) - 11644473600000LL,
            static_cast<std::int32_t>(std::clamp(-bias, -720L, 840L)),
            mode != TIME_ZONE_ID_INVALID && -bias >= -720 && -bias <= 840};
}

inline Point clientToScreen(HWND hwnd, LPARAM lp) {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ClientToScreen(hwnd, &p);
    return {static_cast<int>(p.x), static_cast<int>(p.y)};
}

static_assert(sizeof(void*) == 8 && sizeof(PvFrame) == 56, "PetVerse requires the 64-bit v1 ABI");
static_assert(sizeof(PvWindow) == 40, "unexpected window ABI");

static_assert(sizeof(PvPackInfo) == 104 && sizeof(PvFrameEx) == 72, "unexpected pack ABI");
static_assert(offsetof(PvFrameEx, physical) == 56 && offsetof(PvFrameEx, zone_set) == 68);
static_assert(sizeof(PvLifeSnapshot) == 48 && offsetof(PvLifeSnapshot, mood) == 16 &&
              offsetof(PvLifeSnapshot, flags) == 36 && offsetof(PvLifeSnapshot, reward_left_ms) == 44);
static_assert(sizeof(PvProactiveInput) == 32 && offsetof(PvProactiveInput, idle) == 24);
static_assert(sizeof(PvProactiveState) == 56 && offsetof(PvProactiveState, phase) == 20 &&
              offsetof(PvProactiveState, interval_ms) == 48);
static_assert(sizeof(PvProactiveExample) == 12 && offsetof(PvProactiveExample, kind) == 8);

struct Speech {
    std::wstring text;
    unsigned bubble;
};

class Core {
    struct Free {
        void operator()(HMODULE module) const { FreeLibrary(module); }
    };
    std::unique_ptr<std::remove_pointer_t<HMODULE>, Free> dll_;
    template <typename F> F bind(const char* symbol) {
        FARPROC proc = GetProcAddress(dll_.get(), symbol);
        if (!proc) throw std::runtime_error(std::string("pet_core.dll ABI mismatch, missing ") + symbol);
        static_assert(sizeof(F) == sizeof(proc));
        F entry;
        std::memcpy(&entry, &proc, sizeof(entry));
        return entry;
    }

    // Use the official declarations for calling convention and parameter types.
    decltype(&pv_pack_create) create_ = bind<decltype(&pv_pack_create)>("pv_pack_create");
    decltype(&pv_pack_close) freePack_ = bind<decltype(&pv_pack_close)>("pv_pack_close");
    decltype(&pv_pack_uses_tile) used_ = bind<decltype(&pv_pack_uses_tile)>("pv_pack_uses_tile");
    decltype(&pv_pack_text) text_ = bind<decltype(&pv_pack_text)>("pv_pack_text");
    decltype(&pv_open_pack) open_ = bind<decltype(&pv_open_pack)>("pv_open_pack");
    decltype(&pv_life_sync) sync_ = bind<decltype(&pv_life_sync)>("pv_life_sync");
    decltype(&pv_life_snapshot) snapshot_ = bind<decltype(&pv_life_snapshot)>("pv_life_snapshot");
    decltype(&pv_perform) perform_ = bind<decltype(&pv_perform)>("pv_perform");
    decltype(&pv_probe_touch) probe_ = bind<decltype(&pv_probe_touch)>("pv_probe_touch");
    decltype(&pv_commit_touch) commit_ = bind<decltype(&pv_commit_touch)>("pv_commit_touch");
    decltype(&pv_cancel_touch) cancel_ = bind<decltype(&pv_cancel_touch)>("pv_cancel_touch");
    decltype(&pv_close) close_ = bind<decltype(&pv_close)>("pv_close");
    decltype(&pv_adopt) adopt_ = bind<decltype(&pv_adopt)>("pv_adopt");
    decltype(&pv_rename) rename_ = bind<decltype(&pv_rename)>("pv_rename");
    decltype(&pv_name) name_ = bind<decltype(&pv_name)>("pv_name");
    decltype(&pv_bounds) bounds_ = bind<decltype(&pv_bounds)>("pv_bounds");
    decltype(&pv_windows) windows_ = bind<decltype(&pv_windows)>("pv_windows");
    decltype(&pv_support) support_ = bind<decltype(&pv_support)>("pv_support");
    decltype(&pv_drag) drag_ = bind<decltype(&pv_drag)>("pv_drag");
    decltype(&pv_release) release_ = bind<decltype(&pv_release)>("pv_release");
    decltype(&pv_release_2d) release2d_ = bind<decltype(&pv_release_2d)>("pv_release_2d");
    decltype(&pv_event) event_ = bind<decltype(&pv_event)>("pv_event");
    decltype(&pv_pack_welcome_bubble) welcome_ =
        bind<decltype(&pv_pack_welcome_bubble)>("pv_pack_welcome_bubble");
    decltype(&pv_reply_ex) reply_ = bind<decltype(&pv_reply_ex)>("pv_reply_ex");
    decltype(&pv_step_ex) step_ = bind<decltype(&pv_step_ex)>("pv_step_ex");
    decltype(&pv_proactive_state) state_ = bind<decltype(&pv_proactive_state)>("pv_proactive_state");
    decltype(&pv_proactive_set) set_ = bind<decltype(&pv_proactive_set)>("pv_proactive_set");
    decltype(&pv_proactive_event) proEvent_ = bind<decltype(&pv_proactive_event)>("pv_proactive_event");
    decltype(&pv_proactive_text) line_ = bind<decltype(&pv_proactive_text)>("pv_proactive_text");
    decltype(&pv_proactive_preview) example_ = bind<decltype(&pv_proactive_preview)>("pv_proactive_preview");
    PvPack* pack_ = nullptr;
    PvPackInfo info_{};
    void* session_ = nullptr;
    bool transient_ = true;

    static HMODULE load(const fs::path& path) {
        auto dll = LoadLibraryExW(path.c_str(), nullptr,
                                  LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        require(dll != nullptr, "cannot load pet_core.dll");
        return dll;
    }

public:
    explicit Core(const fs::path& path) : dll_(load(path)) {
        (void)bind<decltype(&pv_reply)>("pv_reply");
        require(version() == 1 && bind<decltype(&pv_pack_api_version)>("pv_pack_api_version")() ==
                    PV_PACK_API_VERSION && lifeVersion() == PV_LIFE_API_VERSION &&
                    bind<decltype(&pv_proactive_api_version)>("pv_proactive_api_version")() ==
                    PV_PROACTIVE_API_VERSION, "pet_core.dll ABI mismatch");
    }
    unsigned version() { return bind<decltype(&pv_version)>("pv_version")(); }
    unsigned lifeVersion() { return bind<decltype(&pv_life_api_version)>("pv_life_api_version")(); }
    ~Core() {
        close();
        if (pack_) freePack_(pack_);
    }
    void configure(const std::vector<BYTE>& manifest) {
        char error[PV_PACK_ERROR_CAPACITY]{};
        require(!pack_, "pack already loaded");
        if (create_(manifest.data(), static_cast<uint32_t>(manifest.size()), &pack_, &info_,
                    error, sizeof(error)) != PV_PACK_OK)
            throw std::runtime_error(error);
        require(pack_ && info_.schema == PV_PACK_SCHEMA && info_.menu_count <= PV_PACK_MAX_MENU,
                "invalid pack result");
    }
    const PvPackInfo& info() const { return info_; }
    bool used(unsigned index) const { return used_(pack_, index) != 0; }
    std::wstring text(unsigned field, unsigned index = 0) const {
        char value[PV_PACK_TEXT_CAPACITY]{};
        const auto length = text_(pack_, field, index, value, sizeof(value));
        require(length && length < sizeof(value) && !value[length], "pv_pack_text");
        return wide(value, static_cast<int>(length));
    }
    void close() {
        if (session_) close_(std::exchange(session_, nullptr));
    }
    bool tryOpen(const fs::path& file) {
        close();
        transient_ = file == L":memory:";
        session_ = open_(utf8(file.wstring()).c_str(), pack_);
        return session_ != nullptr;
    }
    bool transient() const { return transient_; }
    void open(const fs::path& file) { require(tryOpen(file), "pv_open_pack"); }
    bool sync(Calendar clock, unsigned flags) {
        const auto result = sync_(session_, clock.unixMs, clock.offsetMin, flags);
        if (!clock.inRange()) {
            // The Life API invalidates the speech clock on bad host time.
            // Do not treat a bad observation as a valid wall-clock anchor.
            require(result == PV_PACK_INVALID_ARG, "invalid calendar accepted");
            return false;
        }
        require(result == PV_PACK_OK || result == PV_LIFE_STORAGE, "pv_life_sync");
        return result == PV_PACK_OK;
    }
    PvLifeSnapshot life() const {
        PvLifeSnapshot result{};
        if (snapshot_(session_, &result) != PV_PACK_OK) return {};
        return result;
    }
    PvProactiveState proactive() const {
        PvProactiveState state{};
        return state_(session_, &state) == PV_PACK_OK ? state : PvProactiveState{};
    }
    int configureSpeech(unsigned options) { return set_(session_, options); }
    int notify(PvProactiveInput input, PvProactiveState& state) {
        const int result = proEvent_(session_, &input, &state);
        if (result != PV_PACK_OK) state = proactive();
        return result;
    }
    std::wstring line(unsigned number, unsigned field) const {
        char buffer[PV_PRO_TEXT_CAPACITY]{};
        const auto n = line_(session_, number, field, buffer, sizeof(buffer));
        if (!n || n >= sizeof(buffer) || buffer[n]) return {};
        return wide(buffer, static_cast<int>(n));
    }
    PvProactiveExample example(unsigned bubble, unsigned number = 0) const {
        PvProactiveExample info{};
        return example_(session_, bubble, number, &info) == PV_PACK_OK ? info : PvProactiveExample{};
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
    unsigned welcomeBubble() const {
        const auto bubble = welcome_(pack_);
        require(bubble >= PV_BUBBLE_CLOUD && bubble <= PV_BUBBLE_MIST, "pv_pack_welcome_bubble");
        return bubble;
    }
    Speech reply(unsigned category) {
        char text[512]{};
        std::uint32_t bubble = 0;
        const auto n = reply_(session_, category, text, sizeof(text), &bubble);
        require(n > 0 && n < sizeof(text) && !text[n] &&
                bubble >= PV_BUBBLE_CLOUD && bubble <= PV_BUBBLE_MIST, "pv_reply_ex");
        return {wide(text, static_cast<int>(n)), bubble};
    }
    void bounds(const Monitor& screen) {
        auto s = screen.scale;
        auto area = screen.work;
        bounds_(session_, s.points(area.left), s.points(area.top),
                s.points(area.right), s.points(area.bottom));
    }
    void windows(const WindowSnapshot& list) { windows_(session_, list.data(), list.count()); }
    std::uint64_t support() const { return support_(session_); }
    bool perform(unsigned index) { return perform_(session_, index) == PV_PACK_OK; }
    Ticket probe(const Frame& f, Point local, int side) {
        if (!f.has(PV_FLAG_TAPPABLE) || local.x < 0 || local.y < 0 ||
            local.x >= side || local.y >= side) return 0;
        const auto shown = f.displayed();
        return probe_(session_, &shown, (local.x + .5) / side, (local.y + .5) / side);
    }
    int commit(Ticket ticket) { return commit_(session_, ticket); }
    void cancel(Ticket ticket) { if (ticket) cancel_(session_, ticket); }
    friend struct SelfTest; // The legacy pointer stubs are exercised only in the ABI test.
    void event(Command cmd) { event_(session_, id(cmd)); }
    void drag(double x, double y) { drag_(session_, x, y); }
    void release(Vector velocity) { release2d_(session_, velocity.x, velocity.y); }
    void cancelDrag() { release_(session_, 0); } // No edge attachment after capture loss.
    Frame step(Time delta = 0) {
        PvFrameEx result{};
        require(step_(session_, delta, &result) == PV_PACK_OK, "pv_step_ex");
        Frame frame(result);
        require(frame.valid(info_), "invalid pack frame");
        return frame;
    }
};
} // namespace pv
