#include "app.hpp"
#include <dwmapi.h>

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

// The pet is deliberately nonactivating. Check the interactive foreground
// scene and a point on our own body without enumerating any desktop windows.
std::uintptr_t foregroundScene(HWND pet, Point body) {
    const HWND active = GetForegroundWindow();
    if (GetSystemMetrics(SM_REMOTESESSION) || !active || !IsWindowVisible(active) ||
        IsIconic(active) || !IsWindowVisible(pet) || IsIconic(pet)) return 0;
    GUITHREADINFO gui{};
    gui.cbSize = sizeof(gui);
    if (!GetGUIThreadInfo(0, &gui) || gui.hwndCapture ||
        (gui.flags & (GUI_INMOVESIZE | GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE))) return 0;
    DWORD cloaked = 0;
    if (FAILED(DwmGetWindowAttribute(pet, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) ||
        cloaked || WindowFromPoint({body.x, body.y}) != pet) return 0;
    return reinterpret_cast<std::uintptr_t>(active);
}

bool mouseDown() {
    for (int button : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2})
        if (GetAsyncKeyState(button) & 0x8000) return true;
    return false;
}

bool canHover(unsigned action) {
    // The core distinguishes a short autonomous activity from the same
    // performance requested by the user. Moving poses never enter by themselves.
    return action == 1 || (action >= 9 && action <= 11) ||
           action == 15 || action == 16 || action == 19 || (action >= 22 && action <= 26);
}
} // namespace

App::~App() {
    quitting_ = true;
    setHand(false);
    panel_.close();
    tray(false);
    if (effect_) DestroyWindow(effect_);
    if (pet_) DestroyWindow(pet_);
}

void App::start() {
    screen_ = testing_ ? Monitor{nullptr, {0, 0, 1000, 720}, {96}} : monitorAt();
    core_.bounds(screen_);
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = instance;
    wc.lpszClassName = petClass;
    // 让 WM_SETCURSOR 根据正在显示的像素决定。透明处交给下面的窗口。
    wc.hCursor = nullptr;
    wc.hIcon = assets_.icon;
    wc.lpfnWndProc = procedure;
    require(RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS, "pet class");
    pet_ = CreateWindowExW(petStyle, petClass, testing_ ? L"PetVerse test" : L"PetVerse",
                           WS_POPUP, 0, 0, 1, 1,
                           nullptr, nullptr, instance, this);
    require(pet_ != nullptr, "pet window");
    effect_ = CreateWindowExW(petStyle | WS_EX_TRANSPARENT, L"STATIC", nullptr, WS_POPUP,
                              0, 0, 1, 1, pet_, nullptr, instance, nullptr);
    require(effect_ != nullptr, "feedback window");
    if (!testing_) taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    step();
    if (!frame_.adopted) show(View::Adoption);
    else tray(true);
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
        if (!panel_.translate(message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        // WM_TIMER has lower priority than input. Service an expired clock
        // after the current gesture, even in a continuous stream of messages.
        if (!quitting_ && timer_.due(now())) step(true);
        dispatched_ = nullptr;
        check();
    }
    return 0;
}

void App::sync(bool find) {
    syncing_ = false;
    clearPointer();
    if (suspended_) return;
    settleIdle();
    if (!testing_) {
        const int half = sprite_.width() / 2;
        const auto previous = screen_.id;
        const auto dpi = screen_.scale.dpi;
        if (find || !frame_.adopted) screen_ = monitorAt();
        else if (!gesture_.dragging()) screen_ = monitorAt({origin_.x + half, origin_.y + half});
        if (MonitorFromWindow(pet_, MONITOR_DEFAULTTONULL) == screen_.id) {
            if (const auto windowDpi = GetDpiForWindow(pet_)) screen_.scale.dpi = windowDpi;
        }
        if (gesture_.held() && (previous != screen_.id || dpi != screen_.scale.dpi)) speed_ = {};
        if (previous != screen_.id && !gesture_.held()) find = true;
    }
    windows_.invalidate();
    core_.bounds(screen_);
    if (frame_.adopted && find) core_.event(Command::Find);
    step();
    panel_.position(screen_, origin_, sprite_.width());
}

// next_ms == 0 suppresses the timer, not the passage of time. Settle once
// before an event changes the paused/chat state, while autonomy is still off.
Time App::settleIdle() {
    if (!frame_.adopted || frame_.next_ms || gesture_.held()) return 0;
    const Time current = now();
    const Time elapsed = current - lastTick_;
    if (elapsed) frame_ = core_.step(elapsed);
    lastTick_ = current;
    return elapsed;
}

void App::render() {
    const auto scale = screen_.scale;
    const int side = scale.pixels(frame_.size);
    const bool pressed = gesture_.held() && !gesture_.dragging();
    const bool left = frame_.facing_left != 0;
    const Point point{scale.pixels(frame_.x), scale.pixels(frame_.y)};
    const bool moved = origin_.x != point.x || origin_.y != point.y;
    const auto key = std::make_tuple(side, pv_physical_tile(frame_.tile), left, pressed);
    if (dispatched_ && (moved || key != painted_)) {
        // Only suppress synthetic hover using the already-dispatched message.
        // Never feed this point to the chase detector.
        const auto pos = dispatched_->pt;
        const Point cursor{static_cast<int>(pos.x), static_cast<int>(pos.y)};
        if ((moved || !hit(cursor)) && cursor.x >= point.x && cursor.x < point.x + side &&
            cursor.y >= point.y && cursor.y < point.y + side) hover_.ignore(cursor);
    }
    if (key != painted_) {
        sprite_.resize(side, side);
        rasterize(assets_.atlas, frame_.tile, sprite_.pixels(), side, left, pressed);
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

void App::clearPointer() {
    pointer_.clear(core_, frame_);
    foreground_ = 0;
}

PointerSample App::readPointer() {
    // 遮挡检测针对屏幕上已经显示的实心像素。跃起、侧跑时原先
    // 固定的腹部坐标可能透明，此时从本窗位图中就近选取可见点。
    const auto side = sprite_.width();
    int pixel = side * (side * 2 / 3) + side / 2;
    if (side && sprite_.pixels()[pixel].a < 220) {
        int closest = side * side * 2;
        for (int i = 0; i < side * side; ++i) {
            if (sprite_.pixels()[i].a < 220) continue;
            const int dx = i % side - side / 2, dy = i / side - side * 2 / 3;
            if (dx * dx + dy * dy < closest) {
                closest = dx * dx + dy * dy;
                pixel = i;
            }
        }
    }
    if (!side || sprite_.pixels()[pixel].a < 220) return {};
    const Point body{origin_.x + pixel % side, origin_.y + pixel / side};
    const auto scene = testing_ ? (testCovered_ ? 0 : testForeground_) : foregroundScene(pet_, body);
    const auto previous = std::exchange(foreground_, scene);
    if (!scene || (previous && scene != previous) || (testing_ ? testButtons_ : mouseDown()))
        return {};
    Point p{};
    if (testing_) {
        ++testSamples_;
        if (!testPointer_) return {};
        p = *testPointer_;
    } else {
        POINT pos{};
        if (!GetCursorPos(&pos)) return {};
        p = {static_cast<int>(pos.x), static_cast<int>(pos.y)};
    }
    return nearby(p, screen_.work, screen_.scale, frame_);
}

bool App::pendingHighFive() const {
    // Preserve the pose that was clicked until a double-click is ruled out.
    // A tap before the paw goes up is a pat, even if its timer expires later.
    // A late hit stays valid. Geometry checks still run on a ledge.
    return gesture_.waiting() && frame_.action == 21;
}

Time App::nextWake(Time current) const {
    if (!frame_.adopted || suspended_ || inMenu_ || (gesture_.held() && !gesture_.dragging())) return 0;
    const Time frameDelay = pendingHighFive() ? 0 : animation_.remaining(current);
    return windows_.delay(current, earlier(frameDelay, pointer_.remaining(current)),
                          core_.support() != 0, frame_.action);
}

void App::schedule() {
    if (testing_) return;
    const Time current = now();
    const Time delay = nextWake(current);
    if (!delay) {
        KillTimer(pet_, tickTimer);
    } else {
        if (timer_.remaining(current) == delay) return;
        require(SetTimer(pet_, tickTimer, delay, nullptr) != 0, "pet timer");
    }
    timer_.set(current, delay);
}

void App::step(bool advance) {
    const Time current = now();
    const Time delta = advance && !pendingHighFive() ? current - lastTick_ : 0;
    lastTick_ = current;
    const auto before = frame_;
    const auto ledge = gesture_.waiting() ? core_.support() : 0;
    frame_ = suspended_ || inMenu_ || gesture_.held() ? core_.step(delta) :
             windows_.advance(core_, frame_.action, current, delta, [this] { refreshWindows(); });
    if (!frame_.adopted || suspended_) return;
    if (ledge && ledge != core_.support()) {
        // 窗沿被挡住或消失。收回待判定的单击，避免落地后补一次触摸。
        gesture_.cancel();
        if (!testing_) KillTimer(pet_, clickTimer);
    }
    if (before.size != frame_.size) clearPointer();
    const bool allowed = !syncing_ && !inMenu_ && !gesture_.held() && !gesture_.waiting() &&
                         !hover_.inside() && !feedback_ && panel_.view() == View::Hidden &&
                         !frame_.paused && !frame_.reduced;
    pointer_.update(core_, frame_, current, allowed, [this] { return readPointer(); });
    animation_.frame(current, before, frame_);
    render();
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
    if (elapsed >= effectDuration || frame_.reduced || gesture_.dragging()) {
        stopFeedback();
        return;
    }
    const int size = sprite_.width();
    sparkle_.resize(size, std::max(1, size / 2));
    drawFeedback(sparkle_, static_cast<double>(elapsed) / effectDuration);
    sparkle_.present(effect_, {origin_.x, std::max(screen_.work.top, origin_.y - size / 3)});
    if (!testing_ && !IsWindowVisible(effect_)) ShowWindow(effect_, SW_SHOWNOACTIVATE);
}

void App::touch(Command event) {
    settleIdle();
    stopFeedback();
    core_.event(event);
    step();
    if (event != Command::Pat || frame_.reduced || frame_.action != 4) return;
    effectStart_ = now();
    feedback_ = true;
    feedback();
    if (!testing_) SetTimer(pet_, effectTimer, 24, nullptr);
}

void App::resolveClick() {
    if (!testing_) KillTimer(pet_, clickTimer);
    if (!gesture_.waiting()) return;
    const auto delay = gesture_.delay(now());
    if (delay) {
        if (!testing_) require(SetTimer(pet_, clickTimer, delay, nullptr) != 0, "click timer");
        return;
    }
    // 确认时窗沿可能刚刚失效，不能等到下一轮 200 ms 检查。
    if (core_.support()) {
        windows_.invalidate();
        step(true);
    }
    if (const auto event = gesture_.flush(now())) touch(*event);
    else step();
}

bool App::trackLeave() {
    if (tracking_) return true;
    TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, pet_, 0};
    tracking_ = testing_ || TrackMouseEvent(&tracking) != FALSE;
    return tracking_;
}

bool App::cursorHit() const {
    if (!frame_.adopted || inMenu_ || suspended_ || gesture_.dragging()) return false;
    if (testing_) return !testCovered_ && testPointer_ && hit(*testPointer_);
    // 仅处理本窗收到的光标消息。非激活窗口也可命中，浮层遮挡后不接管光标。
    POINT p{};
    return GetCursorPos(&p) && WindowFromPoint(p) == pet_ &&
           hit({static_cast<int>(p.x), static_cast<int>(p.y)});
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
    core_.event(Command::Leave);
    // A genuine leave can re-enable nearby motion. Arm its first interval on
    // this message, without polling now or waiting for the next idle tile.
    if (resume && !suspended_ && !inMenu_ && !gesture_.held()) step(true);
}

void App::hover(Point point, WPARAM buttons) {
    if (buttons & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2)) {
        clearPointer();
        leaveHover();
        hover_.ignore(point);
        return;
    }
    if (!hit(point)) {
        setHand(false);
        leaveHover(true);
        return;
    }
    if (!canHover(frame_.action) || !frame_.adopted || frame_.paused || frame_.reduced || inMenu_ ||
        suspended_ || feedback_ || gesture_.waiting() || panel_.view() != View::Hidden) {
        hover_.ignore(point);
        return;
    }
    if (!hover_.enter(point)) return;
    clearPointer();
    if (!trackLeave()) {
        hover_.leave();
        return;
    }
    // Preserve elapsed time even when the core rate-limits a re-entry.
    frame_ = core_.step(now() - lastTick_);
    if (canHover(frame_.action)) core_.event(Command::Hover);
    else hover_.leave();
    step();
}

void App::press(Point point) {
    if (inMenu_ || suspended_ || !frame_.adopted || gesture_.held() || !hit(point)) return;
    const auto event = touchAt(frame_, {point.x - origin_.x, point.y - origin_.y}, sprite_.width());
    clearPointer();
    leaveHover();
    hover_.ignore(point);
    // 以用户看到的举爪帧判定。按下时不推进到下一帧，避免提前点击变成击掌。
    settleIdle();
    if (!testing_) KillTimer(pet_, clickTimer);
    if (gesture_.waiting() && core_.support()) {
        windows_.invalidate();
        step(true);
        if (!core_.support()) return;
    }
    const auto limits = testing_ ? Limits{500, 2, 2, 4, 4} : inputLimits(screen_.scale);
    const auto time = eventTime();
    const auto previous = gesture_.down(point, time, limits, event);
    grabX_ = screen_.scale.points(point.x - origin_.x);
    grabY_ = screen_.scale.points(point.y - origin_.y);
    speed_.reset(time, {screen_.scale.points(point.x), screen_.scale.points(point.y)});
    if (!testing_) {
        SetCapture(pet_);
        if (GetCapture() != pet_) {
            cancel();
            return;
        }
    }
    if (previous) touch(*previous);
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
        setHand(false);
        stopFeedback();
        if (panel_.view() == View::Chat) dismiss();
    }
    const auto previous = screen_.id;
    const auto dpi = screen_.scale.dpi;
    if (gesture_.dragging() && !testing_ && outside &&
        MonitorFromPoint({point.x, point.y}, MONITOR_DEFAULTTONEAREST) != screen_.id) {
        screen_ = monitorAt(point);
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
    clearPointer();
    leaveHover();
    const bool dragged = gesture_.dragging();
    const bool interrupted = gesture_.held() || gesture_.waiting();
    gesture_.cancel();
    speed_ = {};
    if (!testing_) KillTimer(pet_, clickTimer);
    releaseCapture();
    if (dragged) {
        if (!suspended_) {
            refreshWindows();
            windows_.sampled(now());
        }
        core_.cancelDrag();
    }
    if (interrupted) step();
}

void App::show(View view) {
    if (panel_.view() == view) {
        panel_.activate();
        return;
    }
    dismiss();
    if (view == View::Chat) {
        core_.event(Command::Open);
        step();
    }
    panel_.open(pet_, view, frame_.adopted ? core_.name() : L"", screen_, origin_, sprite_.width());
}

void App::dismiss() {
    const auto previous = panel_.view();
    if (previous == View::Hidden) return;
    panel_.close();
    if (previous == View::Chat) {
        core_.event(Command::Close);
        step();
    }
}

void App::quit() {
    setHand(false);
    quitting_ = true;
    if (!testing_) PostQuitMessage(0);
}

void App::command(Command code) {
    clearPointer();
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
        if (!core_.namePet(rename, panel_.nickname())) {
            panel_.invalid();
            return;
        }
        dismiss();
        step();
        tray(true);
        return;
    }
    default:
        break;
    }
    if (!frame_.adopted) return;
    switch (code) {
    case Command::Open:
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
            panel_.reply(index, core_.reply(index));
            step();
        }
        return;
    case Command::Find:
        cancel();
        stopFeedback();
        dismiss();
        sync(true);
        if (!testing_) {
            SetWindowPos(pet_, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        return;
    case Command::Pat:
        dismiss();
        touch(Command::Pat);
        return;
    default:
        if (performance(code) || code == Command::Run ||
            (id(code) >= id(Command::Walk) && id(code) <= id(Command::Normal))) {
            if (gesture_.held()) return;
            dismiss();
            if (code == Command::Reduce || performance(code)) stopFeedback();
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
    item(list, Command::Pat, L"摸摸头(&P)\t点头或耳朵");
    item(list, Command::Walk, L"沿边走几步(&W)");
    item(list, Command::Run, L"小跑几步(&R)");
    item(shows.get(), Command::HighFive, L"击掌");
    item(shows.get(), Command::Wash, L"洗脸");
    item(shows.get(), Command::Yawn, L"伸懒腰");
    item(shows.get(), Command::Roll, L"打滚");
    item(shows.get(), Command::Flutter, L"扇翅膀");
    item(shows.get(), Command::Sneeze, L"星星喷嚏");
    submenu(shows, L"表演(&T)");
    item(list, Command::Sit, L"坐下来(&S)");
    item(list, Command::Stand, L"站起来(&U)");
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
    submenu(options, L"外观与动效设置(&O)");
    AppendMenuW(list, MF_SEPARATOR, 0, nullptr);
    item(list, Command::Find, L"找回龙猫(&F)");
    item(list, Command::Help, L"手势帮助(&H)");
    item(list, Command::Exit, L"退出 PetVerse(&X)");
    SetMenuDefaultItem(list, id(Command::Open), FALSE);
    return root.release();
}

void App::beginMenu() {
    cancel();
    stopFeedback();
    settleIdle();
    inMenu_ = true;
    schedule();
}

void App::endMenu(int choice) {
    inMenu_ = false;
    // Opening a submenu can take longer than a whole performance. Start the
    // selected action at its first frame and recheck the window underneath.
    lastTick_ = now();
    animation_ = {};
    windows_.invalidate();
    if (choice) command(static_cast<Command>(choice));
    if (!quitting_) step();
}

void App::popup(Point point, bool fromTray) {
    if (testing_ || !frame_.adopted || inMenu_ || suspended_) return;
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
    const auto tip = L"PetVerse · " + core_.name() + L"\n单击找回，右键打开菜单";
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
    if (taskbarCreated_ && message == taskbarCreated_ && frame_.adopted) {
        tray_ = false;
        tray(true);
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
        else clearPointer();
        break;
    case WM_CANCELMODE:
    case WM_KILLFOCUS:
    case WM_MBUTTONDOWN:
    case WM_XBUTTONDOWN:
        cancel();
        break;
    case WM_RBUTTONDOWN:
        cancel();
        return 0;
    case WM_CONTEXTMENU:
        popup(lp == -1 ? origin_ : Point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, false);
        return 0;
    case WM_COMMAND:
        if (!inMenu_) command(static_cast<Command>(LOWORD(wp)));
        return 0;
    case WM_TIMER:
        if (suspended_ || inMenu_) return 0;
        if (wp == clickTimer) {
            resolveClick();
        } else if (wp == effectTimer) {
            feedback();
        } else if (wp == tickTimer && (!gesture_.held() || gesture_.dragging())) {
            timer_ = {};
            step(true);
        }
        return 0;
    case WM_DISPLAYCHANGE:
        if (pet_) cancel();
        [[fallthrough]];
    case WM_DPICHANGED:
    case WM_SETTINGCHANGE:
        if (!testing_ && pet_ && !syncing_) {
            clearPointer();
            syncing_ = true;
            PostMessageW(window, syncMessage, 0, 0);
        }
        return 0;
    case syncMessage:
        sync(false);
        return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND) {
            suspended_ = true;
            cancel();
            stopFeedback();
            schedule();
        } else if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
            suspended_ = false;
            sync(false);
        }
        return TRUE;
    case trayMessage:
        if (LOWORD(lp) == WM_CONTEXTMENU)
            popup({GET_X_LPARAM(wp), GET_Y_LPARAM(wp)}, true);
        else if (LOWORD(lp) == NIN_SELECT || LOWORD(lp) == NIN_KEYSELECT)
            command(Command::Find);
        return 0;
    case restoreMessage:
        if (panel_.view() != View::Hidden) panel_.activate();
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
