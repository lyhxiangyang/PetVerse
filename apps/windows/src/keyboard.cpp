#include "app.hpp"
#include <dwmapi.h>

namespace pv {
namespace {
constexpr auto keyboardClass = L"PetVerse.Keyboard";
constexpr int manualId = 302;
constexpr int headingId = 303;
constexpr int manualTitleId = 304;
constexpr auto indexOf(Command code) { return static_cast<unsigned>(id(code)); }
}

bool App::hasInvite() const {
    return core_.info().menu_count && core_.capability(PV_EVT_INVITE_OFFER) == PV_CAP_DIRECT &&
           core_.capability(PV_EVT_INVITE_HIT) == PV_CAP_DIRECT;
}

bool App::keyboardEligible() const {
    if (!current(keys_.epoch) || !epoch_ || !pet_ || !frame_.adopted || desk_.hidden() || quitting_ || exitStarted_ ||
        keys_.cancelled || syncing_ || visibility_.hidden() || panel_.view() != View::Hidden ||
        panel_.window() || trackingPopup_ || management_ || gesture_.held() || gesture_.waiting() ||
        gesture_.ticket() || contextPress_ || prompt_.window() || speechBusy_ || echoBusy_ ||
        drum_.window() || blowing() || play_.active() || play_.press.ticket || discardedPlay_ ||
        feedback_ || (testing_ ? testCaptured_ : GetCapture() != nullptr)) return false;
    if (!testing_) {
        DWORD cloaked = 0;
        if (!IsWindowVisible(pet_) || MonitorFromWindow(pet_, MONITOR_DEFAULTTONULL) != screen_.id ||
            GetDpiForWindow(pet_) != screen_.scale.dpi ||
            FAILED(DwmGetWindowAttribute(pet_, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked)
            return false;
    }
    return !fullscreen() && keysFocused();
}

bool App::keysFocused() const {
    if (!keys_.window || keys_.cancelled) return false;
    if (testing_) return keys_.focus != nullptr;
    return IsWindowVisible(keys_.window) && GetForegroundWindow() == keys_.window &&
           GetActiveWindow() == keys_.window &&
           (GetFocus() == keys_.window || IsChild(keys_.window, GetFocus()));
}

bool App::keyboardLive() const {
    return keys_.serial && keys_.serial == menuSerial_ && keys_.epoch == menuEpoch_ &&
           keyboardCurrent(menuStarted_, awake()) && keyboardEligible();
}

void App::keyFocus(HWND control) {
    if (!control || !IsWindowEnabled(control)) return;
    if (testing_) SendMessageW(control, WM_SETFOCUS, reinterpret_cast<WPARAM>(keys_.focus), 0);
    else if (GetActiveWindow() == keys_.window && GetForegroundWindow() == keys_.window)
        SetFocus(control);
}

void App::openKeyboard() {
    if (testing_) testHandoff_ = "source";
    const auto source = panel_.window();
    const auto generation = panel_.generation_;
    if (!source || panel_.view() != View::Help || panel_.epoch_ != epoch_ || inMenu_ ||
        menuHandoff_ || keys_.window || visibility_.hidden() || quitting_ || syncing_ ||
        (!testing_ && (GetForegroundWindow() != source || GetActiveWindow() != source))) return;

    // Hand focus directly between two windows on this UI thread. The empty,
    // zero-area owner carries no actions. Never call SetForegroundWindow here:
    // another application's activation always wins, including during teardown.
    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = instance;
    wc.lpfnWndProc = keysProcedure;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    wc.lpszClassName = keyboardClass;
    require(RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS, "keyboard class");
    keys_.opening = true;
    keys_.epoch = epoch_;
    menuHandoff_ = true;
    keys_.window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT,
        keyboardClass, L"键盘操作", WS_POPUP | WS_CLIPCHILDREN,
        screen_.work.left, screen_.work.top, 0, 0, pet_, nullptr, instance, this);
    if (testing_) testHandoff_ = "create";
    if (keys_.window) {
        if (testing_) keys_.focus = keys_.window;
        else if (!keys_.cancelled && transferActivation(source, keys_.window))
            keyFocus(keys_.window);
    }
    if (keysFocused() && source == panel_.window() && generation == panel_.generation_ &&
        panel_.view() == View::Help && current(keys_.epoch)) dismiss();
    if (generation != panel_.generation_ || IsWindow(source) || !keyboardEligible() || inMenu_) {
        if (testing_) testHandoff_ = keys_.cancelled ? "interrupted" : !keys_.window ? "window" :
            !keysFocused() ? "focus" : IsWindow(source) ? "help still open" :
            generation != panel_.generation_ ? "generation" : "after-close eligibility";
        closeKeys();
        menuHandoff_ = false;
        if (!quitting_ && !exitStarted_ && !visibility_.hidden()) step();
        return;
    }

    // Only a completed close can create a new offer. No action, direction,
    // target, click ticket or frame is carried across the help boundary.
    inMenu_ = true;
    menuEpoch_ = epoch_;
    keys_.serial = ++menuSerial_;
    menuStarted_ = awake();
    setRoam(false);
    cancelJump();
    frame_ = core_.step();
    menuTouch_ = MenuTouch(frame_, core_.support(), true);
    offerJump();
    frame_ = core_.step();
    render();
    schedule();
    if (testing_) testHandoff_ = "before populate";
    const bool live = keyboardLive();
    if (testing_ && live) testHandoff_ = "populate";
    const bool populated = live && populateKeyboard();
    const bool ready = populated && keyboardLive();
    if (testing_ && populated) testHandoff_ = ready ? "ready" : "after populate";
    keys_.opening = false;
    const auto age = awake() - menuStarted_;
    if (!ready || age >= keyboardLifetime || (!testing_ &&
        !SetTimer(keys_.window, keys_.serial, static_cast<UINT>(keyboardLifetime - age), nullptr)))
        endKeyboard(keys_.epoch, keys_.serial, 0);
}

bool App::populateKeyboard() {
    struct Row { unsigned choice; std::wstring title; bool enabled; };
    std::vector<Row> rows{{indexOf(Command::Open), L"本地互动", true}};
    const bool invite = hasInvite();
    const bool accepting = invite && menuTouch_.intent == PV_INTENT_ACCEPT;
    if (accepting || core_.supports(PV_EVT_TOUCH_PAT))
        rows.push_back({indexOf(menuTouch_.command()),
                        core_.speech(accepting ? PV_SPEECH_ACCEPT_LABEL : PV_SPEECH_PAT_LABEL).text,
                        menuTouch_.intent != 0});
    const bool perform = frame_.has(PV_FLAG_CAN_PERFORM);
    if (invite) rows.push_back({performanceBase, core_.speech(PV_SPEECH_INVITE_LABEL).text, perform});
    if (assets_.blowsBubbles)
        rows.push_back({indexOf(Command::Blow), L"吹泡泡…", canOpenBlow()});
    if (core_.supports(PV_EVT_ECHO_FIRST) && core_.supports(PV_EVT_ECHO_SECOND) &&
        core_.supports(PV_EVT_ECHO_THIRD))
        rows.push_back({indexOf(Command::Echo), L"学节奏…", canOpenEcho()});
    if (formal() && assets_.crossesWindows) {
        rows.push_back({indexOf(Command::JumpLeft), L"向左跳", (jumpOffer_.directions & PV_LEDGE_DIR_LEFT) != 0});
        rows.push_back({indexOf(Command::JumpRight), L"向右跳", (jumpOffer_.directions & PV_LEDGE_DIR_RIGHT) != 0});
    }
    keys_.first = invite ? 1u : 0u;
    const bool manual = manualAllowed() && keys_.first < core_.info().menu_count;
    const int height = 92 + 36 * static_cast<int>(rows.size()) + (manual ? 112 : 0);
    constexpr int width = 264;
    const auto area = screen_.work;
    const auto fit = std::min((area.width() - 8) * 96 / width, (area.height() - 8) * 96 / height);
    if (fit < 60) return false;
    const Scale scale{std::min(screen_.scale.dpi, static_cast<unsigned>(fit))};
    const auto px = [=](int v) { return scale.pixels(v); };
    const auto window = keys_.window;
    keys_.font = uiFont(px(15), FW_NORMAL);
    const auto add = [&](const wchar_t* type, const wchar_t* title, unsigned code, DWORD style,
                         int y, int h, bool enabled = true) {
        const auto child = CreateWindowExW(0, type, title,
            WS_CHILD | WS_VISIBLE | style | (enabled ? 0u : WS_DISABLED), px(12), px(y), px(width - 24), px(h),
            window, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(code)), GetModuleHandleW(nullptr), nullptr);
        require(child != nullptr, "keyboard control");
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(keys_.font), FALSE);
        if (style & WS_TABSTOP)
            require(SetWindowSubclass(child, keyControl, keys_.serial, reinterpret_cast<DWORD_PTR>(this)) != FALSE,
                    "keyboard subclass");
        return child;
    };
    add(L"STATIC", L"键盘操作 · 12 秒内选择", headingId, SS_CENTER, 11, 24);
    int top = 40;
    for (const auto& row : rows) {
        add(L"BUTTON", row.title.c_str(), row.choice, WS_TABSTOP | BS_PUSHBUTTON, top, 32, row.enabled);
        if (row.enabled) keys_.enabled.push_back(row.choice);
        top += 36;
    }
    if (manual) {
        add(L"STATIC", L"包内表演", manualTitleId, SS_LEFT, top + 2, 22);
        keys_.manual = add(L"LISTBOX", L"", manualId,
            WS_TABSTOP | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, top + 25, 80, perform);
        for (unsigned i = keys_.first; i < core_.info().menu_count; ++i) {
            const auto name = core_.text(PV_TEXT_MENU_LABEL, i);
            const auto pos = SendMessageW(keys_.manual, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
            require(pos == static_cast<LRESULT>(i - keys_.first) &&
                    SendMessageW(keys_.manual, LB_SETITEMDATA, pos, performanceBase + i) != LB_ERR, "manual index");
            if (perform) keys_.enabled.push_back(performanceBase + i);
        }
        SendMessageW(keys_.manual, LB_SETCURSEL, 0, 0);
        top += 112;
    }
    add(L"BUTTON", L"取消", indexOf(Command::Dismiss), WS_TABSTOP | BS_PUSHBUTTON, top + 4, 32);
    const auto point = area.fit(area.left + (area.width() - px(width)) / 2,
                                area.top + (area.height() - px(height)) / 2, px(width), px(height));
    if (!SetWindowPos(window, nullptr, point.x, point.y, px(width), px(height),
                      SWP_NOZORDER | SWP_NOACTIVATE) || !keysFocused()) return false;
    const auto first = GetDlgItem(window, id(Command::Open));
    keyFocus(first);
    SendMessageW(window, WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS), 0);
    return first && keys_.focus == first && keysFocused();
}

void App::closeKeys() {
    const auto old = std::exchange(keys_, {});
    if (old.window) {
        if (old.serial && !testing_) KillTimer(old.window, old.serial);
        // Destroying our final active owner normally returns activation to
        // the previous program. Do not cancel the just-confirmed jump here.
        releasingKeys_ = !testing_ && GetForegroundWindow() == old.window;
        DestroyWindow(old.window);
        releasingKeys_ = false;
    }
    if (old.font) DeleteObject(old.font);
}

void App::interruptMenu() {
    if (keys_.window || keys_.opening) {
        keys_.cancelled = true;
        if (!keys_.opening && !keys_.finishing) endKeyboard(keys_.epoch, keys_.serial, 0);
    } else if (inMenu_) {
        menuInvalid_ = true;
        if (trackingPopup_) EndMenu();
    }
}

bool App::activateKey(unsigned choice, Epoch epoch, Ticket serial, const MenuTouch& contact) {
    if (!keyboardLive() || inMenu_ || !keys_.finishing || epoch != keys_.epoch || serial != keys_.serial)
        return false;
    if (choice == indexOf(Command::Open)) {
        command(epoch, Command::Open);
        return panel_.view() == View::Chat;
    }
    if (choice == indexOf(Command::Blow)) {
        menuHandoff_ = false;
        return openBlow(epoch, serial);
    }
    if (choice == indexOf(Command::Echo))
        return canOpenEcho() && echoInput(epoch, 0, PV_ECHO_OPEN) && drum_.window();
    if (choice == indexOf(Command::Pat) || choice == indexOf(Command::Accept)) {
        if (!contact.matches(choice, frame_, core_.support())) return false;
        if (testing_) ++testPlaySamples_;
        const auto ticket = core_.intent(contact.shown, contact.intent);
        return ticket && touch(ticket);
    }
    if (choice < performanceBase || choice >= performanceBase + core_.info().menu_count ||
        !frame_.has(PV_FLAG_CAN_PERFORM)) return false;
    const auto index = choice - performanceBase;
    if (!(index == 0 && hasInvite()) && !manualAllowed()) return false;
    if (!core_.perform(epoch, index)) return false;
    step();
    return true;
}

bool App::endKeyboard(Epoch epoch, Ticket serial, unsigned choice) {
    if (!inMenu_ || !keys_.window || keys_.opening || keys_.finishing || !current(epoch) ||
        !serial || keys_.serial != serial || keys_.epoch != epoch || menuSerial_ != serial) return false;
    keys_.finishing = true;
    const auto contact = std::exchange(menuTouch_, {});
    const bool allowed = choice && std::find(keys_.enabled.begin(), keys_.enabled.end(), choice) !=
                                  keys_.enabled.end() && keyboardLive();
    // Stop tracking before opening chat, a drum or a bubble. Keep only
    // foreground ownership until that synchronous transfer is complete.
    if (!testing_) KillTimer(keys_.window, serial);
    SetWindowPos(keys_.window, nullptr, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOMOVE);
    windows_.invalidate();
    const bool jump = jumpDirection(choice) != 0;
    const bool picked = allowed && jump && keyboardLive() && chooseJump(choice);
    if (!picked && jumpOffer_.token) ledge_.send(core_, PV_LEDGE_CANCEL, jumpOffer_.token);
    jumpOffer_ = {};
    inMenu_ = false;
    lastTick_ = awake();
    animation_ = {};
    if (!quitting_ && !syncing_ && !exitStarted_ && core_.support()) step();
    const bool accepted = picked || (allowed && !jump && activateKey(choice, epoch, serial, contact));
    closeKeys();
    menuHandoff_ = false;
    if (!quitting_ && !syncing_ && current(epoch) && !drum_.window() && !blowing()) step();
    return accepted;
}

LRESULT CALLBACK App::keyControl(HWND child, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR serial, DWORD_PTR data) {
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(child, keyControl, serial);
    auto& app = *reinterpret_cast<App*>(data);
    auto& keys = app.keys_;
    if (keys.window && keys.serial == serial && !keys.finishing && GetParent(child) == keys.window) {
        try {
            if (msg == WM_SETFOCUS) keys.focus = child;
            if (msg == BM_CLICK && child != keys.manual) {
                const auto* queued = app.dispatched_;
                if (IsWindowEnabled(child) && !(queued && queued->hwnd == child && queued->message == BM_CLICK))
                    SendMessageW(keys.window, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(child), BN_CLICKED),
                                 reinterpret_cast<LPARAM>(child));
                return 0;
            }
            if (msg == WM_LBUTTONUP) {
                keys.releasing = true;
                const auto result = DefSubclassProc(child, msg, wp, lp);
                if (keys.serial == serial) keys.releasing = false;
                return result;
            }
            if ((msg == WM_KILLFOCUS && reinterpret_cast<HWND>(wp) != keys.window &&
                 !IsChild(keys.window, reinterpret_cast<HWND>(wp))) || msg == WM_CANCELMODE ||
                (msg == WM_CAPTURECHANGED && (!keys.releasing || lp) && !IsChild(keys.window, reinterpret_cast<HWND>(lp)))) {
                app.interruptMenu();
                return 0;
            }
            if (msg == WM_KEYDOWN) {
                if (wp == VK_ESCAPE) { app.interruptMenu(); return 0; }
                if (wp == VK_TAB || (child != keys.manual && (wp == VK_UP || wp == VK_DOWN))) {
                    const bool reverse = wp == VK_UP || (wp == VK_TAB && !app.testing_ && GetKeyState(VK_SHIFT) < 0);
                    app.keyFocus(GetNextDlgTabItem(keys.window, child, reverse));
                    return 0;
                }
                if (wp == VK_RETURN || wp == VK_SPACE) {
                    if (!(lp & (LPARAM{1} << 30)) && keys.focus == child) {
                        if (child == keys.manual)
                            SendMessageW(keys.window, WM_COMMAND, MAKEWPARAM(manualId, LBN_DBLCLK),
                                         reinterpret_cast<LPARAM>(child));
                        else SendMessageW(child, BM_CLICK, 0, 0);
                    }
                    return 0;
                }
            }
        } catch (...) {
            app.fault_ = std::current_exception();
            app.quit();
            return 0;
        }
    }
    return DefSubclassProc(child, msg, wp, lp);
}

LRESULT CALLBACK App::keysProcedure(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    if (!app || window != app->keys_.window || app->keys_.finishing)
        return DefWindowProcW(window, msg, wp, lp);
    auto& keys = app->keys_;
    try {
        if ((msg == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE) ||
            ((msg == WM_ACTIVATEAPP || msg == WM_SHOWWINDOW || msg == WM_ENABLE) && !wp) ||
            (msg == WM_KILLFOCUS && !IsChild(window, reinterpret_cast<HWND>(wp))) ||
            (msg == WM_KEYDOWN && wp == VK_ESCAPE) || msg == WM_CLOSE || msg == WM_CANCELMODE ||
            msg == WM_CAPTURECHANGED || msg == WM_DPICHANGED || msg == WM_DISPLAYCHANGE) {
            if (app->testing_) app->testInterruption_ = msg;
            app->interruptMenu();
            return 0;
        }
        if (msg == WM_TIMER && wp == keys.serial && !keys.opening) {
            const auto age = app->awake() - app->menuStarted_;
            if (age >= keyboardLifetime || (!app->testing_ &&
                !SetTimer(window, wp, static_cast<UINT>(keyboardLifetime - age), nullptr)))
                app->interruptMenu();
            return 0;
        }
        if (msg == WM_COMMAND && !keys.opening && lp) {
            const auto child = reinterpret_cast<HWND>(lp);
            if (child != GetDlgItem(window, LOWORD(wp)) || !IsWindowEnabled(child)) return 0;
            unsigned choice = LOWORD(wp);
            if (child == keys.manual) {
                if (HIWORD(wp) != LBN_DBLCLK) return 0;
                const auto pos = SendMessageW(child, LB_GETCURSEL, 0, 0);
                if (pos == LB_ERR) return 0;
                choice = performanceBase + keys.first + static_cast<unsigned>(pos);
                if (SendMessageW(child, LB_GETITEMDATA, pos, 0) != static_cast<LRESULT>(choice)) return 0;
            } else if (HIWORD(wp) != BN_CLICKED) return 0;
            app->endKeyboard(keys.epoch, keys.serial, choice);
            return 0;
        }
    } catch (...) {
        app->fault_ = std::current_exception();
        app->quit();
        return 0;
    }
    return DefWindowProcW(window, msg, wp, lp);
}

} // namespace pv
