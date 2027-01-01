#include "app.hpp"
#include <dwmapi.h>

namespace pv {

bool App::canPresent() const {
    return !desk_.hidden() && !desk_.state().token && speechEnabled_ && !play_.active() && !preview_ && !core_.transient() && !visibility_.hidden() &&
           !quitting_ && !exitStarted_ && !syncing_ && frame_.adopted && !frame_.paused &&
           !inMenu_ && !menuHandoff_ && !blowing() && !drum_.window() && !echoBusy_ && !prompt_.preview() && panel_.view() == View::Hidden &&
           !gesture_.held() && !gesture_.waiting() && !hover_.inside() && !feedback_ &&
           promptLayout(screen_.work, screen_.scale, origin_, sprite_.width(), false, true).has_value();
}

// The synthetic source replaces the system call, never its interpretation.
// Do not inspect other desktops, process names, window titles or input data.
unsigned App::notificationGate() {
    if (!canPresent()) return PV_PRO_BLOCKED;
    QUERY_USER_NOTIFICATION_STATE state{};
    HRESULT result = E_FAIL;
    Foreground foreground{};
    if (testing_) {
        ++testSignals_.gates;
        if (!testSignals_.sessionKnown) return PV_PRO_UNKNOWN;
        if (!testSignals_.unlocked) return PV_PRO_BLOCKED;
        state = testSignals_.notifications;
        result = testSignals_.result;
        foreground = testForeground_;
    } else {
        if (!sessionNotification_ || !displayNotification_ || !IsWindowVisible(pet_) ||
            MonitorFromWindow(pet_, MONITOR_DEFAULTTONULL) != screen_.id ||
            GetDpiForWindow(pet_) != screen_.scale.dpi) return PV_PRO_UNKNOWN;
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        RECT rect{};
        const auto work = screen_.work;
        if (!GetMonitorInfoW(screen_.id, &info) || work.left != info.rcWork.left ||
            work.top != info.rcWork.top || work.right != info.rcWork.right || work.bottom != info.rcWork.bottom ||
            !GetWindowRect(pet_, &rect) || rect.left != origin_.x || rect.top != origin_.y ||
            rect.right - rect.left != sprite_.width() || rect.bottom - rect.top != sprite_.height())
            return PV_PRO_UNKNOWN;
        // Only ask whether this UI thread's own desktop is receiving input.
        BOOL input = FALSE;
        DWORD length = 0, cloaked = 0;
        if (!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_IO,
                                       &input, sizeof(input), &length) ||
            FAILED(DwmGetWindowAttribute(pet_, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))))
            return PV_PRO_UNKNOWN;
        if (!input || cloaked) return PV_PRO_BLOCKED;
        foreground = foregroundWindow(screen_);
        result = SHQueryUserNotificationState(&state);
    }
    if (!foreground.reliable || result != S_OK) return PV_PRO_UNKNOWN;
    if (foreground.fullscreen(screen_.bounds)) return PV_PRO_BLOCKED;
    // Even a positive shell answer does not fully mirror system Focus.
    if (state == QUNS_ACCEPTS_NOTIFICATIONS) return PV_PRO_UNAVAILABLE;
    return state >= QUNS_NOT_PRESENT && state <= QUNS_APP ? PV_PRO_BLOCKED : PV_PRO_UNKNOWN;
}

unsigned App::sampleIdle() {
    if (testing_) {
        ++testSignals_.reads;
        return testSignals_.sampleValid ? idleBand(now(), now() - testSignals_.idleMs) : PV_PRO_BAD_SAMPLE;
    }
    LASTINPUTINFO info{sizeof(info), 0};
    return GetLastInputInfo(&info) ? idleBand(GetTickCount(), info.dwTime) : PV_PRO_BAD_SAMPLE;
}

bool App::screenReader() {
    if (testing_) {
        ++testSignals_.readers;
        return testSignals_.reading;
    }
    BOOL active = FALSE;
    return !SystemParametersInfoW(SPI_GETSCREENREADER, 0, &active, 0) || active;
}

} // namespace pv
