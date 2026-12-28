#include "app.hpp"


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

App::~App() {
    quitting_ = true;
    foregroundNotifications(false);
    saveExit();
    if (sessionNotification_) WTSUnRegisterSessionNotification(pet_);
    if (displayNotification_) UnregisterPowerSettingNotification(displayNotification_);
    if (shellNotification_) shellNotifications(false);
    setHand(false);
    panel_.close();
    tray(false);
    if (effect_) DestroyWindow(effect_);
    if (pet_) DestroyWindow(pet_);
}

void App::start() {
    prompt_.owner_ = this;
    if (const auto screen = monitorAt({0, 0})) screen_ = *screen;
    else visibility_.noScreen = true;
    visibility_.fullscreen = !visibility_.noScreen && fullscreen();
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
    }
    step();
    updateSpeech(true);
    schedule();
    if (frame_.adopted) tray(true);
    else if (!visibility_.hidden()) show(View::Adoption);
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
        dispatched_ = &message;
        if (!prompt_.translate(message) && !panel_.translate(message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        serviceTimer();
        dispatched_ = nullptr;
        check();
    }
    if (!exitStarted_) saveExit();
    check();
    return 0;
}

// next_ms == 0 suppresses the timer, not the passage of time. Settle once
// before an event changes the paused/chat state, while autonomy is still off.
Time App::settleIdle() {
    if (!frame_.adopted || frame_.next_ms || gesture_.held() || visibility_.hidden()) return 0;
    const Time current = now();
    const Time elapsed = current - lastTick_;
    if (elapsed) frame_ = core_.step(elapsed);
    lastTick_ = current;
    return elapsed;
}

void App::render() {
    if (visibility_.hidden()) return;
    const auto scale = screen_.scale;
    const int side = scale.pixels(frame_.size);
    const bool pressed = gesture_.held() && !gesture_.dragging();
    const bool left = frame_.facing_left != 0;
    const Point point{scale.pixels(frame_.x), scale.pixels(frame_.y)};
    const bool moved = origin_.x != point.x || origin_.y != point.y;
    const auto key = std::make_tuple(side, frame_.physical, left, pressed);
    if (dispatched_ && (moved || key != painted_)) {
        // Only suppress synthetic hover using the already-dispatched message.
        const auto pos = dispatched_->pt;
        const Point cursor{static_cast<int>(pos.x), static_cast<int>(pos.y)};
        if ((moved || !hit(cursor)) && cursor.x >= point.x && cursor.x < point.x + side &&
            cursor.y >= point.y && cursor.y < point.y + side) hover_.ignore(cursor);
    }
    if (key != painted_) {
        sprite_.resize(side, side);
        rasterize(assets_.atlas, frame_.physical, sprite_.pixels(), side, left, pressed);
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

void App::refreshWindows() {
    if (testing_) {
        ++testReads_;
        if (testWindows_) core_.windows(*testWindows_);
        else core_.windows({});
    } else {
        core_.windows(desktopWindows(screen_));
    }
}

bool App::pendingHighFive() const {
    // Preserve the pose that was clicked until a double-click is ruled out.
    // A tap before the paw goes up is a pat, even if its timer expires later.
    // A late hit stays valid. Geometry checks still run on a ledge.
    return gesture_.waiting() && gesture_.ticket() && frame_.has(PV_FLAG_INVITING);
}

Time App::nextWake(Time current) const {
    if (!frame_.adopted || visibility_.hidden() || inMenu_) return 0;
    if (gesture_.held() && !gesture_.dragging())
        return windows_.delay(current, 0, core_.support() != 0, false);
    const auto speech = earlier(speech_.remaining(current), safety_.remaining(current));
    const Time frameDelay = pendingHighFive() ? 0 : earlier(animation_.remaining(current), speech);
    return windows_.delay(current, frameDelay, core_.support() != 0, frame_.has(PV_FLAG_AIRBORNE));
}

void App::schedule() {
    const Time current = now();
    const Time delay = nextWake(current);
    if (!testing_) {
        if (!delay) KillTimer(pet_, tickTimer);
        else {
            if (!timer_.due(current) && timer_.remaining(current) == delay) return;
            require(SetTimer(pet_, tickTimer, delay, nullptr) != 0, "pet timer");
        }
    }
    timer_.set(current, delay);
}

void App::serviceTimer() {
    // WM_TIMER has lower priority than input. Service an expired clock
    // after the current gesture, even in a continuous stream of messages.
    if (!quitting_ && !visibility_.hidden() && !inMenu_ && timer_.due(now())) step(true);
}

void App::step(bool advance) {
    const Time current = now();
    const bool pressed = gesture_.held() && !gesture_.dragging();
    const Time delta = advance && !pressed && !pendingHighFive() && !visibility_.hidden()
                           ? current - lastTick_ : 0;
    lastTick_ = current;
    const auto before = frame_;
    const auto ledge = (gesture_.waiting() || pressed) ? core_.support() : 0;
    if (visibility_.hidden() || inMenu_ || (gesture_.held() && !ledge)) {
        frame_ = core_.step(delta);
    } else {
        frame_ = windows_.advance(core_, frame_.has(PV_FLAG_AIRBORNE), current, delta,
                                  [this] { refreshWindows(); });
    }
    if (!frame_.adopted || visibility_.hidden()) return;
    if (ledge && ledge != core_.support()) {
        // 窗沿被挡住或消失。收回待判定的单击，避免落地后补一次触摸。
        core_.cancel(gesture_.cancel());
        speed_ = {};
        releaseCapture();
        if (!testing_) KillTimer(pet_, clickTimer);
    }
    animation_.frame(current, before, frame_);
    render();
    if (!speechBusy_ && speechEnabled_)
        serviceSpeech(advance && speech_.due(current), advance && safety_.due(current));
    schedule();
}

void App::stopFeedback() {
    if (!feedback_) return;
    feedback_ = false;
    if (!testing_) {
        KillTimer(pet_, effectTimer);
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
    drawFeedback(sparkle_, static_cast<double>(elapsed) / effectDuration);
    sparkle_.present(effect_, {origin_.x, std::max(screen_.work.top, origin_.y - size / 3)});
    if (!testing_ && !IsWindowVisible(effect_)) ShowWindow(effect_, SW_SHOWNOACTIVATE);
}

void App::startFeedback() {
    if (visibility_.hidden() || frame_.reduced || !frame_.has(PV_FLAG_PAT)) return;
    effectStart_ = now();
    feedback_ = true;
    feedback();
    if (!testing_) SetTimer(pet_, effectTimer, 24, nullptr);
}

bool App::touch(Ticket ticket) {
    stopFeedback();
    const auto result = core_.commit(ticket);
    step();
    if (speechBlocked_) {
        updateSpeech(true);
        schedule();
    }
    if (panel_.view() == View::Chat) panel_.updateStatus(statusLine(core_.life()));
    if (result == PV_TOUCH_PAT_EFFECT) startFeedback();
    return result == PV_PACK_OK || result == PV_TOUCH_PAT_EFFECT;
}

bool App::resolveClick() {
    if (!testing_) KillTimer(pet_, clickTimer);
    if (!gesture_.waiting()) return false;
    const auto delay = gesture_.delay(now());
    if (delay) {
        if (!testing_) require(SetTimer(pet_, clickTimer, delay, nullptr) != 0, "click timer");
        return false;
    }
    // 确认时窗沿可能刚刚失效，不能等到下一轮 200 ms 检查。
    if (core_.support()) windows_.invalidate();
    step(true);
    if (const auto ticket = gesture_.flush(now())) return touch(ticket);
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
    if (!frame_.adopted || inMenu_ || visibility_.hidden() || gesture_.dragging()) return false;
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
    return hasInk(sprite_.pixels(), sprite_.width(), point.x - origin_.x, point.y - origin_.y);
}

void App::leaveHover(bool resume) {
    if (!hover_.leave()) return;
    const bool advance = resume && !visibility_.hidden() && !inMenu_ && !gesture_.held();
    if (advance) step(true);
    core_.event(Command::Leave);
    if (advance) step();
}

void App::hover(Point point, WPARAM buttons) {
    if (buttons & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2)) {
        leaveHover(true);
        hover_.ignore(point);
        return;
    }
    if (!hit(point)) {
        setHand(false);
        leaveHover(true);
        return;
    }
    if (!inMenu_ && !visibility_.hidden() && trackLeave()) setHand(true);
    if (hover_.inside()) return;
    if (!frame_.has(PV_FLAG_HOVER_ELIGIBLE) || inMenu_ || visibility_.hidden() ||
        feedback_ || gesture_.waiting() || panel_.view() != View::Hidden) {
        hover_.ignore(point);
        return;
    }
    if (!tracking_ || !hover_.enter(point)) return;
    // Advance the previous mode first. Even an unchanged image now has a
    // new deadline. A moving body cannot create another visit on its own.
    step(true);
    if (frame_.has(PV_FLAG_HOVER_ELIGIBLE) && hit(point)) core_.event(Command::Hover);
    else hover_.leave();
    step();
}

void App::press(Point point) {
    if (inMenu_ || visibility_.hidden() || !frame_.adopted || gesture_.held() || !hit(point)) return;
    // Capture intent on the displayed frame before a leave, tick, or a prior
    // independent tap can change its zone or invitation phase.
    const auto ticket = core_.probe(frame_, {point.x - origin_.x, point.y - origin_.y}, sprite_.width());
    withdrawSpeech();
    leaveHover();
    hover_.ignore(point);
    // 以用户看到的举爪帧判定。按下时不推进到下一帧，避免提前点击变成击掌。
    settleIdle();
    if (!testing_) KillTimer(pet_, clickTimer);
    if (gesture_.waiting() && core_.support()) {
        windows_.invalidate();
        step(true);
        if (!core_.support()) {
            core_.cancel(ticket);
            return;
        }
    }
    const auto limits = testing_ ? Limits{500, 2, 2, 4, 4} : inputLimits(screen_.scale);
    const auto time = eventTime();
    const auto pending = gesture_.ticket();
    const auto previous = gesture_.down(point, time, limits, ticket);
    if (gesture_.second()) {
        core_.cancel(pending);
        core_.cancel(ticket);
    }
    grabX_ = screen_.scale.points(point.x - origin_.x);
    grabY_ = screen_.scale.points(point.y - origin_.y);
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

void App::move(Point point) {
    if (!gesture_.held()) return;
    const auto area = screen_.work;
    const bool outside = point.x < area.left || point.x >= area.right ||
                         point.y < area.top || point.y >= area.bottom;
    if (outside && (testing_ || !MonitorFromPoint({point.x, point.y}, MONITOR_DEFAULTTONULL))) {
        cancel();
        return;
    }
    const bool wasDragging = gesture_.dragging();
    if (gesture_.move(point) && !wasDragging) {
        core_.cancel(gesture_.take());
        setHand(false);
        stopFeedback();
        if (panel_.view() == View::Chat) dismiss();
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
    if (!gesture_.dragging()) return;
    core_.drag(cursor.x - grabX_, cursor.y - grabY_);
    step(wasDragging);
}

void App::releaseCapture() {
    if (testing_ || GetCapture() != pet_) return;
    releasing_ = true;
    ReleaseCapture(); // WM_CAPTURECHANGED 同步送达，正常松手不能撤销刚排队的单击。
    releasing_ = false;
}

void App::release(Point point) {
    if (!gesture_.held()) return;
    move(point);
    if (!gesture_.held()) return;
    const auto action = gesture_.up();
    releaseCapture();
    if (action == Release::Drop) {
        refreshWindows();
        windows_.sampled(now());
        core_.release(speed_.release());
    }
    speed_ = {};
    step();
    if (action == Release::Chat) command(Command::Open);
    if (action == Release::Pending && !testing_) resolveClick();
}

void App::cancel() {
    setHand(false);
    leaveHover(true);
    const bool dragged = gesture_.dragging();
    const bool interrupted = gesture_.held() || gesture_.waiting();
    core_.cancel(gesture_.cancel());
    speed_ = {};
    if (!testing_) KillTimer(pet_, clickTimer);
    releaseCapture();
    if (dragged) {
        if (!visibility_.hidden()) {
            refreshWindows();
            windows_.sampled(now());
        }
        core_.cancelDrag();
    }
    if (interrupted) step();
}

void App::show(View view) {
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
    if (view == View::Chat) {
        core_.event(Command::Open);
        step();
    }
    panel_.open(pet_, view, frame_.adopted ? core_.name() : L"", screen_, origin_, sprite_.width(),
                view == View::Chat ? statusLine(core_.life()) : L"");
    if (speechEnabled_) schedule();
}

void App::dismiss() {
    const auto previous = panel_.view();
    if (previous == View::Hidden) return;
    panel_.close();
    if (previous == View::Chat) {
        core_.event(Command::Close);
        step();
        if (speechBlocked_) {
            updateSpeech(true);
            schedule();
        }
    } else if (speechEnabled_) {
        updateSpeech();
        schedule();
    }
}

void App::quit() {
    setHand(false);
    quitting_ = true;
    foregroundNotifications(false);
    saveExit();
    if (!testing_) PostQuitMessage(0);
}

void App::command(Command code) {
    if (id(code) >= id(Command::Speak) && id(code) <= id(Command::Examples)) {
        if (code != Command::Examples) settleBoundary();
        changeSpeech(code);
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
    case Command::Exit:
        quit();
        return;
    case Command::Adopt:
    case Command::Save: {
        const bool rename = code == Command::Save;
        if (panel_.view() != (rename ? View::Rename : View::Adoption)) return;
        if (!rename) core_.sync(calendar(), visibility_.mask());
        if (!core_.namePet(rename, panel_.nickname())) {
            panel_.invalid();
            return;
        }
        dismiss();
        step();
        if (!rename) updateSpeech(true);
        tray(true);
        return;
    }
    default:
        break;
    }
    if (!frame_.adopted) return;
    switch (code) {
    case Command::Open:
        core_.sync(calendar(), visibility_.mask());
        show(View::Chat);
        return;
    case Command::Rename:
        show(View::Rename);
        return;
    case Command::Help:
        show(View::Help);
        return;
    case Command::Greet:
    case Command::Affection:
    case Command::Joke:
        if (panel_.view() == View::Chat) {
            const auto index = id(code) - id(Command::Greet);
            core_.sync(calendar(), visibility_.mask());
            auto reply = core_.reply(index);
            step();
            panel_.reply(index, std::move(reply), statusLine(core_.life()));
        }
        return;
    case Command::Find:
        cancel();
        stopFeedback();
        dismiss();
        sync(true, visibility_);
        if (!testing_ && !visibility_.hidden()) {
            SetWindowPos(pet_, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        return;
    case Command::Pat:
        dismiss();
        if (frame_.has(PV_FLAG_TAPPABLE | PV_FLAG_CAN_ACCEPT)) {
            stopFeedback();
            core_.event(Command::Pat);
            step();
            if (speechBlocked_) {
                updateSpeech(true);
                schedule();
            }
            startFeedback();
        }
        return;
    default:
        if (code == Command::Run ||
            (id(code) >= id(Command::Walk) && id(code) <= id(Command::Normal))) {
            if (gesture_.held()) return;
            dismiss();
            if (code == Command::Reduce) stopFeedback();
            core_.event(code);
            step();
        }
        return;
    }
}

HMENU App::menu() const {
    using Menu = std::unique_ptr<std::remove_pointer_t<HMENU>, decltype(&DestroyMenu)>;
    Menu root(CreatePopupMenu(), DestroyMenu);
    Menu shows(CreatePopupMenu(), DestroyMenu);
    Menu options(CreatePopupMenu(), DestroyMenu);
    require(root && shows && options, "CreatePopupMenu");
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
    item(list, Command::Open, L"本地互动(&C)\t双击");
    const auto pat = menuText(core_.text(frame_.has(PV_FLAG_CAN_ACCEPT)
                                    ? PV_TEXT_ACCEPT_LABEL : PV_TEXT_PAT_LABEL)) + L"(&P)";
    item(list, Command::Pat, pat.c_str());
    if (!frame_.has(PV_FLAG_TAPPABLE | PV_FLAG_CAN_ACCEPT))
        EnableMenuItem(list, id(Command::Pat), MF_BYCOMMAND | MF_GRAYED);
    if (frame_.has(PV_FLAG_CAN_WALK)) item(list, Command::Walk, L"沿边走几步(&W)");
    if (frame_.has(PV_FLAG_CAN_RUN)) item(list, Command::Run, L"小跑几步(&R)");
    if (core_.info().menu_count) {
        for (unsigned i = 0; i < core_.info().menu_count; ++i) {
            const auto title = menuText(core_.text(PV_TEXT_MENU_LABEL, i));
            const UINT flags = MF_STRING | (frame_.has(PV_FLAG_CAN_PERFORM) ? 0 : MF_GRAYED);
            require(AppendMenuW(shows.get(), flags, performanceBase + i, title.c_str()) != 0,
                    "append performance");
        }
        submenu(shows, L"表演(&T)");
    }
    item(list, Command::Sit, L"坐下来(&S)");
    item(list, Command::Stand, L"站起来(&U)", frame_.has(PV_FLAG_STANDING));
    AppendMenuW(list, MF_SEPARATOR, 0, nullptr);
    if (frame_.paused) item(list, Command::Resume, L"恢复自主活动(&A)");
    else item(list, Command::Pause, L"暂停自主活动(&A)");
    item(list, Command::Rename, L"修改昵称…(&N)");
    item(settings, Command::Small, L"标准大小（96 点）");
    item(settings, Command::Large, L"大一点（104 点）");
    CheckMenuRadioItem(settings, id(Command::Small), id(Command::Large),
                       id(frame_.size == 104 ? Command::Large : Command::Small), MF_BYCOMMAND);
    AppendMenuW(settings, MF_SEPARATOR, 0, nullptr);
    item(settings, frame_.reduced ? Command::Normal : Command::Reduce, L"减弱动效", frame_.reduced != 0);
    speechMenu(settings);
    submenu(options, L"设置(&O)");
    AppendMenuW(list, MF_SEPARATOR, 0, nullptr);
    item(list, Command::Find, L"找回伙伴(&F)");
    item(list, Command::Help, L"手势帮助(&H)");
    if (visibility_.hidden()) {
        for (auto code : {Command::Open, Command::Sit, Command::Stand, Command::Rename, Command::Help})
            EnableMenuItem(list, id(code), MF_BYCOMMAND | MF_GRAYED);
    }
    item(list, Command::Exit, preview_ ? L"结束预览(&X)" : L"退出 PetVerse(&X)");
    SetMenuDefaultItem(list, id(Command::Open), FALSE);
    return root.release();
}

void App::beginMenu() {
    withdrawSpeech();
    cancel();
    interruptReunion();
    stopFeedback();
    settleIdle();
    inMenu_ = true;
    schedule();
}

bool App::dispatch(unsigned choice) {
    if (choice < performanceBase) {
        command(static_cast<Command>(choice));
        return true;
    }
    const unsigned index = choice - performanceBase;
    if (index >= core_.info().menu_count || !frame_.has(PV_FLAG_CAN_PERFORM) ||
        gesture_.held() || visibility_.hidden()) return false;
    cancel();
    stopFeedback();
    dismiss();
    if (!core_.perform(index)) return false;
    step();
    return true;
}

bool App::endMenu(unsigned choice) {
    inMenu_ = false;
    // Opening a submenu can take longer than a whole performance. Start the
    // selected action at its first frame and recheck the window underneath.
    lastTick_ = now();
    animation_ = {};
    windows_.invalidate();
    if (core_.support()) step();
    const bool dispatched = choice && dispatch(choice);
    if (!quitting_) step();
    return dispatched;
}

void App::popup(Point point, bool fromTray) {
    if (testing_ || !frame_.adopted || inMenu_ ||
        (visibility_.hidden() && (!fromTray || visibility_.sleeping()))) return;
    beginMenu();
    auto list = menu();
    // Keep the pet nonactivating even for a context menu. TPM_RETURNCMD keeps
    // the native modal loop and the application command path separate.
    auto choice = TrackPopupMenuEx(list, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON |
                                   TPM_WORKAREA, point.x, point.y, pet_, nullptr);
    DestroyMenu(list);
    PostMessageW(pet_, WM_NULL, 0, 0);
    endMenu(choice);
    if (!choice && fromTray) {
        NOTIFYICONDATAW icon{};
        icon.cbSize = sizeof(icon);
        icon.hWnd = pet_;
        icon.uID = 1;
        Shell_NotifyIconW(NIM_SETFOCUS, &icon);
    }
}

void App::tray(bool enable) {
    if (testing_ || (!enable && !tray_)) return;
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = pet_;
    icon.uID = 1;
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
    if (!app || app->quitting_) return DefWindowProcW(window, message, wp, lp);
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
        press(pointerPosition());
        return 0;
    case WM_MOUSEMOVE:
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
        release(pointerPosition());
        return 0;
    case WM_CAPTURECHANGED:
        if (!releasing_) cancel();
        break;
    case WM_ACTIVATEAPP:
        if (!wp) cancel();
        break;
    case WM_CANCELMODE:
    case WM_KILLFOCUS:
    case WM_MBUTTONDOWN:
    case WM_XBUTTONDOWN:
        cancel();
        break;
    case WM_RBUTTONDOWN:
        withdrawSpeech();
        cancel();
        interruptReunion();
        return 0;
    case WM_CONTEXTMENU:
        popup(lp == -1 ? origin_ : Point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, false);
        return 0;
    case WM_COMMAND:
        if (!inMenu_) dispatch(LOWORD(wp));
        return 0;
    case WM_TIMER:
        if (wp == displayTimer) {
            if (!testing_) KillTimer(window, displayTimer);
            refreshVisibility();
            return 0;
        }
        if (visibility_.hidden() || inMenu_) return 0;
        if (wp == clickTimer) {
            resolveClick();
        } else if (wp == effectTimer) {
            feedback();
        } else if (wp == tickTimer && (!gesture_.held() || gesture_.dragging() || core_.support())) {
            timer_ = {};
            step(true);
        }
        return 0;
    case WM_DISPLAYCHANGE:
        if (pet_) cancel();
        [[fallthrough]];
    case WM_DPICHANGED:
    case WM_TIMECHANGE:
    case WM_SETTINGCHANGE:
        if (pet_ && !syncing_) {
            withdrawSpeech();
            leaveHover(true);
            syncing_ = true;
            if (testing_) sync(false, visibility_);
            else PostMessageW(window, syncMessage, 0, 0);
        }
        return 0;
    case syncMessage:
        sync(false, visibility_);
        return 0;
    case shellMessage:
        if (wp == ABN_FULLSCREENAPP || wp == ABN_POSCHANGED) displayHint(false);
        return 0;
    case foregroundMessage:
        displayHint(true);
        return 0;
    case WM_WTSSESSION_CHANGE:
        if (wp == WTS_SESSION_LOCK || wp == WTS_SESSION_UNLOCK)
            setSource(&Visibility::locked, wp == WTS_SESSION_LOCK);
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
        return TRUE;
    case WM_ENDSESSION:
        if (wp) quit();
        return 0;
    case trayMessage:
        if (LOWORD(lp) == WM_CONTEXTMENU)
            popup({GET_X_LPARAM(wp), GET_Y_LPARAM(wp)}, true);
        else if (LOWORD(lp) == NIN_SELECT || LOWORD(lp) == NIN_KEYSELECT)
            command(Command::Find);
        return 0;
    case restoreMessage:
        if (!frame_.adopted && visibility_.hidden()) sync(false, visibility_);
        else if (!visibility_.hidden() && panel_.view() != View::Hidden) panel_.activate();
        else command(Command::Find);
        return 0;
    case WM_CLOSE:
        quit();
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wp, lp);
}

} // namespace pv
