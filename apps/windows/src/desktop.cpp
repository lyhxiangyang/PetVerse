#include "windows.hpp"
#include <dwmapi.h>
#include <chrono>

namespace pv {
namespace {

struct Exclusions {
    DWORD self = GetCurrentProcessId();
    HWND shell = GetShellWindow();
    HWND desktop = GetDesktopWindow();
};

enum class Kind { Excluded, Ordinary, Unknown, Overlay };

Kind classify(HWND window, const Exclusions& list, DWORD& pid, LONG_PTR& style, bool strict = false) {
    if (window == list.desktop || window == list.shell ||
        !IsWindowVisible(window) || IsIconic(window)) return Kind::Excluded;
    if (!GetWindowThreadProcessId(window, &pid) || !pid) return Kind::Unknown;
    if (pid == list.self) return Kind::Excluded;
    SetLastError(ERROR_SUCCESS);
    style = GetWindowLongPtrW(window, GWL_STYLE);
    if (!style && GetLastError()) return Kind::Unknown;
    SetLastError(ERROR_SUCCESS);
    const auto extra = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (!extra && GetLastError()) return Kind::Unknown;
    const bool overlay = (style & WS_CHILD) || (extra & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT)) ||
                         (!(extra & WS_EX_APPWINDOW) && GetWindow(window, GW_OWNER));
    if (overlay && !strict) return Kind::Excluded;
    // Class metadata only. Never ask for a title or send a message to a peer.
    wchar_t name[64]{};
    if (!GetClassNameW(window, name, static_cast<int>(std::size(name)))) return Kind::Unknown;
    for (const auto* excluded : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) {
        if (!lstrcmpiW(name, excluded)) return Kind::Excluded;
    }
    // An owned popup or tool window can cover text even though it is never
    // a foothold. No candidate identification, title or content is needed.
    if (overlay || !lstrcmpiW(name, L"Windows.UI.Core.CoreWindow") ||
        !lstrcmpiW(name, L"#32768") || !lstrcmpiW(name, L"tooltips_class32"))
        return strict ? Kind::Overlay : Kind::Excluded;
    DWORD cloaked = 0;
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))))
        return Kind::Unknown;
    return cloaked ? Kind::Excluded : Kind::Ordinary;
}

using Clock = std::chrono::steady_clock;
struct Enumeration {
    const Monitor& screen;
    WindowSnapshot& snapshot;
    Foreground& cover;
    HWND foreground;
    bool strict;
    bool obstruction = false;
    Exclusions excluded{};
    Clock::time_point start = Clock::now();
};

BOOL CALLBACK collect(HWND window, LPARAM param) {
    auto& list = *reinterpret_cast<Enumeration*>(param);
    if (Clock::now() - list.start > std::chrono::milliseconds(100)) return FALSE;
    DWORD pid = 0;
    LONG_PTR style = 0;
    const auto kind = classify(window, list.excluded, pid, style, list.strict);
    if (kind == Kind::Excluded) {
        if (window == list.foreground) list.cover.reliable = true;
        return TRUE;
    }

    // PerMonitorV2 physical pixels. A resize gutter cannot stand in for
    // the visible top edge. Use an outer rect only to prove nonintersection.
    RECT rect{};
    const bool visible = SUCCEEDED(DwmGetWindowAttribute(
        window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect)));
    if (kind == Kind::Overlay) {
        // Keep a transient occluder out of the ordinary physics table.
        const auto work = list.screen.work;
        if (!visible || rect.right <= rect.left || rect.bottom <= rect.top ||
            (rect.left < work.right && rect.right > work.left &&
             rect.top < work.bottom && rect.bottom > work.top)) list.obstruction = true;
        if (window == list.foreground) list.cover.reliable = true;
        return TRUE;
    }
    if (!visible && !GetWindowRect(window, &rect)) return FALSE;
    if (rect.right <= rect.left || rect.bottom <= rect.top) return FALSE;
    if (window == list.foreground) {
        list.cover = {pixelsOf(rect), true, (style & WS_CAPTION) == WS_CAPTION,
                      IsZoomed(window) != FALSE, visible && kind == Kind::Ordinary};
    }
    const auto& work = list.screen.work;
    if (rect.left >= work.right || rect.right <= work.left ||
        rect.top >= work.bottom || rect.bottom <= work.top) return TRUE;
    if (!visible || kind != Kind::Ordinary) return FALSE;
    // Handles carry 32 significant bits. Keep the complete unclipped frame.
    const auto windowId = (static_cast<std::uint64_t>(pid) << 32) | HandleToULong(window);
    list.snapshot.add(windowId, pixelsOf(rect), work, list.screen.scale);
    return list.snapshot.reliable() ? TRUE : FALSE;
}

} // namespace

Foreground foregroundWindow(const Monitor& screen, bool forScene) {
    const auto window = GetForegroundWindow();
    if (!window) return {};
    const auto monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONULL);
    if (!monitor) return {};
    if (monitor != screen.id || window == GetShellWindow() || window == GetDesktopWindow())
        return {{}, false, false, false, true};
    DWORD pid = 0;
    RECT visible{};
    LONG_PTR style = 0;
    const auto kind = classify(window, {}, pid, style);
    if (kind == Kind::Excluded) return {{}, false, false, false, forScene};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof(visible))) ||
        !style || visible.right <= visible.left || visible.bottom <= visible.top) return {};
    return {pixelsOf(visible), true, (style & WS_CAPTION) == WS_CAPTION,
            IsZoomed(window) != FALSE, kind == Kind::Ordinary};
}

WindowSnapshot desktopWindows(const Monitor& screen, Foreground& cover, DeskSurvey* survey) {
    WindowSnapshot snapshot;
    const auto foreground = GetForegroundWindow();
    const auto monitor = foreground ? MonitorFromWindow(foreground, MONITOR_DEFAULTTONULL) : nullptr;
    cover = {{}, false, false, false, monitor && monitor != screen.id};
    // On this monitor the foreground frame must come from this very
    // enumeration. A changed foreground cannot authorize a new action.
    Enumeration list{screen, snapshot, cover, monitor == screen.id ? foreground : nullptr, survey != nullptr};
    // An abort, truncation or an unknown occluder is not an empty desktop.
    if (!monitor || !EnumWindows(collect, reinterpret_cast<LPARAM>(&list)) ||
        foreground != GetForegroundWindow()) snapshot.fail();
    if (survey) survey->obstruction = list.obstruction;
    return snapshot;
}

} // namespace pv
