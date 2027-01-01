#include "app.hpp"
#include "desk_art.hpp"

namespace pv {
namespace {
LRESULT CALLBACK passiveCue(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefSubclassProc(window, message, wp, lp);
}
} // namespace

bool App::supportedBody() {
    if (assets_.checkedDpi != screen_.scale.dpi) {
        const auto& cells = core_.baseCells();
        assets_.bodySupported = companion_art::supported(assets_.atlas, cells, {96}) &&
            (screen_.scale.dpi == 96 || companion_art::supported(assets_.atlas, cells, screen_.scale));
        assets_.checkedDpi = screen_.scale.dpi;
    }
    return assets_.bodySupported;
}

void App::bindGroundPlay() {
    assets_.tips = {};
    if (!epoch_ || !formal()) return;
    const auto options = companionOptions(core_, ledge_.enabled(), supportedBody(), doubleClickMs());
    play_.enable(core_, epoch_, options);
    assets_.tips.enabled = play_.enabled();
}

bool App::playAllowed() {
    // READY is shared with window travel. A pending ascent has its own
    // mandatory last survey (including FAILED). Do not cancel that request
    // early with the ground invitation gate.
    if (!(play_.enabled() & bodyGames) || !frame_.adopted || core_.support() ||
        frame_.has(PV_FLAG_AIRBORNE) || frame_.event == PV_EVT_ROAM_FLY_READY ||
        frame_.event == PV_EVT_ROAM_HOP_READY || (!play_.active() && !canRoam())) return true;
    if (visibility_.hidden() || changing_ || syncing_ || quitting_ || exitStarted_ ||
        inMenu_ || contextPress_ || menuHandoff_ || frame_.paused || frame_.reduced ||
        drum_.window() || blowing() || prompt_.window() || panel_.view() != View::Hidden) return false;
    const auto ms = doubleClickMs();
    // The existing corner gate samples only desktop safety, never peer
    // windows, titles or user activity. It is independent of speech opt-in.
    return ms && ms <= 2000 && (!play_.press.ticket || ms == play_.press.doubleMs) &&
           supportedBody() && sampleWindows(true).reliable();
}

void App::hideCue() {
    deskMark_ = false;
    play_.cue = {};
    if (cueWindow_ && IsWindowVisible(cueWindow_)) ShowWindow(cueWindow_, SW_HIDE);
}

bool App::ensureCueWindow() {
    if (!cueWindow_) {
        constexpr DWORD style = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT |
                                WS_EX_TOOLWINDOW | WS_EX_TOPMOST;
        cueWindow_ = CreateWindowExW(style, L"STATIC", nullptr, WS_POPUP, 0, 0, 1, 1,
                                     pet_, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!cueWindow_) return false;
        if (!SetWindowSubclass(cueWindow_, passiveCue, 1, 0)) {
            DestroyWindow(std::exchange(cueWindow_, nullptr));
            return false;
        }
    }
    return true;
}

void App::syncDeskMark() {
    if (play_.cue.token) return;
    const auto& s = desk_.state();
    const auto scene = desk_art::scene(s, frame_);
    if (scene && desktopReady() && !chain_.visible() && !play_.active() && !gesture_.waiting() &&
        ensureCueWindow()) {
        const auto side = sprite_.width();
        cueArt_.resize(side, side);
        if (desk_art::paint(cueArt_.pixels(), sprite_.pixels(), side, scene, s.stage,
                            frame_.facing_left != 0) && (testing_ || cueArt_.tryPresent(cueWindow_, origin_))) {
            if (!testing_ && !IsWindowVisible(cueWindow_)) ShowWindow(cueWindow_, SW_SHOWNOACTIVATE);
            deskMark_ = true;
            return;
        }
    }
    if (deskMark_) hideCue();
}

bool App::paintCue(const PvCompanionState& s) {
    const int side = sprite_.width();
    const companion_art::Body body{side, frame_.size, frame_.facing_left != 0};
    const auto& cells = core_.baseCells();
    if (frame_.event != PV_EVT_POSE_BASE || frame_.has(PV_FLAG_TRANSITION) ||
        (!play_.press.ticket && !frame_.has(PV_FLAG_TAPPABLE)) ||
        side != screen_.scale.pixels(frame_.size) ||
        !std::binary_search(cells.begin(), cells.end(), frame_.physical) ||
        !body.supported(sprite_.pixels()) || chain_.visible() || prompt_.window()) return false;
    if (!ensureCueWindow()) return false;
    deskMark_ = false;
    const Time elapsed = s.phase == PV_COMPANION_PHASE_BUBBLE_OFFER ? 4000 - s.left_ms :
                         s.phase == PV_COMPANION_PHASE_RHYTHM_OFFER ? 4500 - s.left_ms : 1000;
    cueArt_.resize(side, side);
    companion_art::paint(cueArt_.pixels(), body, {s, elapsed});
    if (testing_) return true;
    if (!IsWindowVisible(pet_) || !cueArt_.tryPresent(cueWindow_, origin_)) return false;
    if (!IsWindowVisible(cueWindow_)) ShowWindow(cueWindow_, SW_SHOWNOACTIVATE);
    return IsWindowVisible(cueWindow_) != FALSE;
}

void App::syncGroundPlay() {
    if (!(play_.enabled() & bodyGames)) return;
    const auto s = play_.state(core_);
    play_.phase = s.phase;
    if (!showsCue(s.phase)) {
        if (play_.cue.token) hideCue();
        return;
    }
    if (paintCue(s)) {
        play_.cue.show(s, lastTick_, clickTime());
        return;
    }
    // An unpaintable cue cannot consume a click. Cancel just this scene,
    // not the binding or any other game.
    cancelGroundPlay();
    render();
}

bool App::cancelGroundPlay(bool keepGrip) {
    if (!play_.active() && !play_.press.ticket && !play_.cue.token) return false;
    const auto s = play_.state(core_);
    const auto press = play_.press;
    hideCue();
    play_.cancel(core_, press.ticket ? press.token : s.token);
    if (press.ticket && press.ticket == gesture_.ticket()) {
        core_.cancel(keepGrip ? gesture_.take() : gesture_.cancel());
        if (!keepGrip) {
            speed_ = {};
            releaseCapture();
        }
    }
    frame_ = core_.step();
    animation_ = {};
    return true;
}

bool App::beginPlay(Point point, Awake sample, Time sent, Limits thresholds) {
    if (!play_.cue.token || gesture_.waiting() || !playAllowed() ||
        (!testing_ && (!cueWindow_ || !IsWindowVisible(cueWindow_)))) return false;
    const Point local{point.x - origin_.x, point.y - origin_.y};
    const auto s = play_.state(core_);
    const auto ticket = play_.begin(core_, s, frame_, local, sprite_.width(), lastTick_, sample,
                                    sent, clickTime(), thresholds.doubleMs);
    if (!ticket) return false;
    // PRESS must precede BUSY and any positive step. The displayed shape,
    // support and stamp still identify the exact frame the user touched.
    gesture_.down(point, sent, thresholds, ticket);
    setRoam(false);
    leaveHover();
    hover_.ignore(point);
    body_.ignore(point);
    const auto scale = screen_.scale;
    grabX_ = scale.points(local.x);
    grabY_ = scale.points(local.y);
    speed_.reset(sent, {scale.points(point.x), scale.points(point.y)});
    if (!testing_) {
        SetCapture(pet_);
        if (GetCapture() != pet_) {
            cancel();
            return true;
        }
    }
    stepAt(sample, true);
    return true;
}

// Called only after settling the current awake sample. Timeouts must leave
// the original drag threshold usable, but a late UP must never become a pat.
void App::settlePlayPress(Awake sample) {
    const auto press = play_.press;
    const auto s = play_.state(core_);
    if (!press.matches(epoch_, s, gesture_.ticket()) || press.expired(sample)) {
        discardedPlay_ = gesture_.held();
        cancelGroundPlay(discardedPlay_);
        return;
    }
    if (!press.confirm || sample < press.confirm || !gesture_.waiting()) return;
    play_.press = {};
    const auto ticket = gesture_.cancel();
    core_.commit(ticket);
    frame_ = core_.step();
    animation_ = {};
}

void App::releasePlay(Point point, Awake sample, Time sent) {
    const auto press = play_.press;
    // move() has already applied the real drag threshold, including a first
    // drag seen at WM_LBUTTONUP. The remaining delta belongs to this beat.
    advanceFrame(sample, true);
    if (discardedPlay_) {
        discardedPlay_ = false;
        gesture_.cancel();
    } else if (press.matches(epoch_, play_.state(core_), gesture_.ticket())) {
        if (!localTime(sent, press.message, clickTime())) {
            cancelGroundPlay();
        } else if (press.beat()) {
            const companion_art::Body body{sprite_.width(), frame_.size, frame_.facing_left != 0};
            const auto ticket = gesture_.cancel();
            play_.press = {};
            if (!press.leftCircle && body.inside({point.x - origin_.x, point.y - origin_.y}) &&
                hit(point) && sample < play_.cue.until) core_.commit(ticket);
            else core_.cancel(ticket);
        } else {
            require(gesture_.up() == Release::Pending, "invalid offer release");
            play_.press.confirm = sample + press.doubleMs;
        }
    }
    speed_ = {};
    releaseCapture();
    animation_ = {};
    stepAt(sample);
}

} // namespace pv
