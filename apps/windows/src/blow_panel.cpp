#include "app.hpp"
#include "panel_art.hpp"

namespace pv {
namespace {
constexpr auto panelClassName = L"PetVerse.BlowPanel";

const wchar_t* instruction(const PvBubbleState& state) {
    switch (state.phase) {
    case PV_BUBBLE_BLOWING: return L"松开，让泡泡飘起来";
    case PV_BUBBLE_WAIT_WIND: return L"滚一下，或点送风";
    case PV_BUBBLE_LIFTING: return L"接住啦";
    case PV_BUBBLE_POPPING: return L"噗，泡泡破了";
    case PV_BUBBLE_READY: return L"再吹一颗吧";
    default: return (state.flags & PV_BUBBLE_HOLD_EXPIRED) ?
        L"松开后再试一次" : L"按住空格吹，松开后送风";
    }
}
} // namespace

bool BlowPanel::open(App& app, const PvBubbleState& state, BlowLayout layout) {
    require(!window_, "duplicate bubble window");
    app_ = &app;
    epoch_ = app.epoch_;
    scale_ = app.screen_.scale;
    layout_ = layout;
    const auto module = GetModuleHandleW(nullptr);
    WNDCLASSEXW info{};
    info.cbSize = sizeof(info);
    info.hInstance = module;
    info.style = CS_DROPSHADOW;
    info.lpfnWndProc = procedure;
    info.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    info.lpszClassName = panelClassName;
    require(RegisterClassExW(&info) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS, "bubble class");
    const int width = px(layout.width), height = px(layout.height);
    window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT, panelClassName,
        L"吹泡泡", WS_POPUP | WS_CLIPCHILDREN | WS_SYSMENU, layout.origin.x, layout.origin.y,
        width, height, app.pet_, nullptr, module, this);
    require(window_ != nullptr, "bubble window");
    art::Path outline(0, 0);
    outline.rounded(0, 0, static_cast<float>(layout.width), layout.height, 24);
    const auto shape = outline.region(scale_, 0);
    if (!SetWindowRgn(window_, shape, FALSE)) {
        DeleteObject(shape);
        throw std::runtime_error("bubble outline");
    }
    const auto add = [&](int idCode, const wchar_t* name, int x, int y, int w, int h, bool keyButton) {
        const DWORD style = WS_CHILD | WS_VISIBLE | (keyButton ? WS_TABSTOP | BS_OWNERDRAW : SS_OWNERDRAW);
        const auto child = CreateWindowExW(0, keyButton ? L"BUTTON" : L"STATIC", name, style,
            px(x), px(y), px(w), px(h), window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(idCode)),
            module, nullptr);
        require(child && (!keyButton || SetWindowSubclass(child, childProcedure, 1,
                reinterpret_cast<DWORD_PTR>(this))), "bubble controls");
        return child;
    };
    const int w = (layout.width - 40) / 3;
    blow_ = add(401, L"吹泡泡", 12, 145, w + 10, 44, true);
    wind_ = add(402, L"送风", w + 28, 145, w - 4, 44, true);
    close_ = add(403, L"关闭", 2 * w + 30, 145, layout.width - 42 - 2 * w, 44, true);
    status_ = add(404, L"", 8, 88, layout.width - 16, 54, false);
    backdrop_.resize(width, height);
    HIGHCONTRASTW prefs{};
    prefs.cbSize = sizeof(prefs);
    contrast_ = !app.testing_ && SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(prefs), &prefs, 0) &&
                (prefs.dwFlags & HCF_HIGHCONTRASTON);
    update(state, layout.origin);
    ready_ = true;
    if (app.testing_) {
        if (app.testFocusDenied_) return false;
        focus(blow_);
    } else {
        ShowWindow(window_, SW_SHOWNOACTIVATE);
        if (!ready_ || !SetForegroundWindow(window_) || !ready_ ||
            GetForegroundWindow() != window_ || GetActiveWindow() != window_) return false;
        focus(blow_);
    }
    return focused() && focus_ == blow_;
}

void BlowPanel::focus(HWND child) {
    if (!ready_ || !IsWindowEnabled(child) || child == focus_) return;
    if (app_->testing_) focus_ = child;
    else if (GetActiveWindow() == window_) SetFocus(child);
}

bool BlowPanel::focused() const {
    return ready_ && window_ && focus_ && app_->current(epoch_) && !app_->visibility_.hidden() &&
           (app_->testing_ || (IsWindowVisible(window_) && GetActiveWindow() == window_ &&
                               GetForegroundWindow() == window_ && GetFocus() == focus_));
}

void BlowPanel::update(const PvBubbleState& state, Point origin) {
    if (origin.x != layout_.origin.x || origin.y != layout_.origin.y) {
        layout_.origin = origin;
        SetWindowPos(window_, nullptr, origin.x, origin.y, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
    }
    if (!window_) return;
    const bool changed = state.phase != state_.phase || state.round != state_.round;
    if (!changed && state.flags == state_.flags && state.size_permille == state_.size_permille) return;
    state_ = state;
    if (changed) {
        ++sequence_;
        phaseTime_ = app_->clickTime();
        const bool wind = (state.flags & PV_BUBBLE_CAN_WIND) != 0;
        if (!wind && focus_ == wind_ && focused()) focus(blow_);
        if (!window_) return;
        EnableWindow(wind_, wind ? TRUE : FALSE);
        SetWindowTextW(status_, instruction(state));
        if (!app_->testing_) NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, status_, OBJID_CLIENT, CHILDID_SELF);
    }
    if (!window_) return;
    paint();
    InvalidateRect(window_, nullptr, FALSE);
    if (changed) for (auto child : {status_, blow_, wind_, close_}) InvalidateRect(child, nullptr, FALSE);
}

void BlowPanel::close() {
    if (!window_) return;
    ready_ = false;
    clearPress();
    const auto previous = std::exchange(window_, nullptr);
    SetWindowLongPtrW(previous, GWLP_USERDATA, 0);
    DestroyWindow(previous);
    focus_ = hot_ = blow_ = wind_ = close_ = status_ = nullptr;
    state_ = {};
    filter_ = {};
    epoch_ = sequence_ = phaseTime_ = 0;
}

void BlowPanel::dismiss(bool lostFocus) {
    if (ready_ && window_) app_->closeBlow(lostFocus);
}

void BlowPanel::fail() {
    app_->fault_ = std::current_exception();
    app_->quit();
}

LRESULT CALLBACK BlowPanel::procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto* panel = reinterpret_cast<BlowPanel*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        panel = static_cast<BlowPanel*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(panel));
    }
    if (!panel || panel->window_ != window) return DefWindowProcW(window, message, wp, lp);
    try {
        return panel->handle(window, message, wp, lp);
    } catch (...) {
        panel->fail();
        return 0;
    }
}

LRESULT BlowPanel::handle(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) dismiss(true);
        return 0;
    case WM_ACTIVATEAPP: case WM_SHOWWINDOW: case WM_ENABLE:
        if (!wp) dismiss(true);
        return 0;
    case WM_SETFOCUS:
        focus(blow_);
        return 0;
    case WM_KILLFOCUS:
        if (!IsChild(window, reinterpret_cast<HWND>(wp))) dismiss(true);
        return 0;
    case WM_CLOSE: case WM_DISPLAYCHANGE: case WM_DPICHANGED: case WM_CANCELMODE:
    case WM_IME_STARTCOMPOSITION: case WM_IME_COMPOSITION: case WM_IME_KEYDOWN: case WM_INPUTLANGCHANGE:
        dismiss();
        return 0;
    case WM_CAPTURECHANGED:
        if (!releasing_) abortPress();
        return 0;
    case WM_COMMAND:
        // The subclass owns every activation, including BM_CLICK. A late
        // BN_CLICKED has no originating phase and cannot earn another turn.
        return 0;
    case WM_MOUSEWHEEL:
        if (wheel(window, wp, lp)) return 0;
        break;
    case WM_ERASEBKGND: return TRUE;
    case WM_DRAWITEM:
        if (ready_ && lp) {
            const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            control(item.hwndItem, item.hDC);
        }
        return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(window, &ps);
        if (ready_) print(dc, false);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        if (ready_) print(reinterpret_cast<HDC>(wp), (lp & PRF_CHILDREN) != 0);
        return TRUE;
    default: break;
    }
    return DefWindowProcW(window, message, wp, lp);
}
} // namespace pv
