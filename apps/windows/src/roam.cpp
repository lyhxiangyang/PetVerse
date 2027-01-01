#include "app.hpp"
#include <dwmapi.h>

namespace pv {

bool App::canRoam() const {
    return epoch_ && frame_.adopted && !frame_.paused && !frame_.reduced &&
           formal() && !menuHandoff_ && !desk_.hidden() && !desk_.state().token &&
           !visibility_.hidden() && !changing_ && !syncing_ && !inMenu_ && !contextPress_ &&
           !exitStarted_ && !quitting_ && !body_.inside() && !hover_.inside() &&
           !gesture_.held() && !gesture_.waiting() && !echoBusy_ && !drum_.window() && !blowing() &&
           !prompt_.window() && !feedback_ && panel_.view() == View::Hidden;
}

bool App::setRoam(bool ready) {
    if (ready == roamReady_) return false;
    require(core_.scene(epoch_, ready ? PV_ROAM_READY : PV_ROAM_BUSY) == PV_PACK_OK,
            "roam availability");
    roamReady_ = ready;
    return true;
}

void App::retireRoam() {
    cancelGroundPlay();
    setRoam(false);
    jumpOffer_ = {};
    if (ledge_.enabled() && !exitStarted_) {
        ledge_.send(core_, PV_LEDGE_RESET);
        frame_ = core_.step();
    }
    if (frame_.has(PV_FLAG_ROAM_AIR)) {
        // A hard boundary cannot use the previous monitor or a stale hit.
        refreshWindows(Sample::Late);
        frame_ = core_.step();
    }
    windows_.invalidate();
}

DeskSpace App::deskSpace() const {
    const auto monitor = testing_ && !screen_.id ? std::uintptr_t{1} : reinterpret_cast<std::uintptr_t>(screen_.id);
    return {epoch_, monitor, screen_.work, screen_.scale};
}

WindowSnapshot App::sampleWindows(bool corner, bool* permitted, DeskSurvey* survey) {
    // A normal window refresh in the same step may satisfy both callers.
    // Never carry an observation across a tick or a screen change.
    const bool reuse = !survey && !corner && deskCollect_ && (!testing_ || testSignals_.deskAvailable);
    DeskSurvey local{};
    if (reuse) survey = &local;
    if (survey) *survey = {deskSpace(), awake()};
    const auto binding = epoch_;
    WindowSnapshot result;
    if (permitted) *permitted = false;
    if (visibility_.hidden() || !epoch_) {
        result.fail();
        return result;
    }
    // No external path, transient database or test can enumerate peers.
    // An isolated pack replay can explicitly supply fictional collisions.
    if (preview_ || core_.mode() == PV_OPEN_PREVIEW || (!testing_ && !formal())) {
        if (testing_ && testWindows_ && !corner) result = *testWindows_;
        return result;
    }
    const auto start = awake();
    Foreground cover{};
    bool quiet = true;
    if (testing_) {
        if (!corner) {
            if (!survey || reuse) ++testReads_;
            if (testWindows_) result = *testWindows_;
        }
        if (survey && testCaptureMs_ <= survey->began) survey->began -= testCaptureMs_;
        cover = testForeground_;
        quiet = testSignals_.sessionKnown && testSignals_.unlocked && testSignals_.display &&
                testSignals_.result == S_OK && testSignals_.notifications == QUNS_ACCEPTS_NOTIFICATIONS;
    } else {
        DWORD cloaked = 0;
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        const auto work = screen_.work;
        if (!inputDesktopActive() || !GetMonitorInfoW(screen_.id, &monitor) ||
            work.left != monitor.rcWork.left || work.top != monitor.rcWork.top ||
            work.right != monitor.rcWork.right || work.bottom != monitor.rcWork.bottom ||
            FAILED(DwmGetWindowAttribute(pet_, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked) {
            result.fail();
            return result;
        }
        // This gate is independent of speech consent. Never inspect idle
        // time, input or contents. The corner needs no window enumeration.
        QUERY_USER_NOTIFICATION_STATE state{};
        quiet = sessionNotification_ && displayNotification_ &&
                (IsWindowVisible(pet_) || (survey && desk_.hidden())) &&
                MonitorFromWindow(pet_, MONITOR_DEFAULTTONULL) == screen_.id &&
                GetDpiForWindow(pet_) == screen_.scale.dpi &&
                SHQueryUserNotificationState(&state) == S_OK && state == QUNS_ACCEPTS_NOTIFICATIONS;
        if (corner) cover = foregroundWindow(screen_, true);
        else result = desktopWindows(screen_, cover, survey);
    }
    if (!cover.reliable || cover.fullscreen(screen_.bounds) ||
        (testing_ ? testCaptureMs_ : awake() - start) > 100) result.fail();
    // A blocked notification state forbids starting anything. For passive
    // physics the reliable geometry itself is still useful.
    // The native enumeration can dispatch messages. Do not publish into a
    // batch discarded by a screen, lifetime, or epoch boundary.
    if (reuse && (!deskCollect_ || !current(binding))) {
        result.fail();
        return result;
    }
    if (survey) {
        survey->cover = cover;
        survey->clear = !corner && quiet && result.reliable();
        if (reuse) {
            if (!deskBatch_) deskBatch_ = std::make_unique<DeskBatch>();
            deskBatch_->survey = local;
            deskBatch_->windows = result;
        }
    }
    if (permitted) *permitted = quiet && result.reliable();
    else if (!quiet) result.fail();
    return result;
}

bool App::refreshWindows(Sample reason) {
    if (reason == Sample::Verify || reason == Sample::Cross || reason == Sample::CrossLate)
        return refreshLedge(reason);
    if (reason == Sample::Passive && !drum_.window() && !blowing() &&
        (inMenu_ || gesture_.held() || gesture_.waiting() ||
         panel_.view() != View::Hidden || prompt_.window())) resetPlay();
    const auto binding = epoch_;
    const auto state = ledge_.state(core_);
    bool permitted = false;
    WindowSnapshot list;
    if (reason == Sample::Late) list.fail();
    else list = sampleWindows(false, reason == Sample::Passive ? &permitted : nullptr);
    const auto completed = awake();
    if (!current(binding) || visibility_.hidden() || syncing_) return false;
    const auto live = ledge_.state(core_);
    if (live.token != state.token || live.phase != state.phase) return false;
    if (testing_) {
        if (reason == Sample::Ground) ++testGround_;
        if (reason == Sample::Air) ++testAir_;
        if (reason == Sample::Late) ++testLate_;
        if (!list.reliable()) ++testFailed_;
    }
    if (reason == Sample::Passive) {
        if (ledge_.enabled() && core_.support() && permitted)
            return ledge_.send(core_, PV_LEDGE_SAMPLE, 0, &list, completed);
        if (ledge_.enabled() && !permitted) ledge_.send(core_, PV_LEDGE_MISS, state.token);
        // Failed observations preserve support but must clear stale
        // collision targets during free fall or on release.
        if (list.reliable()) core_.windows(list);
        else if (!core_.support()) core_.windows({});
        return list.reliable();
    }
    const auto status = list.reliable() ? core_.scene(binding, PV_ROAM_FRESH, &list)
                                        : core_.scene(binding, PV_ROAM_FAILED);
    require(status == PV_PACK_OK || status == PV_PACK_REJECTED, "roam observation");
    return status == PV_PACK_OK && list.reliable();
}

} // namespace pv
