#include "welcome.hpp"
#include "app.hpp"

namespace pv {
namespace {
constexpr UINT recheck = WM_APP + 18;
thread_local HWND listener = nullptr;

void CALLBACK onForeground(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    if (listener) PostMessageW(listener, recheck, 0, 0);
}

const wchar_t* failure(int status) {
    switch (status) {
    case PV_PACK_MISMATCH: return L"角色包与档案不匹配，请检查文件";
    case PV_PACK_CONFLICT: return L"档案冲突，请检查档案后重启";
    case PV_STORE_CORRUPT: return L"档案损坏，无法打开";
    case PV_STORE_VERSION: return L"档案版本不匹配，无法打开";
    case PV_PACK_INVALID_ARG: return L"档案路径无效，请检查后重试";
    default: return nameError(status);
    }
}

bool empty(const PvIdentity& identity) {
    constexpr PvIdentity zero{};
    return !std::memcmp(&identity, &zero, sizeof(zero));
}

// Avoid creating even an empty file for malformed input. Rust remains the
// authority on names, including trimming and the pack's default nickname.
bool validInput(const std::wstring& name) {
    constexpr auto spaces = L" \t\n\v\f\r\x0085\u00a0\u1680\u2000\u2001\u2002\u2003\u2004\u2005"
                            L"\u2006\u2007\u2008\u2009\u200a\u2028\u2029\u202f\u205f\u3000";
    const auto first = name.find_first_not_of(spaces);
    if (first == std::wstring::npos) return true;
    const auto last = name.find_last_not_of(spaces);
    unsigned count = 0;
    for (auto i = first; i <= last; ++i) {
        const auto c = name[i];
        if (++count > 24 || c < 32 || (c >= 127 && c < 160) || IS_LOW_SURROGATE(c)) return false;
        if (IS_HIGH_SURROGATE(c) && (++i > last || !IS_LOW_SURROGATE(name[i]))) return false;
    }
    return true;
}
} // namespace

std::unique_ptr<Companion> openPreview(const fs::path& pack) {
    auto pet = std::make_unique<Companion>(pack, nullptr);
    pet->core.open(L":memory:", PV_OPEN_PREVIEW);
    return pet;
}

int Welcome::open(const BundledPack& pack, const PvIdentity& expected, const std::wstring& name) {
    auto pet = std::make_unique<Companion>(root_ / pack.folder, pack.id);
    auto& core = pet->core;
    // Repeat the read-only probe after decoding. Open can race another
    // process too, so also check the session before its first life_sync.
    PvIdentity latest{};
    if (const int status = core.localIdentity(profile_, latest)) return status;
    if (std::memcmp(&latest, &expected, sizeof(expected))) return PV_STALE_EPOCH;
    if (!expected.epoch) {
        refresh();
        if (!shown_ || done_ || !committing_) return PV_PACK_REJECTED;
    }
    if (const int status = core.openStatus(profile_, PV_OPEN_SINGLE)) return status;
    const auto actual = core.identity();
    if (std::strcmp(actual.pack_id, pack.id)) return PV_PACK_MISMATCH;
    if (actual.epoch != expected.epoch || std::strcmp(expected.instance_id, actual.instance_id))
        return PV_STALE_EPOCH;
    if (!expected.epoch) {
        refresh();
        if (!shown_ || done_ || !committing_) return PV_PACK_REJECTED;
        const auto clock = testing_ ? testClock_ : systemCalendar();
        if (!clock.reliable || !core.sync(clock, 0)) return PV_LIFE_STORAGE;
        if (const int status = core.namePet(0, false, name)) return status;
        const auto saved = core.identity();
        if (!saved.epoch || !saved.instance_id[0] || std::strcmp(saved.pack_id, pack.id))
            return PV_STALE_EPOCH;
    }
    ready_ = std::move(pet);
    done_ = true;
    return PV_PACK_OK;
}

void Welcome::begin() {
    Core probe(executableDir() / L"pet_core.dll");
    PvIdentity identity{};
    if (const int status = probe.localIdentity(profile_, identity))
        throw std::runtime_error(utf8(failure(status)));
    if (!empty(identity)) {
        for (const auto& pack : bundledPacks) {
            if (!std::strcmp(pack.id, identity.pack_id) && identity.epoch && identity.instance_id[0]) {
                if (const int status = open(pack, identity, {}))
                    throw std::runtime_error(utf8(failure(status)));
                return;
            }
        }
        throw std::runtime_error("unknown local companion");
    }
    for (size_t i = 0; i < portraits_.size(); ++i) {
        Core definition(executableDir() / L"pet_core.dll");
        const auto& pack = bundledPacks[i];
        portraits_[i].load(definition, root_ / pack.folder, pack.id);
    }
    create();
    refresh(true);
}

void Welcome::submit() {
    if (done_ || committing_ || composing_ || !shown_ || choice_ < 0 ||
        !IsWindowEnabled(child(Confirm))) return;
    committing_ = true;
    EnableWindow(child(Confirm), FALSE);
    const auto name = nickname();
    try {
        if (!validInput(name)) error_ = L"昵称最多 24 个字，请检查后重试";
        else error_ = failure(open(bundledPacks[static_cast<size_t>(choice_)], {}, name));
    } catch (const std::exception&) {
        error_ = L"角色包加载失败，请检查后重试";
    }
    committing_ = false;
    if (!done_) {
        update();
        if (shown_ && !testing_ && GetForegroundWindow() == window_) SetFocus(edit_);
    }
}

void Welcome::create() {
    const auto module = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = module;
    wc.lpfnWndProc = procedure;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(module, MAKEINTRESOURCEW(1));
    wc.lpszClassName = testing_ ? L"PetVerse.Test.Welcome" : welcomeClass;
    wc.style = CS_DROPSHADOW;
    require(RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS, "welcome class");
    layout_ = true;
    window_ = CreateWindowExW(WS_EX_CONTROLPARENT | WS_EX_APPWINDOW, wc.lpszClassName,
        L"PetVerse · 选一位桌面伙伴 · 领养后暂时不能更换伙伴",
        WS_POPUP | WS_SYSMENU | WS_CLIPCHILDREN, 0, 0, 1, 1, nullptr, nullptr, module, this);
    require(window_ != nullptr, "welcome window");
    const auto add = [&](int code, const wchar_t* kind, const wchar_t* title, DWORD flags) {
        auto control = CreateWindowExW(0, kind, title, WS_CHILD | WS_VISIBLE | flags,
            0, 0, 0, 0, window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(code)), module, nullptr);
        require(control && SetWindowSubclass(control, childProcedure, 1, reinterpret_cast<DWORD_PTR>(this)),
                "welcome control");
        return control;
    };
    constexpr DWORD key = WS_TABSTOP | BS_OWNERDRAW;
    add(Star, L"BUTTON", L"", key);
    add(Rain, L"BUTTON", L"", key);
    // A genuine STATIC immediately preceding the EDIT supplies its accessible name.
    add(NameLabel, L"STATIC", L"昵称（选填）", SS_OWNERDRAW);
    edit_ = add(Name, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL);
    SendMessageW(edit_, EM_SETLIMITTEXT, 128, 0);
    add(Confirm, L"BUTTON", L"确认领养", key | WS_DISABLED);
    add(Cancel, L"BUTTON", L"取消领养并退出", key);
    update();
    if (!testing_) {
        session_ = WTSRegisterSessionNotification(window_, NOTIFY_FOR_THIS_SESSION) != FALSE;
        power_ = RegisterPowerSettingNotification(window_, &GUID_SESSION_DISPLAY_STATUS,
                                                   DEVICE_NOTIFY_WINDOW_HANDLE);
        listener = window_;
        foreground_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
            nullptr, onForeground, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    }
    layout_ = false;
}

Welcome::~Welcome() {
    layout_ = true;
    if (listener == window_) listener = nullptr;
    if (foreground_) UnhookWinEvent(foreground_);
    if (session_) WTSUnRegisterSessionNotification(window_);
    if (power_) UnregisterPowerSettingNotification(power_);
    if (window_) DestroyWindow(window_);
    if (font_) DeleteObject(font_);
}

std::unique_ptr<Companion> Welcome::run() {
    begin();
    MSG message{};
    while (!done_ && !fault_) {
        const int status = GetMessageW(&message, nullptr, 0, 0);
        require(status != -1, "welcome message loop");
        if (!status || done_ || fault_) break;
        if (!translate(message, message.message == WM_KEYDOWN && message.wParam == VK_TAB &&
                                GetKeyState(VK_SHIFT) < 0)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (fault_) std::rethrow_exception(fault_);
    return std::move(ready_);
}

void Welcome::refresh(bool activate) {
    if (!window_ || layout_ || done_) return;
    const bool active = testing_ ? testInput_ : inputDesktopActive();
    Point center{};
    RECT current{};
    if (!testing_ && background_.width() && GetWindowRect(window_, &current))
        center = {static_cast<int>((current.left + current.right) / 2),
                  static_cast<int>((current.top + current.bottom) / 2)};
    const auto monitor = testing_ ? std::optional<Monitor>{screen_} : screenNear(center);
    visibility_.noScreen = !monitor || monitor->work.width() < 1 || monitor->work.height() < 1;
    if (!visibility_.noScreen) {
        screen_ = *monitor;
        const auto front = testing_ ? testForeground_ : foregroundWindow(screen_);
        visibility_.fullscreen = front.fullscreen(screen_.bounds);
        if (!front.reliable) activate = false;
    }
    const bool visible = active && !visibility_.hidden();
    if (!testing_) {
        // An initial locked desktop can predate WTS registration. Also
        // support shells where the foreground hook is unavailable.
        if (!active || !foreground_ || !session_ || visibility_.noScreen || visibility_.fullscreen)
            SetTimer(window_, 1, 1000, nullptr);
        else KillTimer(window_, 1);
    }
    if (!visible) {
        if (shown_ && !testing_) ShowWindow(window_, SW_HIDE);
        shown_ = false;
        return;
    }
    if (!shown_) {
        position();
        shown_ = true;
        if (!testing_) ShowWindow(window_, activate ? SW_SHOWNORMAL : SW_SHOWNOACTIVATE);
    }
    if (activate && !testing_) SetForegroundWindow(window_);
}

std::wstring Welcome::nickname() const {
    wchar_t name[130]{};
    GetWindowTextW(edit_, name, static_cast<int>(std::size(name)));
    return name;
}

std::wstring Welcome::cue() const {
    if (choice_ < 0) return L"留空使用默认昵称";
    return L"留空就叫「" + portraits_[static_cast<size_t>(choice_)].defaultName + L"」";
}

void Welcome::update() {
    for (int i = 0; i < 2; ++i) {
        const auto index = static_cast<size_t>(i);
        const auto caption = portraits_[index].displayName + L"，" + bundledPacks[index].description +
                             (choice_ == i ? L"，已选中" : L"，未选中");
        SetWindowTextW(child(Star + i), caption.c_str());
    }
    const auto text = choice_ < 0 ? L"确认领养" : L"领养" + portraits_[static_cast<size_t>(choice_)].defaultName;
    SetWindowTextW(child(Confirm), text.c_str());
    EnableWindow(child(Confirm), choice_ >= 0 && !committing_);
    SendMessageW(edit_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(cue().c_str()));
    std::wstring title = L"PetVerse · 选一位桌面伙伴 · 领养后暂时不能更换伙伴";
    if (error_) title += std::wstring(L" · ") + error_;
    SetWindowTextW(window_, title.c_str());
    if (!layout_ && background_.width()) paint();
}

void Welcome::focus(HWND next) {
    if (!next || !IsWindowEnabled(next)) return;
    keyboard_ = true;
    const auto old = focused_;
    if (!testing_) SetFocus(next);
    focused_ = testing_ ? next : GetFocus();
    if (old) InvalidateRect(old, nullptr, FALSE);
    InvalidateRect(next, nullptr, FALSE);
    if (old == edit_ || next == edit_) paint();
}

bool Welcome::translate(const MSG& key, bool reverse) {
    if (key.message != WM_KEYDOWN || !window_ || (key.hwnd != window_ && !IsChild(window_, key.hwnd)) ||
        composing_ || done_ || !shown_) return false;
    if (key.wParam == VK_ESCAPE) {
        SendMessageW(window_, WM_CLOSE, 0, 0);
        return true;
    }
    if (key.wParam == VK_TAB) {
        focus(GetNextDlgTabItem(window_, key.hwnd == window_ ? nullptr : key.hwnd, reverse));
        return true;
    }
    if ((key.wParam == VK_LEFT || key.wParam == VK_RIGHT) &&
        (key.hwnd == child(Star) || key.hwnd == child(Rain))) {
        focus(key.hwnd == child(Star) ? child(Rain) : child(Star));
        return true;
    }
    if (key.wParam != VK_RETURN && (key.wParam != VK_SPACE || key.hwnd == edit_)) return false;
    if (!(key.lParam & (1L << 30))) {
        const auto button = key.hwnd == edit_ ? child(Confirm) : key.hwnd;
        if (button != window_ && IsWindowEnabled(button)) {
            SendMessageW(button, BM_CLICK, 0, 0);
            // BM_CLICK may synthesize a mouse down. Keyboard activation
            // must leave its focus indicator on the selected card.
            keyboard_ = true;
            InvalidateRect(button, nullptr, FALSE);
        }
    }
    return true;
}

LRESULT CALLBACK Welcome::procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto* self = reinterpret_cast<Welcome*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        self = static_cast<Welcome*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self && !self->fault_) {
        try {
            return self->handle(window, message, wp, lp);
        } catch (...) {
            self->fault_ = std::current_exception();
            if (!self->testing_) PostMessageW(window, WM_NULL, 0, 0);
            return 0;
        }
    }
    return DefWindowProcW(window, message, wp, lp);
}

LRESULT CALLBACK Welcome::childProcedure(HWND control, UINT message, WPARAM wp, LPARAM lp,
                                         UINT_PTR, DWORD_PTR ref) {
    auto& self = *reinterpret_cast<Welcome*>(ref);
    if (message == WM_NCDESTROY) RemoveWindowSubclass(control, childProcedure, 1);
    if (!self.layout_) {
        if ((message == WM_PRINTCLIENT || message == WM_PAINT) && control == self.edit_ &&
            self.focused_ != control && !GetWindowTextLengthW(control)) {
            PAINTSTRUCT ps{};
            const auto dc = message == WM_PAINT ? BeginPaint(control, &ps) : reinterpret_cast<HDC>(wp);
            try {
                self.hint(dc);
            } catch (...) {
                self.fault_ = std::current_exception();
            }
            if (message == WM_PAINT) EndPaint(control, &ps);
            return TRUE;
        }
        if (message == WM_IME_STARTCOMPOSITION || message == WM_IME_ENDCOMPOSITION) {
            self.composing_ = message == WM_IME_STARTCOMPOSITION;
            if (self.testing_) return 0;
        }
        if (message == WM_LBUTTONDOWN) self.keyboard_ = false;
        if (message == WM_SETFOCUS) self.focused_ = control;
        if (message == WM_KILLFOCUS && self.focused_ == control) self.focused_ = nullptr;
        if (message == WM_MOUSEMOVE && self.hot_ != control && control != self.edit_) {
            self.hot_ = control;
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, control, 0};
            if (!self.testing_) TrackMouseEvent(&track);
            InvalidateRect(control, nullptr, FALSE);
        }
        if (message == WM_MOUSELEAVE) {
            if (self.hot_ == control) self.hot_ = nullptr;
            InvalidateRect(control, nullptr, FALSE);
        }
    }
    return DefSubclassProc(control, message, wp, lp);
}

LRESULT Welcome::handle(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_CLOSE:
        if (!committing_) done_ = true;
        return 0;
    case WM_ENDSESSION:
        if (wp) done_ = true;
        return 0;
    case WM_COMMAND: {
        if (layout_ || !shown_ || done_ || committing_ || !lp) return 0;
        const auto code = LOWORD(wp);
        const auto control = reinterpret_cast<HWND>(lp);
        if (control != child(code) || !IsWindowEnabled(control)) return 0;
        if (control == edit_) {
            if (HIWORD(wp) == EN_CHANGE && error_) {
                error_ = nullptr;
                update();
            } else if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) paint();
        } else if (HIWORD(wp) == BN_CLICKED && !composing_) {
            if (code == Star || code == Rain) {
                choice_ = code - Star;
                error_ = nullptr;
                update();
            } else if (code == Confirm) submit();
            else if (code == Cancel) done_ = true;
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (!testing_ && shown_) {
            const auto bounds = rect(Name);
            const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
            if (x >= px(bounds.left - 12) && x < px(bounds.right + 12) &&
                y >= px(bounds.top - 7) && y < px(bounds.bottom + 7)) {
                SetFocus(edit_);
                return 0;
            }
            const auto cursor = clientToScreen(window, lp);
            SendMessageW(window, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(cursor.x, cursor.y));
        }
        return 0;
    case WM_ERASEBKGND: return TRUE;
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (!layout_ && background_.width()) button(item.hwndItem, item.hDC, item.itemState);
        return TRUE;
    }
    case WM_CTLCOLOREDIT: {
        const auto dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, RGB(53, 40, 86));
        SetBkColor(dc, RGB(255, 255, 255));
        return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
    }
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        const auto dc = BeginPaint(window, &ps);
        BitBlt(dc, 0, 0, background_.width(), background_.height(), background_.dc(), 0, 0, SRCCOPY);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        print(reinterpret_cast<HDC>(wp));
        return TRUE;
    case WM_WTSSESSION_CHANGE:
        if (wp == WTS_SESSION_LOCK || wp == WTS_SESSION_UNLOCK) {
            visibility_.locked = wp == WTS_SESSION_LOCK;
            refresh();
        }
        return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND) visibility_.asleep = true;
        if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) visibility_.asleep = false;
        if (wp == PBT_POWERSETTINGCHANGE && lp) {
            const auto& setting = *reinterpret_cast<const POWERBROADCAST_SETTING*>(lp);
            if (IsEqualGUID(setting.PowerSetting, GUID_SESSION_DISPLAY_STATUS) &&
                setting.DataLength == sizeof(DWORD)) visibility_.displayOff = !setting.Data[0];
        }
        refresh();
        return TRUE;
    case WM_DPICHANGED:
        if (!testing_ && !layout_ && lp) {
            const auto& box = *reinterpret_cast<const RECT*>(lp);
            const Point point{static_cast<int>(box.left), static_cast<int>(box.top)};
            const auto target = screenNear(point);
            if (target) {
                screen_ = *target;
                position();
                const auto origin = screen_.work.fit(point.x, point.y, background_.width(), background_.height());
                SetWindowPos(window_, nullptr, origin.x, origin.y, 0, 0,
                             SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        if (!layout_) {
            refresh();
            if (shown_) position();
        }
        return 0;
    case restoreMessage:
        refresh(!visibility_.hidden());
        return 0;
    case recheck:
    case WM_TIMER:
        if (!testing_) {
            if (message == recheck) SetTimer(window, 2, 300, nullptr);
            else if (wp == 2) KillTimer(window, 2);
        }
        refresh();
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}
} // namespace pv
