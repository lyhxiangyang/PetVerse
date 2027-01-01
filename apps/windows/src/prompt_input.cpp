#include "app.hpp"

namespace pv {
namespace {
using Action = PromptAction;
}

bool Prompt::translate(const MSG& message) {
    if (!window_ || (message.hwnd != window_ && !IsChild(window_, message.hwnd)) ||
        message.message != WM_KEYDOWN) return false;
    if (message.wParam == VK_ESCAPE) {
        activate(Action::Close);
        return true;
    }
    if (message.wParam == VK_TAB) {
        auto next = GetNextDlgTabItem(window_, message.hwnd == window_ ? nullptr : message.hwnd,
                                      !owner_->testing_ && GetKeyState(VK_SHIFT) < 0);
        if (next && !owner_->testing_) SetFocus(next);
        return true;
    }
    if (message.wParam != VK_RETURN && message.wParam != VK_SPACE) return false;
    if (message.hwnd != window_ && !(message.lParam & (1L << 30)))
        SendMessageW(message.hwnd, BM_CLICK, 0, 0);
    return true;
}

void Prompt::activate(Action key, std::optional<Point> released) {
    if (changing_ || !window_) return;
    if (contextual_) owner_->deskAnswer(epoch_, ticket_, key);
    else owner_->promptAction(epoch_, ticket_, key, released);
}

void Prompt::reading(unsigned before) {
    if (!contextual_ && before != hold() && ticket_ && presented_) activate(Action::Reading);
}

void Prompt::fail() {
    failed_ = true;
    if (window_ && !changing_) PostMessageW(window_, WM_CLOSE, 0, 0);
}

void Prompt::hover(HWND window) {
    if (hovered_ == window) return;
    const unsigned before = hold();
    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
    if (!owner_->testing_ && !TrackMouseEvent(&track)) {
        fail();
        return;
    }
    if (hovered_) InvalidateRect(hovered_, nullptr, FALSE);
    hovered_ = window;
    inside_ = true;
    if (window != window_) InvalidateRect(window, nullptr, FALSE);
    reading(before);
}

// Replacing the invitation can destroy the very BUTTON that was tracking
// leave. Windows need not send another move while the pointer is stationary.
// Retarget the original local release, never read the global pointer.
void Prompt::resumeHover(Point released) {
    const auto origin = layout_.place.origin;
    const int x = released.x - origin.x, y = released.y - origin.y;
    const auto region = CreateRectRgn(0, 0, 0, 0);
    if (!region || GetWindowRgn(window_, region) == ERROR) {
        if (region) DeleteObject(region);
        fail();
        return;
    }
    const auto hit = PtInRegion(region, x, y);
    DeleteObject(region);
    if (!hit) return;
    for (const auto& item : controls_) {
        const auto r = item.rect;
        if (item.window && x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
            hover(item.window);
            return;
        }
    }
    hover(window_);
}

void Prompt::release() {
    const auto button = std::exchange(pressed_, nullptr);
    if (button) {
        if (!owner_->testing_ && GetCapture() == button) ReleaseCapture();
        InvalidateRect(button, nullptr, FALSE);
    }
}

LRESULT CALLBACK Prompt::procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto* prompt = reinterpret_cast<Prompt*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        prompt = static_cast<Prompt*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(prompt));
    }
    if (!prompt) return DefWindowProcW(window, message, wp, lp);
    try {
        return prompt->handle(window, message, wp, lp);
    } catch (...) {
        prompt->fail();
        return 0;
    }
}

LRESULT CALLBACK Prompt::childProcedure(HWND window, UINT message, WPARAM wp, LPARAM lp,
                                       UINT_PTR, DWORD_PTR ref) {
    auto& prompt = *reinterpret_cast<Prompt*>(ref);
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, childProcedure, 1);
    if (prompt.changing_) return DefSubclassProc(window, message, wp, lp);
    try {
        return prompt.child(window, message, wp, lp);
    } catch (...) {
        prompt.fail();
        return 0;
    }
}

LRESULT Prompt::child(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    const auto action = static_cast<Action>(GetDlgCtrlID(window));
    const unsigned before = hold();
    switch (message) {
    case WM_MOUSEACTIVATE:
        if (!layout_.preview) return MA_NOACTIVATE;
        break;
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_IME_STARTCOMPOSITION:
        if (contextual_) { activate(Action::Close); return 0; }
        break;
    case WM_MOUSEMOVE:
        if (pressed_ && !(wp & MK_LBUTTON)) {
            release();
            reading(before);
            if (!window_) return 0;
        }
        [[fallthrough]];
    case WM_MOUSELEAVE:
    case WM_ERASEBKGND:
    case WM_PAINT:
        return handle(window, message, wp, lp);
    case WM_SETFOCUS:
    case WM_KILLFOCUS: {
        const auto other = reinterpret_cast<HWND>(wp);
        focused_ = message == WM_SETFOCUS ? window : IsChild(window_, other) ? other : nullptr;
        InvalidateRect(window, nullptr, FALSE);
        reading(before);
        return 0;
    }
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONDOWN:
        // The stock BUTTON proc calls SetFocus on a mouse press, even with
        // WS_EX_NOACTIVATE on its owner. Keep the full press path local.
        hover(window);
        if (window_ && hovered_ == window) {
            const auto previous = hold();
            pressed_ = window;
            if (!owner_->testing_) SetCapture(window);
            InvalidateRect(window, nullptr, FALSE);
            reading(previous);
        }
        return 0;
    case WM_LBUTTONUP: {
        if (pressed_ != window) return 0;
        RECT rect{};
        const POINT cursor{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        const bool click = GetClientRect(window, &rect) && PtInRect(&rect, cursor);
        const auto at = clientToScreen(window, lp);
        release();
        if (click && action != Action::Body) activate(action, at);
        else reading(before);
        return 0;
    }
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
        if (pressed_ == window) {
            release();
            activate(Action::Close);
        }
        return 0;
    case BM_CLICK:
        if (action != Action::Body) activate(action);
        return 0;
    default:
        break;
    }
    return DefSubclassProc(window, message, wp, lp);
}

LRESULT Prompt::handle(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_MOUSEACTIVATE:
        if (!layout_.preview) return MA_NOACTIVATE;
        break;
    case WM_CLOSE:
        activate(Action::Close);
        return 0;
    case WM_SHOWWINDOW:
        if (!wp && presented_) activate(Action::Close);
        break;
    case WM_DISPLAYCHANGE:
    case WM_IME_STARTCOMPOSITION:
    case WM_DPICHANGED:
        if (presented_) activate(Action::Close);
        return 0;
    case WM_COMMAND: {
        const auto code = LOWORD(wp);
        if (HIWORD(wp) == BN_CLICKED && code >= static_cast<unsigned>(Action::Close) &&
            (code <= static_cast<unsigned>(Action::Another) || code == static_cast<unsigned>(Action::Journal)) &&
            lp &&
            control(static_cast<Action>(code)).window == reinterpret_cast<HWND>(lp))
            activate(static_cast<Action>(code));
        return 0;
    }
    case WM_MOUSEMOVE:
        hover(window);
        return 0;
    case WM_MOUSELEAVE:
        if (window == hovered_) {
            const auto before = hold();
            hovered_ = nullptr;
            inside_ = false;
            if (window != window_) InvalidateRect(window, nullptr, FALSE);
            reading(before);
        }
        return 0;
    case WM_ERASEBKGND:
        return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        const auto dc = BeginPaint(window, &ps);
        const bool painted = changing_ || (dc && paint(window, dc));
        EndPaint(window, &ps);
        if (!painted) fail();
        return 0;
    }
    case WM_PRINTCLIENT:
        return paintAll(reinterpret_cast<HDC>(wp)) ? TRUE : FALSE;
    default:
        break;
    }
    return DefWindowProcW(window, message, wp, lp);
}

} // namespace pv
