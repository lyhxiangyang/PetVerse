#include "app.hpp"

namespace pv {

void App::adoptPreview() {
    core_.sync(calendar(), 0);
    require(core_.namePet(false, L""), "preview adoption");
    core_.event(Command::Find);
}

// Opening the context menu is an explicit interruption even when dismissed
// without choosing anything. Ordinary performances retain their frozen frame.
void App::interruptReunion() {
    if (!frame_.adopted || visibility_.hidden() ||
        !(core_.life().flags & (PV_LIFE_REUNION_PENDING | PV_LIFE_REUNION_ACTIVE))) return;
    core_.event(frame_.has(PV_FLAG_STANDING) ? Command::Stand : Command::Sit);
    step();
}

// Request shell notifications only. Never reserve a screen edge or change
// the work area. ABN_FULLSCREENAPP is a hint, not a machine-wide hide flag.
void App::shellNotifications(bool enable) {
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = pet_;
    data.uCallbackMessage = shellMessage;
    const auto result = SHAppBarMessage(enable ? ABM_NEW : ABM_REMOVE, &data);
    shellNotification_ = enable && result != 0;
}

bool App::fullscreen() const {
    const auto foreground = testing_ ? testForeground_ : foregroundWindow(screen_);
    return foreground.fullscreen(screen_.bounds);
}

void App::refreshVisibility() {
    if (visibility_.sleeping() || !pet_) return;
    if (visibility_.noScreen || visibility_.fullscreen != fullscreen()) sync(false, visibility_);
}

void App::setSource(bool Visibility::*source, bool on) {
    auto next = visibility_;
    if (next.*source == on) return;
    next.*source = on;
    sync(false, next);
}

void App::settleBoundary() {
    if (visibility_.hidden() || inMenu_ || gesture_.held() || pendingHighFive() ||
        !frame_.adopted || fault_) return;
    const auto current = now();
    if (current != lastTick_) frame_ = core_.step(current - lastTick_);
    lastTick_ = current;
}

void App::sync(bool find, Visibility target) {
    syncing_ = false;
    const auto before = visibility_;
    if (!target.sleeping()) {
        if (!testing_) {
            const int half = sprite_.width() / 2;
            const Point center{origin_.x + half, origin_.y + half};
            const auto next = find || !frame_.adopted ? screenNear({0, 0}) :
                              gesture_.dragging() ? std::optional<Monitor>{screen_} : screenNear(center);
            target.noScreen = !next;
            if (next) {
                const auto previous = screen_;
                screen_ = *next;
                if (MonitorFromWindow(pet_, MONITOR_DEFAULTTONULL) == screen_.id) {
                    if (const auto dpi = GetDpiForWindow(pet_)) screen_.scale.dpi = dpi;
                }
                if (gesture_.held() && (previous.id != screen_.id ||
                                        previous.scale.dpi != screen_.scale.dpi)) speed_ = {};
                if (previous.id != screen_.id && !gesture_.held()) find = true;
            }
        }
        target.fullscreen = !target.noScreen && fullscreen();
    }
    if (!before.hidden() && target.hidden()) {
        settleBoundary();
        visibility_ = target; // cancellation must neither render nor sample a ledge
        cancel();
        stopFeedback();
        if (!testing_) {
            if (inMenu_) EndMenu();
            if (panel_.window()) ShowWindow(panel_.window(), SW_HIDE);
            ShowWindow(pet_, SW_HIDE);
        }
    } else if (!before.hidden()) {
        leaveHover();
        settleIdle();
    }
    visibility_ = target;
    if (before.hidden() || target.hidden()) {
        // Never charge a sleep interval to the pose, idle clock or physics.
        lastTick_ = now();
        animation_ = {};
        timer_ = {};
        windows_ = {};
        if (!testing_) {
            KillTimer(pet_, tickTimer);
            KillTimer(pet_, displayTimer);
        }
    }
    core_.sync(calendar(), target.mask());
    if (target.hidden()) {
        step();
        return;
    }
    windows_.invalidate();
    core_.bounds(screen_);
    const bool enteringPreview = preview_ && !frame_.adopted;
    if (enteringPreview) adoptPreview();
    else if (frame_.adopted && find) core_.event(Command::Find);
    step();
    if (enteringPreview) tray(true);
    if (panel_.view() == View::Chat) panel_.updateStatus(statusLine(core_.life()));
    panel_.position(screen_, origin_, sprite_.width());
    if (!frame_.adopted && !panel_.window()) show(View::Adoption);
    else if (before.hidden() && !testing_ && panel_.window())
        ShowWindow(panel_.window(), SW_SHOWNOACTIVATE);
}

void App::saveExit() {
    if (exitSaved_) return;
    try {
        if (!exitStarted_) {
            settleBoundary();
            core_.cancel(gesture_.cancel());
            exitStarted_ = true;
        }
        // The core owns a failed checkpoint. Retrying EXIT before close
        // persists that same boundary without stepping an ended session.
        exitSaved_ = core_.sync(calendar(), PV_HOST_EXIT);
    } catch (...) {
        if (!fault_) fault_ = std::current_exception();
    }
}

} // namespace pv
