#include "app.hpp"
#include <dwmapi.h>

namespace pv {

bool App::canRoam() const {
    return epoch_ && frame_.adopted && !frame_.paused && !frame_.reduced &&
           core_.mode() == PV_OPEN_SINGLE && !preview_ && !core_.transient() &&
           !visibility_.hidden() && !changing_ && !syncing_ && !inMenu_ && !contextPress_ &&
           !exitStarted_ && !quitting_ && !body_.inside() && !hover_.inside() &&
           !gesture_.held() && !gesture_.waiting() && !echoBusy_ && !drum_.window() &&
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
    setRoam(false);
    if (frame_.has(PV_FLAG_ROAM_AIR)) {
        // A hard boundary cannot use the previous monitor or a stale hit.
        refreshWindows(Sample::Late);
        frame_ = core_.step();
    }
    windows_.invalidate();
}

WindowSnapshot App::sampleWindows() {
    WindowSnapshot result;
    if (visibility_.hidden() || !epoch_) {
        result.fail();
        return result;
    }
    // Synthetic sources are opt-in for previews. No passive release, capture
    // loss or foreground callback can route an external pack to EnumWindows.
    if (preview_ || core_.mode() == PV_OPEN_PREVIEW) {
        if (testing_ && testWindows_) result = *testWindows_;
        return result;
    }
    const auto start = awake();
    Foreground cover{};
    if (testing_) {
        ++testReads_;
        if (testWindows_) result = *testWindows_;
        cover = testForeground_;
    } else {
        DWORD cloaked = 0;
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        const auto work = screen_.work;
        if (core_.mode() != PV_OPEN_SINGLE || core_.transient() || !inputDesktopActive() ||
            !GetMonitorInfoW(screen_.id, &monitor) || work.left != monitor.rcWork.left ||
            work.top != monitor.rcWork.top || work.right != monitor.rcWork.right ||
            work.bottom != monitor.rcWork.bottom ||
            FAILED(DwmGetWindowAttribute(pet_, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked) {
            result.fail();
            return result;
        }
        result = desktopWindows(screen_);
        cover = foregroundWindow(screen_, true);
    }
    if (!cover.reliable || cover.fullscreen(screen_.bounds) ||
        (testing_ ? testCaptureMs_ : awake() - start) > 100) result.fail();
    return result;
}

bool App::refreshWindows(Sample reason) {
    if (reason == Sample::Passive && !drum_.window() &&
        (inMenu_ || gesture_.held() || gesture_.waiting() ||
         panel_.view() != View::Hidden || prompt_.window())) resetPlay();
    const auto binding = epoch_;
    WindowSnapshot list;
    if (reason == Sample::Late) list.fail();
    else list = sampleWindows();
    if (!current(binding) || visibility_.hidden()) return false;
    if (testing_) {
        if (reason == Sample::Ground) ++testGround_;
        if (reason == Sample::Air) ++testAir_;
        if (reason == Sample::Late) ++testLate_;
        if (!list.reliable()) ++testFailed_;
    }
    if (reason == Sample::Passive) {
        // Skip an unreliable support observation entirely. In free fall or
        // on release discard stale collision targets before moving again.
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
