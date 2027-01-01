#include "app.hpp"
#include <realtimeapiset.h>


namespace pv {
namespace {
constexpr DWORD petStyle = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST;

Limits inputLimits(Scale scale) {
    const auto metric = [scale](int code, int fallback) {
        int value = GetSystemMetricsForDpi(code, scale.dpi);
        return value > 0 ? value : scale.pixels(fallback);
    };
    return {GetDoubleClickTime(), metric(SM_CXDOUBLECLK, 4) / 2, metric(SM_CYDOUBLECLK, 4) / 2,
            metric(SM_CXDRAG, 6), metric(SM_CYDRAG, 6)};
}

std::wstring menuText(const std::wstring& text) {
    std::wstring escaped;
    for (const auto ch : text) {
        if (ch == L'&') escaped += L'&';
        escaped += ch;
    }
    return escaped;
}
} // namespace

Limits App::limits() const { return testing_ ? testLimits_ : inputLimits(screen_.scale); }

App::~App() {
    quitting_ = true;
    interruptMenu();
    foregroundNotifications(false);
    saveExit();
    if (sessionNotification_) WTSUnRegisterSessionNotification(pet_);
    if (displayNotification_) UnregisterPowerSettingNotification(displayNotification_);
    if (shellNotification_) shellNotifications(false);
    setHand(false);
    blow_.close();
    drum_.close();
    deskPrompt_.close();
    panel_.close();
    tray(false);
    if (cueWindow_) DestroyWindow(cueWindow_);
    if (marker_) DestroyWindow(marker_);
    if (effect_) DestroyWindow(effect_);
    if (pet_) DestroyWindow(pet_);
}

void App::start() {
    epoch_ = core_.identity().epoch;
    bindChain();
    bindLedge();
    prompt_.owner_ = deskPrompt_.owner_ = this;
    deskPrompt_.contextual_ = true;
    if (const auto screen = monitorAt({0, 0})) screen_ = *screen;
    else visibility_.noScreen = true;
    bindGroundPlay();
    bindDesktop();
    visibility_.fullscreen = !visibility_.noScreen && fullscreen();
    awaitingDesktop_ = testing_ ? !testSignals_.unlocked : !inputDesktopActive();
    visibility_.locked = awaitingDesktop_;
    core_.sync(calendar(), visibility_.mask());
    if (!visibility_.noScreen) core_.bounds(screen_);
    if (preview_ && !visibility_.hidden()) adoptPreview();
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = instance;
    wc.lpszClassName = preview_ ? L"PetVerse.Preview.Desktop" :
                       testing_ ? L"PetVerse.Test.Desktop" : petClass;
    // 让 WM_SETCURSOR 根据正在显示的像素决定。透明处交给下面的窗口。
    wc.hCursor = nullptr;
    wc.hIcon = assets_.icon;
    wc.lpfnWndProc = procedure;
    require(RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS, "pet class");
    pet_ = CreateWindowExW(petStyle, wc.lpszClassName, testing_ ? L"PetVerse test" : L"PetVerse",
                           WS_POPUP, 0, 0, 1, 1,
                           nullptr, nullptr, instance, this);
    require(pet_ != nullptr, "pet window");
    effect_ = CreateWindowExW(petStyle | WS_EX_TRANSPARENT, L"STATIC", nullptr, WS_POPUP,
                              0, 0, 1, 1, pet_, nullptr, instance, nullptr);
    require(effect_ != nullptr, "feedback window");
    if (!testing_) {
        taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
        sessionNotification_ = WTSRegisterSessionNotification(pet_, NOTIFY_FOR_THIS_SESSION) != FALSE;
        displayNotification_ = RegisterPowerSettingNotification(
            pet_, &GUID_SESSION_DISPLAY_STATUS, DEVICE_NOTIFY_WINDOW_HANDLE);
        shellNotifications(true);
        foregroundNotifications(true);
        // A desktop change before registration (or a secure desktop with
        // no WTS transition) must not strand a hidden cold start.
        if (awaitingDesktop_) SetTimer(pet_, startupTimer, 1000, nullptr);
    }
    step();
    updateSpeech(true);
    schedule();
    if (frame_.adopted) tray(true);
    else if (core_.multi() && !visibility_.hidden()) show(epoch_, View::Adoption);
    check();
}

void App::check() const {
    if (fault_) std::rethrow_exception(fault_);
    require(!panel_.failed(), "native panel error");
}

int App::run() {
    MSG message{};
    while (!quitting_) {
        const int status = GetMessageW(&message, nullptr, 0, 0);
        check();
        require(status != -1, "message loop");
        if (!status) break;
        const auto binding = epoch_;
        dispatched_ = &message;
        if (!deskPrompt_.translate(message) && !prompt_.translate(message) && !panel_.translate(message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (current(binding)) serviceTimer();
        dispatched_ = nullptr;
        check();
    }
    if (!exitStarted_) saveExit();
    check();
    return 0;
}

Awake App::awake() const {
    if (testing_) return std::max(testTime_, lastTick_);
    ULONGLONG ticks = 0;
    // Some MinGW import libraries only contain the coarse entry. Resolve
    // the precise Win10 clock once, with the same sleep-excluding fallback.
    using Precise = VOID (WINAPI*)(PULONGLONG);
    static const auto precise = [] {
        const auto base = GetModuleHandleW(L"kernelbase.dll");
        auto proc = base ? GetProcAddress(base, "QueryUnbiasedInterruptTimePrecise") : nullptr;
        Precise read = nullptr;
        static_assert(sizeof(proc) == sizeof(read));
        std::memcpy(&read, &proc, sizeof(proc));
        return read;
    }();
    if (precise) precise(&ticks);
    else require(QueryUnbiasedInterruptTime(&ticks) != FALSE, "awake time");
    return std::max<Awake>(ticks / 10000, lastTick_);
}

// next_ms == 0 suppresses the timer, not the passage of time. Settle once
// before an event changes the paused/chat state, while autonomy is still off.
Time App::settleIdle() {
    if (!frame_.adopted || frame_.next_ms || gesture_.held() || visibility_.hidden()) return 0;
    const auto elapsed = consumeAwake(lastTick_, awake(), true);
    if (elapsed) frame_ = core_.step(elapsed);
    return elapsed;
}

void App::render() {
    if (visibility_.hidden()) return;
    if (desk_.hidden()) {
        hideDesktop();
        return;
    }
    const auto scale = screen_.scale;
    const int side = scale.pixels(frame_.size);
    const bool pressed = gesture_.held() && !gesture_.dragging() && !play_.press.ticket && !discardedPlay_;
    const bool left = frame_.facing_left != 0;
    const Point point{scale.pixels(frame_.x), scale.pixels(frame_.y)};
    const bool moved = origin_.x != point.x || origin_.y != point.y;
    const auto key = std::make_tuple(side, frame_.physical, left, pressed);
    if (dispatched_ && (moved || key != painted_)) {
        // Only suppress synthetic hover using the already-dispatched message.
        const auto pos = dispatched_->pt;
        const Point cursor{static_cast<int>(pos.x), static_cast<int>(pos.y)};
        if ((moved || !hit(cursor)) && cursor.x >= point.x && cursor.x < point.x + side &&
            cursor.y >= point.y && cursor.y < point.y + side) {
            hover_.ignore(cursor);
            body_.ignore(cursor);
        }
    }
    if (key != painted_) {
        sprite_.resize(side, side);
        assets_.sprites.draw(sprite_, key, [&] {
            rasterize(assets_.atlas, frame_.physical, sprite_.pixels(), side, left, pressed);
        });
        sprite_.present(pet_, point);
        painted_ = key;
    } else if (moved) {
        SetWindowPos(pet_, nullptr, point.x, point.y, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
    }
    origin_ = point;
    if (handActive_ && dispatched_) {
        const auto pos = dispatched_->pt;
        if (!hit({static_cast<int>(pos.x), static_cast<int>(pos.y)})) setHand(false);
    }
    if (moved && panel_.view() == View::Chat) panel_.follow(screen_, point, side);
    if (!testing_ && !IsWindowVisible(pet_)) ShowWindow(pet_, SW_SHOWNOACTIVATE);
}

bool App::pendingHighFive() const {
    // Preserve the pose that was clicked until a double-click is ruled out.
    // A tap before the paw goes up is a pat, even if its timer expires later.
    // A late hit stays valid. Geometry checks still run on a ledge.
    return gesture_.waiting() && gesture_.ticket() && frame_.has(PV_FLAG_INVITING);
}

Time App::nextWake(Time current) const {
    if (!frame_.adopted || visibility_.hidden() || inMenu_) return 0;
    if (gesture_.held() && !gesture_.dragging() && !play_.press.ticket && !discardedPlay_)
        return windows_.delay(current, 0, core_.support() != 0, false);
    const auto speech = earlier(speech_.remaining(current), safety_.remaining(current));
    const Time frameDelay = pendingHighFive() ? 0 : earlier(animation_.remaining(current), speech);
    Time delay = chain_.visible() ? earlier(frameDelay, chain_.delay(awake())) : frameDelay;
    if (offering(play_.phase) || listening(play_.phase)) {
        const auto age = current - static_cast<Time>(lastTick_);
        delay = earlier(delay, age < 50 ? 50 - age : 1);
    }
    if (play_.press.ticket) delay = earlier(delay, play_.press.delay(awake()));
    if (desktopReady() || (desk_.state().flags & PV_DESK_PENDING))
        delay = earlier(delay, desk_.remaining(awake()));
    return windows_.delay(current, delay, core_.support() != 0, frame_.has(PV_FLAG_AIRBORNE));
}

void App::schedule() {
    const Time current = now();
    const Time delay = nextWake(current);
    const bool precise = delay && (play_.active() || drum_.state_.phase == PV_ECHO_PAUSING ||
                                  drum_.state_.phase == PV_ECHO_REPLAYING || blow_.precise());
    if (!testing_) {
        const auto id = timerId(tickTimer);
        if (!delay) KillTimer(pet_, id);
        else {
            if (precise == preciseTimer_ && !timer_.due(current) && timer_.remaining(current) == delay) return;
            const auto timer = precise ? SetCoalescableTimer(pet_, id, delay, nullptr, TIMERV_NO_COALESCING)
                                       : SetTimer(pet_, id, delay, nullptr);
            require(timer != 0, "pet timer");
        }
    }
    preciseTimer_ = precise;
    timer_.set(current, delay);
}

void App::serviceTimer() {
    // WM_TIMER has lower priority than input. Service an expired clock
    // after the current gesture, even in a continuous stream of messages.
    // A focus dismissal is different. Give the queued press its normal
    // priority over the repaint. A real WM_TIMER still redraws if no press follows.
    if (keys_.serial && !keyboardCurrent(menuStarted_, awake())) interruptMenu();
    if (dismissedBlow_) return;
    if (!quitting_ && !visibility_.hidden() && !inMenu_ && timer_.due(now())) step(true);
}

void App::advanceFrame(Awake sample, bool advance) {
    dismissedBlow_ = false;
    const bool wasIdle = frame_.has(PV_FLAG_IDLE);
    const bool pressed = gesture_.held() && !gesture_.dragging();
    const bool running = play_.active() || discardedPlay_;
    const auto delta = consumeAwake(lastTick_, sample, (advance || running) && !inMenu_ &&
                                    (!pressed || running) && !pendingHighFive() && !visibility_.hidden());
    deskCollect_ = desktopReady();
    const bool safe = playAllowed();
    if (!safe) cancelGroundPlay();
    if (!canRoam() || !safe) setRoam(false); // input and visibility beat a due departure
    const auto ledge = (gesture_.waiting() || pressed) ? core_.support() : 0;
    if (visibility_.hidden() || inMenu_ || (gesture_.held() && !ledge)) {
        frame_ = core_.step(delta);
    } else {
        frame_ = advanceWindows(delta);
    }
    deskCollect_ = false;
    if (!frame_.adopted || visibility_.hidden()) return;
    if (ledge && ledge != core_.support()) {
        // 窗沿被挡住或消失。收回待判定的单击，避免落地后补一次触摸。
        core_.cancel(gesture_.cancel());
        speed_ = {};
        releaseCapture();
        if (!testing_) KillTimer(pet_, timerId(clickTimer));
    }
    // Settle the entire blocked interval before arming. A zero read is
    // necessary even when the same tile now has a different deadline.
    if (play_.press.ticket) settlePlayPress(sample);
    if (setRoam(safe && canRoam())) frame_ = core_.step();
    // Busy clips can legitimately return next_ms=0. Re-sample exactly on
    // the transition back to idle, including after a committed touch.
    if (!wasIdle && frame_.has(PV_FLAG_IDLE) && desk_.enabled() && !desk_.state().next_ms)
        deskRefresh_ = true;
    updateDesktop();
}

void App::stepAt(Awake sample, bool advance) {
    const auto before = frame_;
    advanceFrame(sample, advance);
    if (!frame_.adopted || visibility_.hidden()) return;
    if (panel_.view() == View::Journal) panel_.refreshJournal(desk_.state(), desk_.privacyPending());
    syncEcho();
    syncBlow();
    const auto current = static_cast<Time>(sample);
    render();
    if (deskRefresh_ && desktopReady()) {
        // First show and resume have no visible HWND for the pre-paint
        // sampler. Authorize new activity only after an ordinary frame.
        updateDesktop();
        render();
    }
    if (!desk_.hidden()) {
        syncGroundPlay();
        syncChain();
        syncDeskMark();
    }
    syncDeskPrompt();
    animation_.frame(current, before, frame_);
    if (!speechBusy_ && speechEnabled_)
        serviceSpeech(advance && speech_.due(current), advance && safety_.due(current));
    schedule();
}

void App::stopFeedback() {
    if (!feedback_) return;
    feedback_ = PV_EFFECT_NONE;
    if (!testing_) {
        KillTimer(pet_, timerId(effectTimer));
        ShowWindow(effect_, SW_HIDE);
    }
}

void App::feedback() {
    if (!feedback_) return;
    const auto elapsed = now() - effectStart_;
    if (elapsed >= effectDuration || frame_.reduced || gesture_.dragging() || visibility_.hidden()) {
        stopFeedback();
        return;
    }
    const int size = sprite_.width();
    sparkle_.resize(size, std::max(1, size / 2));
    drawFeedback(sparkle_, static_cast<double>(elapsed) / effectDuration, feedback_);
    sparkle_.present(effect_, {origin_.x, std::max(screen_.work.top, origin_.y - size / 3)});
    if (!testing_ && !IsWindowVisible(effect_)) ShowWindow(effect_, SW_SHOWNOACTIVATE);
}

void App::startFeedback(int effect) {
    if (visibility_.hidden() || frame_.reduced ||
        (effect != PV_EFFECT_HEART && effect != PV_EFFECT_SPARK)) return;
    effectStart_ = now();
    feedback_ = effect;
    feedback();
    if (!testing_) SetTimer(pet_, timerId(effectTimer), 24, nullptr);
}

bool App::touch(Ticket ticket) {
    const auto result = core_.commit(ticket);
    if (result < 0) return false;
    // The confirmed ticket, not mouse proximity or the number of DOWN
    // messages, is the core's touch observation. Never count a paired click.
    if (desk_.enabled()) deskRefresh_ = true;
    chain_.committed();
    stopFeedback();
    step();
    if (speechBlocked_) {
        updateSpeech(true);
        schedule();
    }
    if (panel_.view() == View::Chat) panel_.updateStatus(statusLine(core_.life()));
    startFeedback(result);
    return result == PV_PACK_OK || result == PV_EFFECT_HEART || result == PV_EFFECT_SPARK;
}

bool App::resolveClick() {
    if (!testing_) KillTimer(pet_, timerId(clickTimer));
    if (!gesture_.waiting()) return false;
    if (play_.press.ticket) {
        const auto sample = awake();
        if (!play_.press.confirm || sample < play_.press.confirm) return false;
        stepAt(sample, true);
        return !gesture_.waiting() && play_.active();
    }
    const auto delay = gesture_.delay(clickTime());
    if (delay) {
        if (!testing_) require(SetTimer(pet_, timerId(clickTimer), delay, nullptr) != 0, "click timer");
        return false;
    }
    // 确认时窗沿可能刚刚失效，不能等到下一轮 200 ms 检查。
    if (core_.support()) windows_.invalidate();
    step(true);
    if (const auto ticket = gesture_.flush(clickTime())) return touch(ticket);
    step();
    return false;
}

bool App::trackLeave() {
    if (tracking_) return true;
    TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, pet_, 0};
    tracking_ = testing_ || TrackMouseEvent(&tracking) != FALSE;
    return tracking_;
}

bool App::cursorHit() const {
    if (!frame_.adopted || desk_.hidden() || inMenu_ || visibility_.hidden() || gesture_.dragging()) return false;
    if (testing_) return !testCovered_ && testPointer_ && hit(*testPointer_);
    return hit(lastHit_);
}

void App::setHand(bool active) {
    // 只改变本输入队列的光标。其他控件已经换好光标时不可覆盖它。
    if (!testing_ && hand_) {
        if (active && GetCursor() != hand_) previousCursor_ = SetCursor(hand_);
        if (!active && handActive_ && GetCursor() == hand_)
            SetCursor(previousCursor_ ? previousCursor_ : LoadCursorW(nullptr, IDC_ARROW));
    }
    if (!active) previousCursor_ = nullptr;
    handActive_ = active;
}

bool App::hit(Point point) const {
    return !desk_.hidden() && hasInk(sprite_.pixels(), sprite_.width(), point.x - origin_.x, point.y - origin_.y);
}

void App::leaveHover(bool resume) {
    const bool greeting = hover_.leave();
    if (!body_.leave() && !greeting) return;
    const bool advance = resume && !dismissedBlow_ && !visibility_.hidden() && !inMenu_ && !gesture_.held();
    if (advance) step(true);
    if (greeting) core_.event(epoch_, Command::Leave);
    if (advance) step();
}

void App::hover(Point point, WPARAM buttons) {
    if (dismissedBlow_) return;
    if (buttons & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2)) {
        leaveHover(true);
        hover_.ignore(point);
        body_.ignore(point);
        return;
    }
    if (!hit(point)) {
        setHand(false);
        leaveHover(true);
        return;
    }
    if (!inMenu_ && !visibility_.hidden() && trackLeave()) setHand(true);
    const bool watching = play_.active();
    if (tracking_ && body_.enter(point) && setRoam(false)) {
        // Actual local body contact also cancels preparation for a pack
        // that has no hover reaction. A fly-by never cancels lift in air.
        step(true);
    }
    if (watching || play_.active() || hover_.inside()) return;
    if (!frame_.has(PV_FLAG_HOVER_ELIGIBLE) || inMenu_ || visibility_.hidden() ||
        feedback_ || gesture_.waiting() || blowing() || drum_.window() || echoBusy_ || panel_.view() != View::Hidden) {
        hover_.ignore(point);
        return;
    }
    if (!tracking_ || !hover_.enter(point)) return;
    // Advance the previous mode first. Even an unchanged image now has a
    // new deadline. A moving body cannot create another visit on its own.
    step(true);
    if (frame_.has(PV_FLAG_HOVER_ELIGIBLE) && hit(point)) core_.event(epoch_, Command::Hover);
    else hover_.leave();
    step();
}

void App::press(Point point) {
    const auto sample = awake();
    if (discardedPlay_) cancel();
    if (inMenu_ || visibility_.hidden() || desk_.hidden() || !frame_.adopted || gesture_.held() || !hit(point)) return;
    // Capture intent on the displayed frame before a leave, tick, or a prior
    // independent tap can change its zone or invitation phase.
    const auto grip = origin_;
    const auto support = core_.support();
    const auto messageTime = eventTime();
    const auto thresholds = limits();
    if (play_.active() && beginPlay(point, sample, messageTime, thresholds)) return;
    const bool reserved = play_.press.ticket && gesture_.waiting();
    if (chain_.visible()) chain_.beforeProbe(core_, awake(), messageTime);
    const bool paired = reserved && gesture_.pairs(point, messageTime);
    if (testing_ && !paired) ++testPlaySamples_;
    const auto ticket = paired ? Ticket{} :
        core_.probe(frame_, {point.x - grip.x, point.y - grip.y}, sprite_.width());
    if (reserved) {
        // Retain the original system pairing window for a second down.
        // Its UP (or a drag) still follows the ordinary gesture path.
        if (sample >= play_.press.confirm && !gesture_.pairs(point, messageTime)) stepAt(sample, true);
        else core_.cancel(gesture_.take());
        play_.press = {};
    }
    if (deskPrompt_.window()) resetDesktop();
    cancelGroundPlay(); // always probe the actually displayed ordinary frame first
    if (chain_.watching()) {
        // A successful probe owns any pairing now. No reset or step before
        // that probe, even if the local deadline was earlier than the core.
        if (!ticket) chain_.reset(core_);
        else chain_.clear();
        hideChain();
        animation_ = {};
    } else if (marker_) hideChain();
    closeBlow();
    closeEcho(); // CLOSE retains the ticket taken from the displayed frame.
    if ((support && core_.support() != support) || visibility_.hidden()) {
        core_.cancel(ticket);
        return;
    }
    setRoam(false);
    cancelJump(); // only after probing the actual visible pixels
    if (frame_.has(PV_FLAG_ROAM_AIR | PV_FLAG_CROSS_AIR)) windows_.invalidate();
    resetPlay();
    withdrawSpeech();
    leaveHover();
    hover_.ignore(point);
    body_.ignore(point);
    // 以用户看到的举爪帧判定。按下时不推进到下一帧，避免提前点击变成击掌。
    settleIdle();
    if (!testing_) KillTimer(pet_, timerId(clickTimer));
    if (gesture_.waiting() && core_.support()) {
        windows_.invalidate();
        step(true);
        if (!core_.support()) {
            core_.cancel(ticket);
            return;
        }
    }
    const auto time = messageTime;
    const auto pending = gesture_.ticket();
    const auto previous = gesture_.down(point, time, thresholds, ticket);
    if (gesture_.second()) {
        core_.cancel(pending);
        core_.cancel(ticket);
    }
    grabX_ = screen_.scale.points(point.x - grip.x);
    grabY_ = screen_.scale.points(point.y - grip.y);
    speed_.reset(time, {screen_.scale.points(point.x), screen_.scale.points(point.y)});
    if (!testing_) {
        SetCapture(pet_);
        if (GetCapture() != pet_) {
            core_.cancel(previous);
            cancel();
            return;
        }
    }
    if (previous) touch(previous);
    else step();
}

void App::move(Point point, bool finalSample) {
    if (!gesture_.held()) return;
    const auto area = screen_.work;
    const bool outside = point.x < area.left || point.x >= area.right ||
                         point.y < area.top || point.y >= area.bottom;
    if (outside && (testing_ || !MonitorFromPoint({point.x, point.y}, MONITOR_DEFAULTTONULL))) {
        cancel();
        return;
    }
    if (play_.press.beat()) {
        const companion_art::Body body{sprite_.width(), frame_.size, frame_.facing_left != 0};
        if (!body.inside({point.x - origin_.x, point.y - origin_.y})) play_.press.leftCircle = true;
    }
    const bool wasDragging = gesture_.dragging();
    if (gesture_.move(point) && !wasDragging) {
        resetDesktop();
        if (play_.press.ticket) cancelGroundPlay(true);
        discardedPlay_ = false;
        core_.cancel(gesture_.take());
        setHand(false);
        stopFeedback();
        if (panel_.view() == View::Chat) dismiss();
    }
    const auto sample = awake();
    const auto binding = epoch_;
    if (gesture_.dragging()) {
        // The first real move ends the frozen press. Subsequent samples,
        // including button-up, settle the old hold before moving the anchor.
        if (wasDragging) advanceFrame(sample, true);
        else lastTick_ = sample;
    }
    const auto previous = screen_.id;
    const auto dpi = screen_.scale.dpi;
    if (gesture_.dragging() && !testing_ && outside &&
        MonitorFromPoint({point.x, point.y}, MONITOR_DEFAULTTONEAREST) != screen_.id) {
        const auto next = screenNear(point);
        if (!next) {
            cancel();
            return;
        }
        resetDesktop();
        resetPlay();
        screen_ = *next;
        if (fullscreen()) {
            sync(false, visibility_);
            return;
        }
        core_.bounds(screen_);
    }
    // Win32 screen coordinates already increase downwards. Sample the pointer
    // before clamping the pet, and never mix scales across a monitor seam.
    const Vector cursor{screen_.scale.points(point.x), screen_.scale.points(point.y)};
    if (previous != screen_.id || dpi != screen_.scale.dpi) speed_.reset(eventTime(), cursor);
    else speed_.add(eventTime(), cursor);
    if (!gesture_.dragging() || !current(binding) || visibility_.hidden()) return;
    core_.drag(cursor.x - grabX_, cursor.y - grabY_);
    // A pose triggered only at button-up must never flash on the screen.
    if (!finalSample) stepAt(sample);
    else frame_ = core_.step();
}

void App::releaseCapture() {
    if (testing_ || GetCapture() != pet_) return;
    releasing_ = true;
    ReleaseCapture(); // WM_CAPTURECHANGED 同步送达，正常松手不能撤销刚排队的单击。
    releasing_ = false;
}

void App::release(Point point) {
    const auto sample = awake();
    const auto sent = eventTime();
    const auto binding = epoch_;
    if (!gesture_.held()) return;
    move(point, true);
    if (!current(binding) || !gesture_.held()) return;
    if (play_.press.ticket || discardedPlay_) {
        releasePlay(point, sample, sent);
        return;
    }
    const auto action = gesture_.up();
    releaseCapture();
    if (action == Release::Drop) {
        if (desk_.enabled()) deskRefresh_ = true;
        refreshWindows();
        windows_.sampled(static_cast<Time>(lastTick_));
        core_.release(speed_.release());
    }
    speed_ = {};
    stepAt(action == Release::Drop ? lastTick_ : awake());
    if (action == Release::Chat) command(binding, Command::Open);
    if (action == Release::Pending && !testing_) resolveClick();
}

void App::cancel() {
    const bool played = cancelGroundPlay();
    discardedPlay_ = false;
    const bool marked = chain_.visible() != 0;
    resetChain();
    const bool context = std::exchange(contextPress_, false);
    setHand(false);
    leaveHover(true);
    const bool dragged = gesture_.dragging();
    const bool interrupted = gesture_.held() || gesture_.waiting();
    core_.cancel(gesture_.cancel());
    speed_ = {};
    if (!testing_) KillTimer(pet_, timerId(clickTimer));
    releaseCapture();
    if (dragged) {
        if (!visibility_.hidden()) {
            refreshWindows();
            windows_.sampled(now());
        }
        core_.cancelDrag();
    }
    if (interrupted || context || marked || played) step();
}

void App::show(Epoch epoch, View view) {
    if (!current(epoch)) return;
    cancelGroundPlay();
    resetChain();
    withdrawSpeech();
    if (panel_.view() == view) {
        if (view == View::Chat) {
            step();
            panel_.updateStatus(statusLine(core_.life()));
        }
        panel_.activate();
        return;
    }
    dismiss();
    if (!current(epoch)) return;
    if (view == View::Chat) {
        core_.event(epoch, Command::Open);
        step();
    }
    setRoam(false);
    const auto previous = keys_.finishing ? keys_.window : nullptr;
    panel_.open(pet_, view, frame_.adopted ? core_.name() : L"", screen_, origin_, sprite_.width(),
                view == View::Chat ? statusLine(core_.life()) : L"", core_.identity(),
                view == View::Help && hasInvite(), previous);
    if (previous && !testing_ && (keys_.cancelled || GetForegroundWindow() != panel_.window() ||
                                 !IsChild(panel_.window(), GetFocus()))) {
        dismiss();
        return;
    }
    if (frame_.adopted) step();
    else if (speechEnabled_) schedule();
}

void App::dismiss() {
    const auto previous = panel_.view();
    if (previous == View::Hidden) return;
    if (epoch_ && !visibility_.hidden() && !inMenu_ && !gesture_.held()) settleBoundary();
    panel_.close();
    if (previous == View::Chat) {
        core_.event(epoch_, Command::Close);
        step();
        if (speechBlocked_) {
            updateSpeech(true);
            schedule();
        }
    } else if (frame_.adopted) {
        step();
        if (speechEnabled_) {
            updateSpeech();
            schedule();
        }
    }
}

void App::quit() {
    if (quitting_) return;
    setHand(false);
    quitting_ = true;
    interruptMenu();
    foregroundNotifications(false);
    saveExit();
    if (!testing_) PostQuitMessage(0);
}

void App::command(Epoch epoch, Command code) {
    if (!current(epoch) || inMenu_ || quitting_ || exitStarted_) return;
    if (code == Command::Exit) {
        requestQuit(); // includes the native menu mnemonic and keyboard selection
        return;
    }
    if (journalCommand(code)) return; // Panel generation and child checks only.
    switch (code) {
    case Command::Pat: case Command::Accept: case Command::Walk: case Command::Run:
    case Command::Sit: case Command::Stand: case Command::Echo: case Command::Blow:
    case Command::JumpLeft: case Command::JumpRight: case Command::Keyboard: return;
    default: break;
    }
    cancelGroundPlay();
    resetChain();
    closeBlow();
    if (drum_.window()) closeEcho();
    if (!core_.multi() && (code == Command::Another || code == Command::ConfirmAnother ||
                           code == Command::Adopt)) return;
    if (id(code) >= id(Command::Speak) && id(code) <= id(Command::Examples)) {
        if (code != Command::Examples) settleBoundary();
        changeSpeech(epoch, code);
        return;
    }
    if (visibility_.hidden() && code != Command::Find && code != Command::Exit &&
        code != Command::Pause && code != Command::Resume && code != Command::Small &&
        code != Command::Large && code != Command::Reduce && code != Command::Normal) return;
    leaveHover();
    settleIdle();
    switch (code) {
    case Command::Dismiss:
    case Command::Close:
        if (panel_.view() == View::Adoption) quit();
        else dismiss();
        return;
    case Command::ConfirmAnother:
        if (panel_.view() == View::Another) changeCompanion(epoch, nullptr, panel_.nickname());
        return;
    case Command::Adopt:
    case Command::Save: {
        const bool rename = code == Command::Save;
        if (panel_.view() != (rename ? View::Rename : View::Adoption)) return;
        if (!rename) core_.sync(calendar(), visibility_.mask());
        const auto status = core_.namePet(epoch, rename, panel_.nickname());
        if (status != PV_PACK_OK) {
            panel_.invalid(status);
            return;
        }
        if (!rename) resetCompanion();
        else {
            dismiss();
            step();
            tray(true);
        }
        return;
    }
    default:
        break;
    }
    if (!frame_.adopted) return;
    switch (code) {
    case Command::Open:
        if (desk_.hidden()) return;
        syncLive(calendar(), visibility_.mask());
        if (talkDesktop() || desk_.hidden() || visibility_.hidden() || !current(epoch)) return;
        show(epoch, View::Chat);
        return;
    case Command::Another:
        if (!preview_) show(epoch, View::Another);
        return;
    case Command::Identity:
        if (!preview_) show(epoch, View::Identity);
        return;
    case Command::Rename:
        show(epoch, View::Rename);
        return;
    case Command::Help:
        show(epoch, View::Help);
        return;
    case Command::Greet:
    case Command::Affection:
    case Command::Joke:
        if (panel_.view() == View::Chat) {
            const auto index = id(code) - id(Command::Greet);
            syncLive(calendar(), visibility_.mask());
            auto reply = core_.reply(epoch, index);
            if (!reply) return;
            step();
            panel_.reply(index, std::move(*reply), statusLine(core_.life()));
        }
        return;
    case Command::Find:
        cancel();
        stopFeedback();
        dismiss();
        sync(true, visibility_);
        if (!testing_ && !visibility_.hidden() && !desk_.hidden()) {
            SetWindowPos(pet_, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        return;
    default:
        if (id(code) >= id(Command::Pause) && id(code) <= id(Command::Normal)) {
            if (gesture_.held()) return;
            dismiss();
            if (!current(epoch)) return;
            const auto status = core_.event(epoch, code);
            preferenceNotices_.record(code, status);
            if (code == Command::Reduce && status == PV_PACK_OK) stopFeedback();
            step();
        }
        return;
    }
}

HMENU App::menu() const {
    if (!frame_.adopted || !epoch_ || quitting_ || exitStarted_ || changing_ || visibility_.sleeping())
        return nullptr;
    Menu root(CreatePopupMenu(), DestroyMenu);
    Menu options(CreatePopupMenu(), DestroyMenu);
    require(root && options, "CreatePopupMenu");
    const auto list = root.get();
    const auto settings = options.get();
    const auto submenu = [list](Menu& child, const wchar_t* label) {
        require(AppendMenuW(list, MF_POPUP, reinterpret_cast<UINT_PTR>(child.get()), label) != 0,
                "append submenu");
        (void)child.release(); // The parent now destroys the child menu.
    };
    const auto item = [](HMENU menu, Command code, const wchar_t* label, bool checked = false) {
        require(AppendMenuW(menu, MF_STRING | (checked ? MF_CHECKED : 0), id(code), label) != 0,
                "append menu item");
    };
    if (!preview_ && core_.multi()) {
        // LOCAL's multiple companions are exercised only by the isolated legacy regression.
        Menu companions(CreatePopupMenu(), DestroyMenu);
        require(!!companions, "companion menu");
        const auto people = companions.get();
        item(people, Command::Identity, L"查看身份卡…(&I)");
        item(people, Command::Another, L"再领养一位…(&A)");
        AppendMenuW(people, MF_SEPARATOR, 0, nullptr);
        for (unsigned i = 0; i < roster_.size(); ++i) {
            const auto& row = roster_[i];
            const auto nickname = wide(row.nickname, static_cast<int>(std::strlen(row.nickname)));
            const auto label = std::to_wstring(i + 1) + L"　" + menuText(nickname);
            const UINT flags = MF_STRING | ((row.flags & PV_INSTANCE_ACTIVE) ? MF_CHECKED : 0u);
            require(AppendMenuW(people, flags, companionBase + i, label.c_str()) != FALSE,
                    "companion entry");
        }
        if (roster_.empty())
            AppendMenuW(people, MF_STRING | MF_GRAYED, 0, L"暂时无法读取伙伴列表");
        const auto pos = GetMenuItemCount(list);
        submenu(companions, L"我的伙伴(&M)");
        if (visibility_.hidden()) EnableMenuItem(list, static_cast<UINT>(pos), MF_BYPOSITION | MF_GRAYED);
    } else if (!preview_) {
        item(list, Command::Identity, L"查看身份卡…(&I)");
        if (visibility_.hidden()) EnableMenuItem(list, id(Command::Identity), MF_BYCOMMAND | MF_GRAYED);
    }
    item(list, Command::Rename, L"改名…(&N)");
    item(settings, Command::Small, L"标准大小（96 点）");
    item(settings, Command::Large, L"大一点（104 点）");
    CheckMenuRadioItem(settings, id(Command::Small), id(Command::Large),
                       id(frame_.size == 104 ? Command::Large : Command::Small), MF_BYCOMMAND);
    AppendMenuW(settings, MF_SEPARATOR, 0, nullptr);
    item(settings, frame_.reduced ? Command::Normal : Command::Reduce, L"减弱动效", frame_.reduced != 0);
    speechMenu(settings);
    if (const auto notice = preferenceNotices_.message())
        require(AppendMenuW(settings, MF_STRING | MF_GRAYED, 0, notice) != FALSE, "preference notice");
    submenu(options, L"设置(&O)");
    if (frame_.paused) item(list, Command::Resume, L"恢复自主活动(&A)");
    else item(list, Command::Pause, L"暂停自主活动(&A)");
    item(list, Command::Help, L"手势帮助(&H)");
    item(list, Command::Find, L"找回桌宠(&F)");
    if (visibility_.hidden()) {
        for (auto code : {Command::Rename, Command::Help})
            EnableMenuItem(list, id(code), MF_BYCOMMAND | MF_GRAYED);
    }
    require(AppendMenuW(list, MF_SEPARATOR, 0, nullptr) != FALSE, "management separator");
    item(list, Command::Exit, preview_ ? L"结束预览(&X)" : L"退出 PetVerse(&X)");
    return root.release();
}

namespace {
bool enabledChoice(HMENU list, UINT choice) {
    if (!list || !choice) return false;
    for (int i = 0; i < GetMenuItemCount(list); ++i) {
        // GetMenuState packs a submenu count into its high byte, which
        // aliases MF_SEPARATOR for e.g. the ten-entry speech submenu.
        MENUITEMINFOW item{};
        item.cbSize = sizeof(item);
        item.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_SUBMENU | MIIM_ID;
        if (!GetMenuItemInfoW(list, static_cast<UINT>(i), TRUE, &item)) return false;
        if ((item.fType & MFT_SEPARATOR) || (item.fState & MFS_DISABLED)) continue;
        if (item.hSubMenu) {
            if (enabledChoice(item.hSubMenu, choice)) return true;
        } else if (item.wID == choice) return true;
    }
    return false;
}
}

void App::beginMenu() {
    if (inMenu_ || keys_.window || menuHandoff_ || !frame_.adopted || !epoch_ || changing_ ||
        speechBusy_ || quitting_ || exitStarted_ || visibility_.sleeping()) return;
    menuHandoff_ = true;
    resetDesktop();
    cancelGroundPlay();
    setRoam(false);
    cancelJump();
    closeBlow();
    closeEcho();
    inMenu_ = true;
    ++menuSerial_;
    menuEpoch_ = epoch_;
    menuInvalid_ = false;
    if (!preview_ && core_.multi()) roster_ = core_.companions();
    withdrawSpeech();
    cancel();
    interruptReunion();
    stopFeedback();
    settleIdle();
    resetPlay();
    if (!visibility_.hidden()) {
        const auto delta = consumeAwake(lastTick_, awake(), core_.support() != 0);
        frame_ = core_.step(delta);
        render();
    }
    management_.reset(menu());
    schedule();
}

bool App::endMenu(Epoch epoch, Ticket serial, unsigned choice) {
    if (!inMenu_ || keys_.window || trackingPopup_ || !current(epoch) ||
        epoch != menuEpoch_ || serial != menuSerial_) return false;
    auto original = std::move(management_);
    windows_.invalidate();
    inMenu_ = contextPress_ = false;
    lastTick_ = awake();
    animation_ = {};
    if (!quitting_ && core_.support()) step(); // mandatory independent support check
    bool accepted = !menuInvalid_ && !quitting_ && !syncing_ && current(epoch) &&
                    managementCommand(choice, !preview_ && core_.multi()) &&
                    enabledChoice(original.get(), choice) && enabledChoice(Menu(menu(), DestroyMenu).get(), choice);
    if (accepted && choice >= companionBase) {
        const auto index = choice - companionBase;
        accepted = index < roster_.size();
        if (accepted) {
            const auto target = roster_[index];
            accepted = (target.flags & PV_INSTANCE_ACTIVE) || changeCompanion(epoch, target.instance_id);
        }
    } else if (accepted) command(epoch, static_cast<Command>(choice));
    if (testing_) testLastMenu_ = std::move(original);
    roster_.clear();
    menuHandoff_ = false;
    if (!quitting_ && current(epoch) && !drum_.window() && !blowing()) step();
    return accepted;
}

void App::popup(Point point, bool fromTray) {
    if (inMenu_ || keys_.window) { interruptMenu(); return; }
    if (menuHandoff_ || !frame_.adopted || changing_ || speechBusy_ || syncing_ ||
        (visibility_.hidden() && (!fromTray || visibility_.sleeping()))) return;
    const auto originEpoch = epoch_;
    beginMenu();
    if (!inMenu_) return;
    const auto serial = menuSerial_;
    unsigned choice = 0;
    if (testing_) {
        // No shell UI in a hidden test. Only replace TrackPopupMenuEx's return.
        choice = std::exchange(testMenuReturn_, 0u);
    } else {
        // The layered pet stays nonactivating. A zero-area tool window owns
        // the explicit context menu (including the hidden-pet tray case).
        const auto owner = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"PetVerse", WS_POPUP,
                                           point.x, point.y, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (owner) {
            ShowWindow(owner, SW_SHOWNOACTIVATE);
            if (SetForegroundWindow(owner) && GetForegroundWindow() == owner && !menuInvalid_) {
                trackingPopup_ = true;
                choice = TrackPopupMenuEx(management_.get(), TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON |
                                          TPM_WORKAREA, point.x, point.y, owner, nullptr);
                trackingPopup_ = false;
                if (GetForegroundWindow() != owner) choice = 0;
            }
            PostMessageW(pet_, WM_NULL, 0, 0);
            endMenu(originEpoch, serial, choice);
            DestroyWindow(owner);
        } else endMenu(originEpoch, serial, 0);
    }
    if (testing_) endMenu(originEpoch, serial, choice);
    if (!testing_ && !choice && fromTray && current(originEpoch) && !menuInvalid_ && !quitting_) {
        NOTIFYICONDATAW icon{};
        icon.cbSize = sizeof(icon);
        icon.hWnd = pet_;
        icon.uID = trayId();
        Shell_NotifyIconW(NIM_SETFOCUS, &icon);
    }
}

void App::tray(bool enable) {
    if (testing_ || (!enable && !tray_)) return;
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = pet_;
    icon.uID = trayId();
    if (!enable) {
        Shell_NotifyIconW(NIM_DELETE, &icon);
        tray_ = false;
        return;
    }
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    icon.uCallbackMessage = trayMessage;
    icon.hIcon = assets_.icon ? assets_.icon : LoadIconW(nullptr, IDI_APPLICATION);
    const auto tip = (preview_ ? L"PetVerse 预览 · " : L"PetVerse · ") + core_.name() + L"\n单击找回，右键打开菜单";
    lstrcpynW(icon.szTip, tip.c_str(), static_cast<int>(std::size(icon.szTip)));
    tray_ = Shell_NotifyIconW(tray_ ? NIM_MODIFY : NIM_ADD, &icon) != FALSE;
    if (tray_) {
        icon.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &icon);
    }
}

LRESULT CALLBACK App::procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    if (!app || app->quitting_ || app->changing_) return DefWindowProcW(window, message, wp, lp);
    try {
        return app->handle(window, message, wp, lp);
    } catch (...) {
        app->fault_ = std::current_exception();
        app->quit();
        return 0;
    }
}

LRESULT App::handle(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (taskbarCreated_ && message == taskbarCreated_) {
        shellFullscreen_ = false;
        shellNotifications(true);
        tray_ = false;
        if (frame_.adopted) tray(true);
        refreshVisibility();
        return 0;
    }
    const auto pointerPosition = [&] {
        // WM_MOUSEMOVE 与松手之间分层窗口本身可能移动，用消息生成时的屏幕坐标。
        if (dispatched_ && dispatched_->hwnd == window && dispatched_->message == message)
            return Point{static_cast<int>(dispatched_->pt.x), static_cast<int>(dispatched_->pt.y)};
        return clientToScreen(window, lp);
    };
    switch (message) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST: {
        if (!frame_.adopted || visibility_.hidden() || desk_.hidden()) return HTTRANSPARENT;
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        lastHit_ = {static_cast<int>(p.x), static_cast<int>(p.y)};
        ScreenToClient(window, &p);
        return hasInk(sprite_.pixels(), sprite_.width(), p.x, p.y) ? HTCLIENT : HTTRANSPARENT;
    }
    case WM_SETCURSOR: {
        const bool body = reinterpret_cast<HWND>(wp) == window && LOWORD(lp) == HTCLIENT &&
                          cursorHit() && trackLeave();
        setHand(body);
        return body ? TRUE : FALSE;
    }
    case WM_LBUTTONDOWN:
        if (inMenu_ || keys_.window) { interruptMenu(); return 0; }
        press(pointerPosition());
        return 0;
    case WM_MOUSEMOVE:
        // Queued motion or UP from before this PRESS cannot move, drop or
        // cancel a newer hold, even across the DWORD message clock wrap.
        if (gesture_.held() && play_.press.ticket &&
            !localTime(eventTime(), play_.press.message, clickTime())) return 0;
        if (!gesture_.held()) hover(pointerPosition(), wp);
        else if (wp & MK_LBUTTON) move(pointerPosition());
        else cancel();
        return 0;
    case WM_MOUSELEAVE:
        tracking_ = false;
        setHand(false);
        leaveHover(true);
        return 0;
    case WM_LBUTTONUP:
        if (play_.press.ticket && !localTime(eventTime(), play_.press.message, clickTime())) return 0;
        release(pointerPosition());
        return 0;
    case WM_CAPTURECHANGED:
        // The menu manager may release its own capture on a normal
        // selection. Capture taken by another window is an interruption.
        if (releasing_ || (trackingPopup_ && !lp && !gesture_.held())) break;
        [[fallthrough]];
    case WM_CANCELMODE:
        closeBlow();
        [[fallthrough]];
    case WM_KILLFOCUS:
    case WM_MBUTTONDOWN:
    case WM_XBUTTONDOWN:
        interruptMenu();
        if (cancelJump() && !inMenu_ && !quitting_) step();
        cancel();
        break;
    case WM_ACTIVATEAPP:
        if (!wp && !releasingKeys_) {
            interruptMenu();
            closeBlow(true);
            if (cancelJump() && !inMenu_ && !quitting_) step();
            cancel();
        }
        break;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && keys_.window) { interruptMenu(); return 0; }
        if (wp == VK_ESCAPE && (chain_.watching() || play_.active())) cancel();
        if (wp == VK_ESCAPE && ledge_.enabled()) {
            if (cancelJump() && !inMenu_) step();
        }
        break;
    case WM_RBUTTONUP: {
        // Preserve BUSY through DefWindowProc's synchronous WM_CONTEXTMENU.
        const auto result = DefWindowProcW(window, message, wp, lp);
        contextPress_ = false;
        if (!inMenu_ && !quitting_) step();
        return result;
    }
    case WM_RBUTTONDOWN:
        if (!frame_.adopted || visibility_.hidden() || desk_.hidden()) return 0;
        resetDesktop();
        if (inMenu_ || keys_.window) { interruptMenu(); return 0; }
        cancelGroundPlay();
        menuHandoff_ = true;
        setRoam(false);
        cancelJump();
        closeBlow();
        closeEcho();
        resetPlay();
        withdrawSpeech();
        cancel();
        contextPress_ = true;
        menuHandoff_ = false;
        step();
        interruptReunion();
        return 0;
    case WM_CONTEXTMENU:
        popup(lp == -1 ? origin_ : Point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, false);
        return 0;
    case panelMessage:
        if (!inMenu_ && !menuHandoff_ && current(panel_.epoch_) && panel_.consume(wp, lp)) {
            if (wp == id(Command::Keyboard)) openKeyboard();
            else if (journalCommand(static_cast<Command>(wp))) journalAction(static_cast<Command>(wp));
            else command(panel_.epoch_, static_cast<Command>(wp));
        }
        return 0;
    case WM_TIMER:
        if (wp == startupTimer) {
            if (awaitingDesktop_ && (testing_ ? testSignals_.unlocked : inputDesktopActive())) {
                awaitingDesktop_ = false;
                if (!testing_) KillTimer(window, startupTimer);
                setSource(&Visibility::locked, false);
            }
            return 0;
        }
        if (wp == timerId(displayTimer)) {
            if (!testing_) KillTimer(window, timerId(displayTimer));
            refreshVisibility();
            if (desktopReady()) {
                deskRefresh_ = true;
                step(true);
            }
            return 0;
        }
        if (visibility_.hidden() || inMenu_) return 0;
        if (wp == timerId(clickTimer)) {
            resolveClick();
        } else if (wp == timerId(effectTimer)) {
            feedback();
            if (!feedback_ && deskRefresh_ && desktopReady()) step(true);
        } else if (wp == timerId(tickTimer) && (!gesture_.held() || gesture_.dragging() || core_.support() ||
                                                   play_.press.ticket || discardedPlay_)) {
            timer_ = {};
            step(true);
        }
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
    case WM_TIMECHANGE:
    case WM_SETTINGCHANGE:
        if (pet_ && !syncing_) {
            syncing_ = true;
            resetDesktop();
            interruptMenu();
            if (message == WM_DISPLAYCHANGE) cancel();
            resetChain();
            retireRoam();
            resetPlay();
            withdrawSpeech();
            leaveHover(true);
            if (testing_) sync(false, visibility_);
            else PostMessageW(window, syncMessage, epoch_, 0);
        }
        return 0;
    case syncMessage:
        if (current(wp)) sync(false, visibility_);
        return 0;
    case shellMessage:
        if (wp == ABN_FULLSCREENAPP && !formal()) shellFullscreen_ = lp != 0;
        if (wp == ABN_FULLSCREENAPP || wp == ABN_POSCHANGED) displayHint(false);
        return 0;
    case foregroundMessage:
        if (current(wp)) displayHint(true);
        return 0;
    case WM_WTSSESSION_CHANGE:
        if (wp == WTS_SESSION_LOCK || wp == WTS_SESSION_UNLOCK) {
            if (awaitingDesktop_ && !testing_) KillTimer(window, startupTimer);
            awaitingDesktop_ = false;
            setSource(&Visibility::locked, wp == WTS_SESSION_LOCK);
        }
        return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND) setSource(&Visibility::asleep, true);
        else if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND)
            setSource(&Visibility::asleep, false);
        else if (wp == PBT_POWERSETTINGCHANGE && lp) {
            const auto& setting = *reinterpret_cast<const POWERBROADCAST_SETTING*>(lp);
            if (IsEqualGUID(setting.PowerSetting, GUID_SESSION_DISPLAY_STATUS) &&
                setting.DataLength == sizeof(DWORD)) {
                // DWORD values 0/1/2 (off/on/dimmed), little-endian on x64.
                setSource(&Visibility::displayOff, setting.Data[0] == 0);
            }
        }
        return TRUE;
    case WM_QUERYENDSESSION:
        exitGuard_.session(true);
        if (exitDialog_) PostMessageW(exitDialog_, TDM_CLICK_BUTTON, IDCANCEL, 0);
        return TRUE;
    case WM_ENDSESSION:
        exitGuard_.session(wp != FALSE);
        if (wp && exitDialog_) PostMessageW(exitDialog_, TDM_CLICK_BUTTON, IDCANCEL, 0);
        if (wp) quit();
        return 0;
    case trayMessage:
        if (HIWORD(lp) != trayId()) return 0;
        if (LOWORD(lp) == WM_CONTEXTMENU)
            popup({GET_X_LPARAM(wp), GET_Y_LPARAM(wp)}, true);
        else if (LOWORD(lp) == NIN_SELECT || LOWORD(lp) == NIN_KEYSELECT) {
            interruptMenu();
            command(epoch_, Command::Find);
        }
        return 0;
    case restoreMessage:
        interruptMenu();
        if (!frame_.adopted && visibility_.hidden()) sync(false, visibility_);
        else if (!visibility_.hidden() && panel_.view() != View::Hidden) panel_.activate();
        else command(epoch_, Command::Find);
        return 0;
    case WM_CLOSE:
        requestQuit(); // pet window only, including DefWindowProc's SC_CLOSE
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wp, lp);
}

} // namespace pv
