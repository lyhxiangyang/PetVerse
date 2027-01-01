#include "app.hpp"

namespace pv {

// Keep the current view and binding on failure. The store atomically saves
// departure and selects the next profile. EXIT is only for process shutdown.
bool App::changeCompanion(Epoch epoch, const char* target, const std::wstring& name) {
    if (!current(epoch) || inMenu_ || keys_.window || !epoch || !core_.multi() || preview_ || visibility_.hidden() ||
        exitStarted_ || gesture_.held() || speechBusy_) return false;
    closeBlow();
    settleBoundary();
    const auto clock = calendar();
    const auto result = !clock.reliable || !core_.sync(clock, visibility_.mask()) ?
        PV_LIFE_STORAGE : target ? core_.select(epoch, target) : core_.another(epoch, name);
    if (result != PV_PACK_OK) {
        if (!target) panel_.invalid(result);
        else if (!testing_) MessageBoxW(pet_, L"暂时无法切换。请稍后再试。", L"我的伙伴",
                                        MB_OK | MB_ICONWARNING);
        return false;
    }
    resetCompanion();
    return true;
}

void App::resetCompanion() {
    changing_ = true;
    deskPrompt_.close();
    deskLayout_.reset();
    desk_ = {};
    deskBatch_.reset();
    deskCollect_ = deskRefresh_ = false;
    hideCue();
    play_ = {};
    discardedPlay_ = false;
    hideChain();
    chain_ = {};
    const auto next = core_.identity().epoch;
    require(next && next != epoch_, "missing companion change");
    // The previous ticket now belongs to a closed binding. Destruction must
    // not forward focus, leave, chat-close or cancel into the new one.
    foregroundNotifications(false);
    tray(false);
    dispatched_ = nullptr;
    blow_.close();
    drum_.close();
    prompt_.close();
    panel_.close();
    setHand(false);
    stopFeedback();
    releaseCapture();
    if (!testing_) {
        for (const auto kind : {tickTimer, clickTimer, effectTimer, displayTimer})
            KillTimer(pet_, timerId(kind));
        if (tracking_) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE | TME_CANCEL, pet_, 0};
            TrackMouseEvent(&track);
        }
        // Remove only our own queued, untagged native input. Late tagged
        // messages are independently rejected, including A -> B -> A.
        MSG stale{};
        const auto discard = [&](UINT first, UINT last) {
            while (PeekMessageW(&stale, pet_, first, last, PM_REMOVE)) {
                if (stale.message == WM_QUIT) {
                    PostQuitMessage(static_cast<int>(stale.wParam));
                    return;
                }
            }
        };
        discard(WM_MOUSEFIRST, WM_MOUSELAST);
        for (const UINT msg : {UINT(WM_MOUSELEAVE), UINT(WM_CONTEXTMENU), trayMessage, restoreMessage})
            discard(msg, msg);
    }
    timerBase_ += 4;
    tracking_ = syncing_ = false;
    epoch_ = next;
    menuEpoch_ = 0;
    menuTouch_ = {};
    preferenceNotices_ = {};
    roster_.clear();
    gesture_ = {};
    speed_ = {};
    hover_ = {};
    body_ = {};
    roamReady_ = contextPress_ = false;
    menuHandoff_ = false;
    jumpOffer_ = {};
    ledge_ = {};
    lastHit_ = {};
    frame_ = {};
    painted_ = {};
    animation_ = timer_ = speech_ = safety_ = {};
    windows_ = {};
    speechEnabled_ = speechBlocked_ = scheduledHold_ = false;
    speechSaveFailure_ = nullptr;
    scheduledTicket_ = previewIndex_ = 0;
    speechAnchor_ = {};
    lastTick_ = awake();
    core_.windows({});
    core_.bounds(screen_);
    core_.sync(calendar(), visibility_.mask());
    changing_ = false;
    bindChain();
    bindLedge();
    bindGroundPlay();
    bindDesktop();
    step();
    if (!testing_) foregroundNotifications(true);
    updateSpeech(true);
    schedule();
    tray(true);
}

} // namespace pv
