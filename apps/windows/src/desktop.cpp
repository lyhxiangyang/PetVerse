#include "windows.hpp"
#include <dwmapi.h>

namespace pv {
namespace {

struct Exclusions {
    DWORD self = GetCurrentProcessId();
    HWND shell = GetShellWindow();
    HWND desktop = GetDesktopWindow();
};

bool shellClass(HWND window) {
    // Class metadata only. Never ask for a title or send a message to a peer.
    wchar_t name[64]{};
    if (!GetClassNameW(window, name, static_cast<int>(std::size(name)))) return true;
    for (const auto* excluded : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd",
                                 L"Windows.UI.Core.CoreWindow", L"#32768", L"tooltips_class32"}) {
        if (!lstrcmpiW(name, excluded)) return true;
    }
    return false;
}

bool normalWindow(HWND window, const Exclusions& list, DWORD& pid) {
    if (window == list.desktop || window == list.shell ||
        !GetWindowThreadProcessId(window, &pid) || !pid || pid == list.self ||
        !IsWindowVisible(window) || IsIconic(window)) return false;
    const auto style = GetWindowLongPtrW(window, GWL_STYLE);
    const auto extra = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((style & WS_CHILD) || (extra & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT)) ||
        (!(extra & WS_EX_APPWINDOW) && GetWindow(window, GW_OWNER)) || shellClass(window)) return false;
    DWORD cloaked = 0;
    return FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || !cloaked;
}

struct Enumeration {
    const Monitor& screen;
    WindowSnapshot& snapshot;
    Exclusions excluded{};
};

BOOL CALLBACK collect(HWND window, LPARAM param) {
    auto& list = *reinterpret_cast<Enumeration*>(param);
    DWORD pid = 0;
    if (!normalWindow(window, list.excluded, pid)) return TRUE;

    // PerMonitorV2: both the visible DWM frame (no resize gutters) and the
    // fallback are physical desktop pixels. Use the pet's DPI, not the peer's.
    RECT rect{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect))) &&
        !GetWindowRect(window, &rect)) return TRUE;
    // USER handles carry 32 significant bits on x64. Include the process to
    // distinguish handles recycled across apps. Enumeration rank is not an ID.
    const auto windowId = (static_cast<std::uint64_t>(pid) << 32) | HandleToULong(window);
    list.snapshot.add(windowId, pixelsOf(rect), list.screen.work, list.screen.scale);
    return list.snapshot.full() ? FALSE : TRUE;
}

} // namespace

Foreground foregroundWindow(const Monitor& screen) {
    const auto window = GetForegroundWindow();
    if (!window) return {};
    const auto monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONULL);
    if (!monitor) return {};
    if (monitor != screen.id || window == GetShellWindow() || window == GetDesktopWindow())
        return {{}, false, false, false, true};
    DWORD pid = 0;
    RECT visible{};
    if (!normalWindow(window, {}, pid) ||
        FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &visible, sizeof(visible))))
        return {};
    const auto style = GetWindowLongPtrW(window, GWL_STYLE);
    if (!style || visible.right <= visible.left || visible.bottom <= visible.top) return {};
    DWORD cloaked = 0;
    const bool reliable = SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
                          !cloaked;
    return {pixelsOf(visible), true, (style & WS_CAPTION) == WS_CAPTION, IsZoomed(window) != FALSE, reliable};
}

WindowSnapshot desktopWindows(const Monitor& screen) {
    WindowSnapshot snapshot;
    Enumeration list{screen, snapshot};
    // Keep the top-level Z order. Only the explicit cap is a successful stop.
    if (!EnumWindows(collect, reinterpret_cast<LPARAM>(&list)) && !snapshot.full()) return {};
    return snapshot;
}

} // namespace pv
