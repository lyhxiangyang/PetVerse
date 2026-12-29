#include "app.hpp"
#include "panel_art.hpp"
#include "welcome.hpp"

namespace pv {
namespace {
constexpr auto drumClass = L"PetVerse.Drum";

std::wstring description(const PvEchoState& state) {
    if (state.phase == PV_ECHO_READY) return L"回拍完成，再敲三下试试";
    if (state.phase == PV_ECHO_REPLAYING)
        return L"轮到我啦，已回拍 " + std::to_wstring(state.replay_count) + L" 下，共三下";
    if (state.phase == PV_ECHO_PAUSING) return L"已敲三下，轮到我啦";
    return L"点鼓面或按空格，敲三下。已敲 " + std::to_wstring(state.input_count) + L" 下";
}
}

void Drum::open(App& app, const PvEchoState& state, Point position) {
    require(!window_, "duplicate echo window");
    app_ = &app;
    epoch_ = app.epoch_;
    scale_ = app.screen_.scale;
    origin_ = position;
    const auto pack = utf8(app.core_.text(PV_TEXT_ID));
    theme_ = pack == bundledPacks[0].id ? DrumTheme::Moon :
             pack == bundledPacks[1].id ? DrumTheme::Rain : DrumTheme::Neutral;

    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW info{};
    info.cbSize = sizeof(info);
    info.hInstance = instance;
    info.style = CS_DROPSHADOW;
    info.lpfnWndProc = procedure;
    info.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    info.lpszClassName = drumClass;
    require(RegisterClassExW(&info) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS, "drum class");
    const auto width = px(drumWidth), height = px(drumHeight);
    window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT, drumClass,
                              L"学节奏", WS_POPUP | WS_CLIPCHILDREN | WS_SYSMENU,
                              position.x, position.y, width, height, app.pet_, nullptr, instance, this);
    require(window_ != nullptr, "drum creation");
    art::Path shape(0, 0);
    shape.rounded(0, 0, drumWidth, drumHeight, 26);
    const auto region = shape.region(scale_, 0);
    if (!SetWindowRgn(window_, region, FALSE)) {
        DeleteObject(region);
        throw std::runtime_error("drum outline");
    }
    const auto add = [&](int code, const wchar_t* title, int x, int y, int w, int h) {
        const bool button = code != Status;
        const auto style = WS_CHILD | WS_VISIBLE | (button ? WS_TABSTOP | BS_OWNERDRAW : SS_OWNERDRAW);
        const auto child = CreateWindowExW(0, button ? L"BUTTON" : L"STATIC", title, style,
            px(x), px(y), px(w), px(h), window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(code)),
            instance, nullptr);
        require(child && (!button || SetWindowSubclass(child, childProcedure, 1,
                reinterpret_cast<DWORD_PTR>(this))), "drum control");
        return child;
    };
    pad_ = add(Pad, L"敲鼓，点鼓面或按空格", 72, 106, 156, 144);
    close_ = add(Close, L"关闭学节奏", 254, 10, 34, 34);
    status_ = add(Status, L"", 12, 46, 276, 58);
    background_.resize(width, height);
    paint();
    update(state, position);
    ready_ = true;
    if (!app.testing_) {
        ShowWindow(window_, SW_SHOWNORMAL);
        SetForegroundWindow(window_);
        if (GetActiveWindow() != window_) {
            action(PV_ECHO_CLOSE);
            return;
        }
    }
    focus(pad_);
}

void Drum::focus(HWND button) {
    if (app_->testing_) focus_ = button;
    else SetFocus(button);
}

void Drum::update(const PvEchoState& state, Point position) {
    if (origin_.x != position.x || origin_.y != position.y) {
        origin_ = position;
        SetWindowPos(window_, nullptr, origin_.x, origin_.y, 0, 0,
                     SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
    }
    if (state.phase == state_.phase && state.input_count == state_.input_count &&
        state.replay_count == state_.replay_count && state.flags == state_.flags) return;
    state_ = state;
    SetWindowTextW(status_, description(state).c_str());
    InvalidateRect(status_, nullptr, FALSE);
    InvalidateRect(pad_, nullptr, FALSE);
    if (!app_->testing_) NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, status_, OBJID_CLIENT, CHILDID_SELF);
}

void Drum::close() {
    const auto previous = std::exchange(window_, nullptr);
    if (!previous) return;
    ready_ = releasing_ = pressed_ = false;
    epoch_ = 0;
    state_ = {};
    space_ = {};
    focus_ = hot_ = pad_ = close_ = status_ = nullptr;
    SetWindowLongPtrW(previous, GWLP_USERDATA, 0);
    DestroyWindow(previous);
}

void Drum::action(unsigned op) {
    if (ready_ && window_) app_->echoInput(epoch_, state_.token, op);
}

void Drum::fail() {
    app_->fault_ = std::current_exception();
    app_->quit();
}

bool Drum::key(HWND target, UINT message, WPARAM wp, LPARAM lp, bool modified) {
    if (message == WM_IME_STARTCOMPOSITION || (message == WM_IME_COMPOSITION && (lp & GCS_COMPSTR))) {
        action(PV_ECHO_CLOSE);
        return true;
    }
    if (message == WM_CHAR) return wp == VK_TAB || wp == VK_ESCAPE || wp == VK_RETURN ||
                                    (target == pad_ && wp == VK_SPACE);
    if (message != WM_KEYDOWN && message != WM_KEYUP) return false;
    if (message == WM_KEYDOWN && wp == VK_ESCAPE && !modified) {
        action(PV_ECHO_CLOSE);
        return true;
    }
    if (wp == VK_TAB && !modified) {
        // With two tab stops, forward and reverse have the same successor.
        if (message == WM_KEYDOWN) focus(target == pad_ ? close_ : pad_);
        return true;
    }
    const bool repeated = (lp & (LPARAM{1} << 30)) != 0;
    if (target == close_ && wp == VK_RETURN && !modified) {
        if (message == WM_KEYDOWN && !repeated) action(PV_ECHO_CLOSE);
        return true;
    }
    if (target != pad_ || wp != VK_SPACE) return false; // native close button keeps Space
    if (message == WM_KEYUP) {
        space_.up();
        pressed_ = false;
        InvalidateRect(pad_, nullptr, FALSE);
    } else if (space_.down(focus_ == pad_, modified, repeated)) {
        pressed_ = true;
        InvalidateRect(pad_, nullptr, FALSE);
        action(PV_ECHO_TAP);
    }
    // Never forward either half of Space to BUTTON. Only physical click,
    // touch/pen promoted to mouse, or accessibility can send BN_CLICKED.
    return true;
}

LRESULT CALLBACK Drum::childProcedure(HWND child, UINT message, WPARAM wp, LPARAM lp,
                                      UINT_PTR, DWORD_PTR ref) {
    auto& drum = *reinterpret_cast<Drum*>(ref);
    if (message == WM_NCDESTROY) RemoveWindowSubclass(child, childProcedure, 1);
    if (!drum.ready_ || (child != drum.pad_ && child != drum.close_))
        return DefSubclassProc(child, message, wp, lp);
    try {
        if (message == WM_SETFOCUS) drum.focus_ = child;
        if (message == WM_KILLFOCUS) {
            drum.focus_ = nullptr;
            drum.space_.up();
            drum.pressed_ = false;
            const auto next = reinterpret_cast<HWND>(wp);
            if (next != drum.window_ && !IsChild(drum.window_, next)) {
                drum.action(PV_ECHO_CLOSE);
                return 0;
            }
        }
        if (message == WM_KEYDOWN || message == WM_KEYUP || message == WM_CHAR ||
            message == WM_IME_STARTCOMPOSITION || message == WM_IME_COMPOSITION) {
            const auto modified = !drum.app_->testing_ && (GetKeyState(VK_CONTROL) < 0 ||
                GetKeyState(VK_MENU) < 0 || GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0 ||
                (wp != VK_TAB && GetKeyState(VK_SHIFT) < 0));
            if (drum.key(child, message, wp, lp, modified)) return 0;
        }
        if (message == WM_MOUSEMOVE && drum.hot_ != child) {
            drum.hot_ = child;
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, child, 0};
            if (!drum.app_->testing_) TrackMouseEvent(&track);
            InvalidateRect(child, nullptr, FALSE);
        }
        if (message == WM_MOUSELEAVE && drum.hot_ == child) {
            drum.hot_ = nullptr;
            InvalidateRect(child, nullptr, FALSE);
        }
        if (message == WM_CANCELMODE || (message == WM_CAPTURECHANGED && !drum.releasing_)) {
            drum.action(PV_ECHO_CLOSE);
            return 0;
        }
        if (message == WM_LBUTTONDBLCLK) message = WM_LBUTTONDOWN;
        if (message == WM_LBUTTONUP) {
            // BUTTON releases capture synchronously before notifying its parent.
            const auto token = drum.state_.token;
            drum.releasing_ = true;
            const auto result = DefSubclassProc(child, message, wp, lp);
            if (token == drum.state_.token) drum.releasing_ = false;
            return result;
        }
        return DefSubclassProc(child, message, wp, lp);
    } catch (...) {
        drum.fail();
        return 0;
    }
}

LRESULT CALLBACK Drum::procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto* drum = reinterpret_cast<Drum*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        drum = static_cast<Drum*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(drum));
    }
    if (!drum) return DefWindowProcW(window, message, wp, lp);
    try {
        return drum->handle(window, message, wp, lp);
    } catch (...) {
        drum->fail();
        return 0;
    }
}

LRESULT Drum::handle(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_COMMAND:
        if (ready_ && lp && HIWORD(wp) == BN_CLICKED) {
            const auto child = reinterpret_cast<HWND>(lp);
            if (child == pad_ && LOWORD(wp) == Pad) action(PV_ECHO_TAP);
            else if (child == close_ && LOWORD(wp) == Close) action(PV_ECHO_CLOSE);
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) action(PV_ECHO_CLOSE);
        return 0;
    case WM_SETFOCUS:
        if (ready_) focus(pad_);
        return 0;
    case WM_KILLFOCUS:
        if (!IsChild(window, reinterpret_cast<HWND>(wp))) action(PV_ECHO_CLOSE);
        return 0;
    case WM_CLOSE: case WM_CANCELMODE: case WM_CAPTURECHANGED: case WM_IME_STARTCOMPOSITION:
    case WM_DISPLAYCHANGE: case WM_DPICHANGED:
        action(PV_ECHO_CLOSE);
        return 0;
    case WM_ERASEBKGND:
        return TRUE;
    case WM_DRAWITEM:
        if (ready_) {
            const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            control(item.hwndItem, item.hDC, item.itemState);
        }
        return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        const auto dc = BeginPaint(window, &ps);
        if (ready_) print(dc, false);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        if (ready_) print(reinterpret_cast<HDC>(wp), (lp & PRF_CHILDREN) != 0);
        return TRUE;
    default:
        return DefWindowProcW(window, message, wp, lp);
    }
}

} // namespace pv
