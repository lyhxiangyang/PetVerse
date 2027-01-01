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
#ifndef NOMINMAX
#define NOMINMAX
#endif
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

#include "surroundings.hpp"
#include "chain_geometry.hpp"
#include "blow_geometry.hpp"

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

WindowSnapshot desktopWindows(const Monitor& screen, Foreground& cover, DeskSurvey* survey = nullptr);
Foreground foregroundWindow(const Monitor& screen, bool forScene = false);

// Lock notifications describe transitions. A process may start on an
// already inactive desktop, before it has a window to receive them.
inline bool inputDesktopActive() {
    BOOL input = FALSE;
    DWORD length = 0;
    return GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_IO,
                                     &input, sizeof(input), &length) && input;
}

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

static_assert(sizeof(void*) == 8 && sizeof(PvFrame) == 56, "PetVerse requires the 64-bit v2 ABI");
static_assert(sizeof(PvWindow) == 40, "unexpected window ABI");

static_assert(sizeof(PvPackInfo) == 104, "unexpected pack ABI");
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
    decltype(&pv_pack_is_bundled) bundled_ = bind<decltype(&pv_pack_is_bundled)>("pv_pack_is_bundled");
    decltype(&pv_pack_close) freePack_ = bind<decltype(&pv_pack_close)>("pv_pack_close");
    decltype(&pv_pack_uses_tile) used_ = bind<decltype(&pv_pack_uses_tile)>("pv_pack_uses_tile");
    decltype(&pv_pack_text) text_ = bind<decltype(&pv_pack_text)>("pv_pack_text");
    decltype(&pv_pack_capability) ability_ = bind<decltype(&pv_pack_capability)>("pv_pack_capability");
    decltype(&pv_open_pack_ex) open_ = bind<decltype(&pv_open_pack_ex)>("pv_open_pack_ex");
    decltype(&pv_identity) who_ = bind<decltype(&pv_identity)>("pv_identity");
    decltype(&pv_local_identity) probeIdentity_ = bind<decltype(&pv_local_identity)>("pv_local_identity");
    decltype(&pv_list_instances) list_ = bind<decltype(&pv_list_instances)>("pv_list_instances");
    decltype(&pv_adopt_new) another_ = bind<decltype(&pv_adopt_new)>("pv_adopt_new");
    decltype(&pv_select_instance) select_ = bind<decltype(&pv_select_instance)>("pv_select_instance");
    decltype(&pv_probe_intent) intent_ = bind<decltype(&pv_probe_intent)>("pv_probe_intent");
    decltype(&pv_life_sync) sync_ = bind<decltype(&pv_life_sync)>("pv_life_sync");
    decltype(&pv_life_snapshot) snapshot_ = bind<decltype(&pv_life_snapshot)>("pv_life_snapshot");
    decltype(&pv_perform) perform_ = bind<decltype(&pv_perform)>("pv_perform");
    decltype(&pv_probe_touch_v2) probe_ = bind<decltype(&pv_probe_touch_v2)>("pv_probe_touch_v2");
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
    decltype(&pv_cancel_drag) cancelDrag_ = bind<decltype(&pv_cancel_drag)>("pv_cancel_drag");
    decltype(&pv_release_2d) release2d_ = bind<decltype(&pv_release_2d)>("pv_release_2d");
    decltype(&pv_command) event_ = bind<decltype(&pv_command)>("pv_command");
    decltype(&pv_speech_text) speech_ = bind<decltype(&pv_speech_text)>("pv_speech_text");
    decltype(&pv_reply_ex) reply_ = bind<decltype(&pv_reply_ex)>("pv_reply_ex");
    decltype(&pv_step_v2) step_ = bind<decltype(&pv_step_v2)>("pv_step_v2");
    decltype(&pv_proactive_state) state_ = bind<decltype(&pv_proactive_state)>("pv_proactive_state");
    decltype(&pv_proactive_set) set_ = bind<decltype(&pv_proactive_set)>("pv_proactive_set");
    decltype(&pv_proactive_event) proEvent_ = bind<decltype(&pv_proactive_event)>("pv_proactive_event");
    decltype(&pv_proactive_text) line_ = bind<decltype(&pv_proactive_text)>("pv_proactive_text");
    decltype(&pv_proactive_preview) example_ = bind<decltype(&pv_proactive_preview)>("pv_proactive_preview");
    decltype(&pv_bubble) bubble_ = bind<decltype(&pv_bubble)>("pv_bubble");
    decltype(&pv_echo) echo_ = bind<decltype(&pv_echo)>("pv_echo");
    decltype(&pv_play_reset) reset_ = bind<decltype(&pv_play_reset)>("pv_play_reset");
    decltype(&pv_roam_scene) scene_ = bind<decltype(&pv_roam_scene)>("pv_roam_scene");
    decltype(&pv_ledge) ledge_ = bind<decltype(&pv_ledge)>("pv_ledge");
    decltype(&pv_ledge_pair) pair_ = bind<decltype(&pv_ledge_pair)>("pv_ledge_pair");
    decltype(&pv_chain) chain_ = bind<decltype(&pv_chain)>("pv_chain");
    decltype(&pv_companion) companion_ = bind<decltype(&pv_companion)>("pv_companion");
    decltype(&pv_desktop) desktop_ = bind<decltype(&pv_desktop)>("pv_desktop");
    decltype(&pv_desktop_text) deskText_ = bind<decltype(&pv_desktop_text)>("pv_desktop_text");
    std::vector<unsigned> baseCells_;
    PvPack* pack_ = nullptr;
    PvPackInfo info_{};
    ChainGeometry chainGeometry_;
    BlowGeometry blowGeometry_;
    void* session_ = nullptr;
    unsigned mode_ = 0;
    bool transient_ = true;

    static HMODULE load(const fs::path& path) {
        auto dll = LoadLibraryExW(path.c_str(), nullptr,
                                  LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        require(dll != nullptr, "cannot load pet_core.dll");
        return dll;
    }

public:
    explicit Core(const fs::path& path) : dll_(load(path)) {
        require(version() == PV_ABI_VERSION && bind<decltype(&pv_pack_api_version)>("pv_pack_api_version")() ==
                    PV_PACK_API_VERSION && lifeVersion() == PV_LIFE_API_VERSION &&
                    bind<decltype(&pv_proactive_api_version)>("pv_proactive_api_version")() ==
                    PV_PROACTIVE_API_VERSION && echoVersion() == PV_ECHO_API_VERSION &&
                    ledgeVersion() == PV_LEDGE_API_VERSION && chainVersion() == PV_CHAIN_API_VERSION &&
                    bubbleVersion() == PV_BUBBLE_API_VERSION &&
                    companionVersion() == PV_COMPANION_API_VERSION &&
                    desktopVersion() == PV_DESKTOP_API_VERSION, "pet_core.dll ABI mismatch");
    }
    unsigned version() { return bind<decltype(&pv_version)>("pv_version")(); }
    unsigned lifeVersion() { return bind<decltype(&pv_life_api_version)>("pv_life_api_version")(); }
    unsigned bubbleVersion() { return bind<decltype(&pv_bubble_api_version)>("pv_bubble_api_version")(); }
    int bubble(Epoch epoch, Ticket token, unsigned round, unsigned op, PvBubbleState& state) const {
        return bubble_(session_, epoch, token, round, op, &state);
    }
    unsigned desktopVersion() {
        return bind<decltype(&pv_desktop_api_version)>("pv_desktop_api_version")();
    }
    int desktop(Epoch epoch, unsigned op, const PvDesktopInput* input,
                const WindowSnapshot* windows, PvDesktopState& out) const {
        return desktop_(session_, epoch, op, input, windows ? windows->data() : nullptr,
                        windows ? windows->count() : 0, &out);
    }
    std::wstring deskText(Epoch epoch, Ticket token, unsigned field, unsigned index = 0) const {
        char buffer[PV_DESK_TEXT_CAPACITY]{};
        const auto n = deskText_(session_, epoch, token, field, index, buffer, sizeof(buffer));
        if (!n || n >= sizeof(buffer) || buffer[n] || std::memchr(buffer, 0, n)) return {};
        return wide(buffer, static_cast<int>(n));
    }
    unsigned companionVersion() {
        return bind<decltype(&pv_companion_api_version)>("pv_companion_api_version")();
    }
    int companion(Epoch epoch, Ticket token, unsigned op, unsigned arg, const PvFrameEx* shown,
                  double u, double v, PvCompanionState& out) const {
        return companion_(session_, epoch, token, op, arg, shown, u, v, &out);
    }
    const std::vector<unsigned>& baseCells() const { return baseCells_; }
    unsigned echoVersion() { return bind<decltype(&pv_echo_api_version)>("pv_echo_api_version")(); }
    unsigned ledgeVersion() { return bind<decltype(&pv_ledge_api_version)>("pv_ledge_api_version")(); }
    unsigned chainVersion() { return bind<decltype(&pv_chain_api_version)>("pv_chain_api_version")(); }
    int chain(Epoch epoch, Ticket token, unsigned op, const PvFrameEx* displayed, PvChainState& state) {
        return chain_(session_, epoch, token, op, displayed, &state);
    }
    int ledgePair(unsigned event, unsigned* cells) const { return pair_(pack_, event, cells); }
    int ledge(Epoch epoch, Ticket token, unsigned op, const WindowSnapshot* list, PvLedgeState& out) {
        return ledge_(session_, epoch, token, op, list ? list->data() : nullptr, list ? list->count() : 0, &out);
    }
    ~Core() {
        close();
        if (pack_) freePack_(pack_);
    }
    void configure(const fs::path& file);
    bool bundled() const { return bundled_(pack_) == 1; }
    int localIdentity(const fs::path& file, PvIdentity& value) const {
        return probeIdentity_(utf8(file.wstring()).c_str(), &value);
    }
    bool multi() const { return mode_ == PV_OPEN_LOCAL; }
    unsigned mode() const { return mode_; }
    const BlowGeometry& blowGeometry() const { return blowGeometry_; }
    const ChainGeometry& chainGeometry() const { return chainGeometry_; }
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
        mode_ = 0;
    }
    int openStatus(const fs::path& file, unsigned mode = PV_OPEN_LOCAL) {
        close();
        transient_ = file == L":memory:";
        const auto status = open_(utf8(file.wstring()).c_str(), pack_, mode, &session_);
        if (status == PV_PACK_OK && session_) mode_ = mode;
        return status;
    }
    bool transient() const { return transient_; }
    void open(const fs::path& file, unsigned mode = PV_OPEN_LOCAL) {
        require(openStatus(file, mode) == PV_PACK_OK && session_, "pv_open_pack_ex");
    }
    PvIdentity identity() const {
        PvIdentity value{};
        require(who_(session_, &value) == PV_PACK_OK, "pv_identity");
        return value;
    }
    std::vector<PvInstanceRow> companions() const {
        std::uint32_t count = 0;
        if (list_(session_, nullptr, 0, &count) != PV_PACK_OK || !count) return {};
        std::vector<PvInstanceRow> rows(count);
        if (list_(session_, rows.data(), count, &count) != PV_PACK_OK) return {};
        rows.resize(count);
        return rows;
    }
    int select(Epoch epoch, const char* instance) {
        return select_(session_, epoch, pack_, instance);
    }
    int another(Epoch epoch, const std::wstring& name) {
        return another_(session_, epoch, pack_, utf8(name).c_str());
    }
    unsigned capability(unsigned event) const {
        unsigned kind = 0;
        require(ability_(pack_, event, &kind) == PV_PACK_OK, "pv_pack_capability");
        return kind;
    }
    bool supports(unsigned event) const {
        const auto kind = capability(event);
        return kind == PV_CAP_DIRECT || kind == PV_CAP_DEFAULT;
    }
    Speech speech(unsigned field, unsigned index = 0) const {
        char buffer[PV_SPEECH_TEXT_CAPACITY]{};
        unsigned bubble = 0;
        const auto n = speech_(session_, field, index, buffer, sizeof(buffer), &bubble);
        require(n && n < sizeof(buffer) && !buffer[n] && (field == PV_SPEECH_WELCOME ?
                bubble >= PV_BUBBLE_CLOUD && bubble <= PV_BUBBLE_MIST : !bubble), "pv_speech_text");
        return {wide(buffer, static_cast<int>(n)), bubble};
    }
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
    int configureSpeech(Epoch epoch, unsigned options) { return set_(session_, epoch, options); }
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
    int namePet(Epoch epoch, bool rename, const std::wstring& name) {
        const auto bytes = utf8(name);
        if (rename) return rename_(session_, epoch, bytes.c_str());
        return epoch ? PV_STALE_EPOCH : adopt_(session_, bytes.c_str());
    }
    std::wstring name() const {
        char text[512]{};
        const auto n = name_(session_, text, sizeof(text));
        require(n > 0 && n < sizeof(text) && !text[n], "pv_name");
        return wide(text, static_cast<int>(n));
    }
    std::optional<Speech> reply(Epoch epoch, unsigned category) {
        char text[512]{};
        std::uint32_t bubble = 0;
        const auto n = reply_(session_, epoch, category, text, sizeof(text), &bubble);
        if (!n) return {};
        require(n < sizeof(text) && !text[n] &&
                bubble >= PV_BUBBLE_CLOUD && bubble <= PV_BUBBLE_MIST, "pv_reply_ex");
        return Speech{wide(text, static_cast<int>(n)), bubble};
    }
    void bounds(const Monitor& screen) {
        auto s = screen.scale;
        auto area = screen.work;
        bounds_(session_, s.points(area.left), s.points(area.top),
                s.points(area.right), s.points(area.bottom));
    }
    void windows(const WindowSnapshot& list) { windows_(session_, list.data(), list.count()); }
    int scene(Epoch epoch, unsigned op, const WindowSnapshot* list = nullptr) {
        return scene_(session_, epoch, op, list ? list->data() : nullptr, list ? list->count() : 0);
    }
    std::uint64_t support() const { return support_(session_); }
    bool perform(Epoch epoch, unsigned index) { return perform_(session_, epoch, index) == PV_PACK_OK; }
    Ticket probe(const Frame& f, Point local, int side) {
        if (!f.has(PV_FLAG_TAPPABLE) || local.x < 0 || local.y < 0 ||
            local.x >= side || local.y >= side) return 0;
        const auto shown = f.displayed();
        return probe_(session_, &shown, (local.x + .5) / side, (local.y + .5) / side);
    }
    Ticket intent(const Frame& f, unsigned intent) {
        const auto shown = f.displayed();
        return intent_(session_, &shown, intent);
    }
    int commit(Ticket ticket) { return commit_(session_, ticket); }
    void cancel(Ticket ticket) { if (ticket) cancel_(session_, ticket); }
    int event(Epoch epoch, Command cmd) { return event_(session_, epoch, id(cmd)); }
    int echo(Epoch epoch, Ticket token, unsigned op, PvEchoState& state) const {
        return echo_(session_, epoch, token, op, &state);
    }
    void resetPlay(Epoch epoch) {
        require(reset_(session_, epoch) == PV_PACK_OK, "pv_play_reset");
    }
    void drag(double x, double y) { drag_(session_, x, y); }
    void release(Vector velocity) { release2d_(session_, velocity.x, velocity.y); }
    void cancelDrag() { cancelDrag_(session_); } // No edge attachment after capture loss.
    Frame step(Time delta = 0) {
        PvFrameEx result{};
        require(step_(session_, delta, &result) == PV_PACK_OK, "pv_step_v2");
        Frame frame(result);
        require(frame.valid(info_), "invalid pack frame");
        return frame;
    }
};
} // namespace pv
