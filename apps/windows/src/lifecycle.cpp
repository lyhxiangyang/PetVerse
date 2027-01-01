#include "app.hpp"

namespace pv {
namespace {
// Out-of-context WinEvents are delivered on the installing UI thread.
// Hold only our own window and subscription. No reference to App or to
// another process's foreground window survives a callback.
struct ForegroundReceiver {
    HWND target = nullptr;
    HWINEVENTHOOK hook = nullptr;
    bool posted = false;
    Epoch epoch = 0;
};
thread_local ForegroundReceiver receiver;
} // namespace

void CALLBACK App::onForeground(HWINEVENTHOOK hook, DWORD event, HWND, LONG, LONG, DWORD, DWORD) {
    if (event != EVENT_SYSTEM_FOREGROUND || !receiver.target || hook != receiver.hook || receiver.posted)
        return;
    receiver.posted = PostMessageW(receiver.target, foregroundMessage, receiver.epoch, 0) != FALSE;
}

void App::foregroundNotifications(bool enable) {
    if (!pet_ || (!testing_ && !formal() && enable)) return;
    if (enable) {
        if (receiver.target) return;
        // Hidden self-tests exercise the callback using an inert local token.
        const auto hook = testing_ ? reinterpret_cast<HWINEVENTHOOK>(pet_) :
            SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                            onForeground, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        if (hook) receiver = {pet_, hook, false, epoch_};
    } else if (receiver.target == pet_) {
        const auto hook = receiver.hook;
        receiver = {}; // invalidate queued callbacks before detaching
        if (!testing_) UnhookWinEvent(hook);
    }
}

void App::displayHint(bool foreground) {
    if (foreground) {
        if (receiver.target != pet_ || !receiver.posted) return;
        receiver.posted = false;
    }
    if (desk_.enabled()) {
        // Never bridge foreground epochs. A shell position change, in
        // contrast, can still describe movement of the very same window.
        if (foreground || !desktopReady() || fullscreen()) resetDesktop();
        deskRefresh_ = true;
        if (desktopReady() && !fullscreen()) step(true);
    }
    // An event may precede the final DWM frame. Coalesce one trailing
    // check without requiring animation to be running.
    refreshVisibility();
    if (!testing_ && !visibility_.sleeping()) SetTimer(pet_, timerId(displayTimer), 300, nullptr);
}

void App::adoptPreview() {
    core_.sync(calendar(), 0);
    require(core_.namePet(epoch_, false, L"") == PV_PACK_OK, "preview adoption");
    epoch_ = core_.identity().epoch;
    bindChain();
    // Starting while hidden postpones adoption until after the foreground
    // subscription was created. Retire that binding, including its posted bit.
    if (pet_ && receiver.target == pet_) {
        foregroundNotifications(false);
        foregroundNotifications(true);
    }
    core_.event(epoch_, Command::Find);
}

// Opening the context menu is an explicit interruption even when dismissed
// without choosing anything. Ordinary performances retain their frozen frame.
void App::interruptReunion() {
    if (!frame_.adopted || visibility_.hidden() ||
        !(core_.life().flags & (PV_LIFE_REUNION_PENDING | PV_LIFE_REUNION_ACTIVE))) return;
    core_.event(epoch_, frame_.has(PV_FLAG_STANDING) ? Command::Stand : Command::Sit);
    step();
}

// Request shell notifications only. Never reserve a screen edge or change
// the work area. Only a persistent SINGLE can refine the shell hint by
// checking the actual foreground frame against the current monitor.
void App::shellNotifications(bool enable) {
    APPBARDATA data{};
    data.cbSize = sizeof(data);
    data.hWnd = pet_;
    data.uCallbackMessage = shellMessage;
    const auto result = SHAppBarMessage(enable ? ABM_NEW : ABM_REMOVE, &data);
    shellNotification_ = enable && result != 0;
}

bool App::fullscreen() const {
    if (!formal()) {
        // Previews can honor shell fullscreen transitions without asking
        // which application owns the foreground or reading its geometry.
        if (shellFullscreen_) return true;
        if (!testing_) {
            QUERY_USER_NOTIFICATION_STATE state{};
            return SHQueryUserNotificationState(&state) == S_OK &&
                   (state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE);
        }
    }
    const auto foreground = testing_ ? testForeground_ : foregroundWindow(screen_);
    return foreground.fullscreen(screen_.bounds);
}

std::optional<Monitor> App::monitorAt(Point point) const {
    if (!testing_) return screenNear(point);
    if (screen_.work.width() <= 0 || screen_.work.height() <= 0) return {};
    return screen_;
}

void App::refreshVisibility() {
    if (visibility_.sleeping() || !pet_) return;
    if (visibility_.noScreen || visibility_.fullscreen != fullscreen()) sync(false, visibility_);
    else if (play_.active() && !playAllowed()) {
        cancelGroundPlay();
        step(true);
    } else if (speechEnabled_ && !speechBusy_ && (prompt_.ticket() || speechBlocked_)) {
        serviceSpeech(false, true);
        schedule();
    }
}

void App::setSource(bool Visibility::*source, bool on) {
    auto next = visibility_;
    if (next.*source == on) return;
    next.*source = on;
    sync(false, next);
}

void App::settleBoundary(bool freezing) {
    if (visibility_.hidden() || inMenu_ || gesture_.held() || pendingHighFive() ||
        !frame_.adopted || fault_) return;
    const auto elapsed = consumeAwake(lastTick_, awake(), true);
    if (!elapsed) return;
    // Hidden/exit paths retired the trip already. Do not sample the desktop
    // across a boundary. Speech verifies supported geometry separately.
    if (freezing || core_.support()) frame_ = core_.step(elapsed);
    else frame_ = advanceWindows(elapsed);
}

void App::sync(bool find, Visibility target) {
    if (inMenu_ || keys_.window) {
        syncing_ = true;
        interruptMenu();
    }
    resetDesktop();
    resetChain();
    retireRoam();
    resetPlay();
    withdrawSpeech();
    syncing_ = false;
    const auto before = visibility_;
    if (!target.sleeping()) {
        const int half = sprite_.width() / 2;
        const Point center{origin_.x + half, origin_.y + half};
        const auto next = find || !frame_.adopted ? monitorAt({0, 0}) :
                          gesture_.dragging() ? std::optional<Monitor>{screen_} : monitorAt(center);
        target.noScreen = !next;
        if (next) {
            const auto previous = screen_;
            screen_ = *next;
            if (!testing_ && MonitorFromWindow(pet_, MONITOR_DEFAULTTONULL) == screen_.id) {
                if (const auto dpi = GetDpiForWindow(pet_)) screen_.scale.dpi = dpi;
            }
            if (gesture_.held() && (previous.id != screen_.id ||
                                    previous.scale.dpi != screen_.scale.dpi)) speed_ = {};
            if (previous.id != screen_.id && !gesture_.held()) find = true;
        }
        target.fullscreen = !target.noScreen && fullscreen();
    }
    if (!before.hidden() && target.hidden()) {
        settleBoundary(true);
        visibility_ = target; // cancellation must neither render nor sample a ledge
        cancel();
        stopFeedback();
        if (panel_.view() == View::Journal) panel_.close();
        if (!testing_) {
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
        lastTick_ = awake();
        animation_ = {};
        timer_ = {};
        windows_ = {};
        if (!testing_) {
            KillTimer(pet_, timerId(tickTimer));
            KillTimer(pet_, timerId(displayTimer));
        }
    }
    syncLive(calendar(), target.mask());
    if (target.hidden()) {
        step();
        return;
    }
    windows_.invalidate();
    core_.bounds(screen_);
    const bool enteringPreview = preview_ && !frame_.adopted;
    if (enteringPreview) adoptPreview();
    else if (frame_.adopted && find) core_.event(epoch_, Command::Find);
    step();
    if (enteringPreview) tray(true);
    if (panel_.view() == View::Chat) panel_.updateStatus(statusLine(core_.life()));
    panel_.position(screen_, origin_, sprite_.width());
    if (core_.multi() && !frame_.adopted && !panel_.window()) show(epoch_, View::Adoption);
    else if (before.hidden() && !testing_ && panel_.window())
        ShowWindow(panel_.window(), SW_SHOWNOACTIVATE);
    if (speechEnabled_) {
        updateSpeech(true);
        schedule();
    }
}

int App::confirmQuit() {
    const TASKDIALOG_BUTTON buttons[]{{IDCANCEL, ExitGuard::stay}, {ExitGuard::leaveId, ExitGuard::leave}};
    TASKDIALOGCONFIG config{};
    config.cbSize = sizeof(config);
    config.hwndParent = pet_;
    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
    config.pszWindowTitle = L"PetVerse";
    config.pszContent = ExitGuard::warning;
    config.cButtons = static_cast<UINT>(std::size(buttons));
    config.pButtons = buttons;
    config.nDefaultButton = IDCANCEL;
    config.lpCallbackData = reinterpret_cast<LONG_PTR>(this);
    config.pfCallback = [](HWND dialog, UINT event, WPARAM, LPARAM, LONG_PTR data) -> HRESULT {
        auto& app = *reinterpret_cast<App*>(data);
        if (event == TDN_CREATED) {
            app.exitDialog_ = dialog;
            if (app.exitGuard_.interrupted || app.quitting_) PostMessageW(dialog, TDM_CLICK_BUTTON, IDCANCEL, 0);
        } else if (event == TDN_DESTROYED) app.exitDialog_ = nullptr;
        return S_OK;
    };
    int choice = IDCANCEL;
    const auto result = TaskDialogIndirect(&config, &choice, nullptr, nullptr);
    exitDialog_ = nullptr;
    return SUCCEEDED(result) ? choice : IDCANCEL;
}

void App::requestQuit() {
    if (quitting_ || exitStarted_) return;
    const auto retry = [&] {
        desk_.syncAndRead(core_, calendar(), visibility_.mask(), lastTick_);
        panel_.refreshJournal(desk_.state(), desk_.privacyPending());
        return desk_.enabled() && !desk_.privacyPending();
    };
    if (exitGuard_.allow(!testing_ && formal(), desk_.privacyPending(), retry,
                         [&] { return confirmQuit(); })) quit();
}

void App::saveExit() {
    if (exitSaved_) return;
    try {
        if (!exitStarted_) {
            resetDesktop();
            resetChain();
            retireRoam();
            resetPlay();
            withdrawSpeech();
            timer_ = {};
            if (pet_ && !testing_) KillTimer(pet_, timerId(tickTimer));
            settleBoundary(true);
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
