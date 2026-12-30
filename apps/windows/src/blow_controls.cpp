#include "app.hpp"

namespace pv {

void BlowPanel::clearPress() {
    const auto old = std::exchange(press_, {});
    inside_ = false;
    if (!old.active()) return;
    const auto child = button(old.key);
    if (old.pointer() && !app_->testing_ && GetCapture() == child) {
        releasing_ = true;
        ReleaseCapture();
        releasing_ = false;
    }
    if (child) InvalidateRect(child, nullptr, FALSE);
}

void BlowPanel::abortPress() {
    const auto old = press_;
    clearPress();
    if (old.holding() && old.stamp.matches(stamp())) app_->blowInput(old.stamp, PV_BUBBLE_RESET);
}

bool BlowPanel::down(BlowSource source, BlowKey keyCode, Time sent) {
    const auto child = button(keyCode);
    if (!focused() || !IsWindowEnabled(child) || !localTime(sent, phaseTime_, app_->clickTime())) return false;
    if (keyCode == BlowKey::Close && press_.active()) {
        dismiss();
        return true;
    }
    if (!press_.mayStart(source, keyCode, state_)) return false;
    const auto start = stamp();
    if (keyCode == BlowKey::Blow && !(state_.flags & PV_BUBBLE_CAN_BLOW)) return false;
    if (keyCode == BlowKey::Wind && !(state_.flags & PV_BUBBLE_CAN_WIND)) return false;
    if (source == BlowSource::Pointer) {
        focus(child);
        if (!focused() || focus_ != child || !start.matches(stamp())) return false;
        if (!app_->testing_) {
            SetCapture(child);
            if (GetCapture() != child || !focused() || !start.matches(stamp())) {
                if (GetCapture() == child) ReleaseCapture();
                return false;
            }
        }
    } else {
        if (focus_ != child) return false;
        // One-shot keyboard commands never own a press. A lost Enter up
        // must not block Tab, the pointer or a wheel during WAIT_WIND.
        // key() still consumes repeats, translated characters and key-up.
        if (keyCode == BlowKey::Close) {
            dismiss();
            return true;
        }
        if (keyCode == BlowKey::Wind) return app_->blowInput(start, PV_BUBBLE_WIND);
        if (source == BlowSource::Enter) return app_->blowInput(start, PV_BUBBLE_FIXED);
    }
    press_ = {source, keyCode, start, sent};
    inside_ = true;
    InvalidateRect(child, nullptr, FALSE);
    if (keyCode == BlowKey::Blow) {
        if (!app_->blowInput(start, PV_BUBBLE_BEGIN) || !start.owns(stamp())) {
            if (start.owns(stamp())) clearPress();
            return false;
        }
        if (press_.active()) press_.stamp = stamp(); // BEGIN advances the round
    }
    return true;
}

void BlowPanel::up(BlowSource source, BlowKey keyCode, Time sent, bool inside) {
    const auto old = press_;
    if (old.source != source || old.key != keyCode || !localTime(sent, old.sent, app_->clickTime())) return;
    const bool valid = focused() && focus_ == button(keyCode) &&
                       (!old.pointer() || app_->testing_ || GetCapture() == focus_);
    clearPress();
    if (!old.stamp.owns(stamp())) return;
    if (old.key == BlowKey::Close) {
        if (inside && valid) dismiss();
    } else if (old.holding()) {
        app_->blowInput(old.stamp, valid && inside ? PV_BUBBLE_RELEASE : PV_BUBBLE_RESET);
    } else if (old.pointer() && inside && valid) {
        app_->blowInput(old.stamp, PV_BUBBLE_WIND);
    }
}

void BlowPanel::activate(BlowKey keyCode) {
    if (!focused() || !IsWindowEnabled(button(keyCode))) return;
    if (keyCode == BlowKey::Close) dismiss();
    else if (!press_.active())
        app_->blowInput(stamp(), keyCode == BlowKey::Blow ? PV_BUBBLE_FIXED : PV_BUBBLE_WIND);
}

bool BlowPanel::key(HWND child, UINT message, WPARAM wp, LPARAM lp, bool modified, bool shift) {
    const bool system = message == WM_SYSKEYDOWN || message == WM_SYSKEYUP || message == WM_SYSCHAR;
    if (wp != VK_TAB && wp != VK_ESCAPE && wp != VK_SPACE && wp != VK_RETURN) return false;
    if (message == WM_CHAR || message == WM_SYSCHAR || !focused() || child != focus_) return true;
    const bool repeated = (lp & (LPARAM{1} << 30)) != 0;
    const bool released = message == WM_KEYUP || message == WM_SYSKEYUP;
    const bool combo = system || modified || (shift && wp != VK_TAB);
    const auto sent = app_->testBlowMessage_.value_or(app_->eventTime());
    if (wp == VK_TAB || wp == VK_ESCAPE) {
        if (released || repeated || combo || !localTime(sent, phaseTime_, app_->clickTime())) return true;
        if (wp == VK_ESCAPE) dismiss();
        else if (!press_.active()) {
            const bool wind = IsWindowEnabled(wind_) != FALSE;
            if (child == blow_) focus(!shift && wind ? wind_ : close_);
            else if (child == wind_) focus(shift ? blow_ : close_);
            else focus(shift && wind ? wind_ : blow_);
        }
    } else {
        const auto source = wp == VK_SPACE ? BlowSource::Space : BlowSource::Enter;
        if (released) up(source, target(child), sent, !combo);
        else if (!repeated && !combo) down(source, target(child), sent);
    }
    return true; // consume the whole pair, including translated characters
}

bool BlowPanel::contains(Point screen) const {
    const auto origin = layout_.origin;
    const int x = screen.x - origin.x, y = screen.y - origin.y;
    if (x < 0 || y < 0 || x >= backdrop_.width() || y >= backdrop_.height()) return false;
    const auto region = CreateRectRgn(0, 0, 0, 0);
    if (!region) return false;
    const bool inside = GetWindowRgn(window_, region) != ERROR && PtInRegion(region, x, y);
    DeleteObject(region);
    if (!inside || app_->testing_) return inside;
    const auto top = WindowFromPoint({screen.x, screen.y});
    return top == window_ || IsChild(window_, top);
}

bool BlowPanel::wheel(HWND receiver, WPARAM wp, LPARAM lp) {
    if (!focused() || !contains({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)})) return false;
    const auto source = stamp();
    std::optional<Time> sent;
    const auto* msg = app_->dispatched_;
    if (app_->testing_) sent = app_->testBlowMessage_.value_or(app_->eventTime());
    else if (msg && msg->hwnd == receiver && msg->message == WM_MOUSEWHEEL &&
             msg->wParam == wp && msg->lParam == lp && msg->time == app_->eventTime())
        sent = msg->time;
    if (filter_.allow(state_.phase == PV_BUBBLE_WAIT_WIND && !press_.active() &&
                      GET_KEYSTATE_WPARAM(wp) == 0,
                      GET_WHEEL_DELTA_WPARAM(wp), sent, app_->clickTime()))
        app_->blowInput(source, PV_BUBBLE_WIND);
    return true;
}

bool BlowPanel::insideButton(HWND child, LPARAM lp) const {
    RECT r{};
    return GetClientRect(child, &r) && PtInRect(&r, {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
}

LRESULT CALLBACK BlowPanel::childProcedure(HWND child, UINT message, WPARAM wp, LPARAM lp,
                                            UINT_PTR, DWORD_PTR ref) {
    auto& panel = *reinterpret_cast<BlowPanel*>(ref);
    if (message == WM_NCDESTROY) RemoveWindowSubclass(child, childProcedure, 1);
    if (!panel.ready_ || child != panel.button(panel.target(child)))
        return DefSubclassProc(child, message, wp, lp);
    try {
        return panel.handleChild(child, message, wp, lp);
    } catch (...) {
        panel.fail();
        return 0;
    }
}

LRESULT BlowPanel::handleChild(HWND child, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_SETFOCUS:
        focus_ = child;
        InvalidateRect(child, nullptr, FALSE);
        break;
    case WM_KILLFOCUS: {
        const auto next = reinterpret_cast<HWND>(wp);
        if (next != window_ && !IsChild(window_, next)) {
            dismiss(true);
            return 0;
        }
        focus_ = nullptr;
        abortPress();
        if (!ready_) return 0;
        InvalidateRect(child, nullptr, FALSE);
        break;
    }
    case WM_IME_STARTCOMPOSITION: case WM_IME_COMPOSITION: case WM_IME_KEYDOWN: case WM_INPUTLANGCHANGE:
        dismiss();
        return 0;
    case WM_CANCELMODE:
        if (child != wind_ || (state_.flags & PV_BUBBLE_CAN_WIND)) dismiss();
        return 0;
    case WM_CAPTURECHANGED:
        if (!releasing_ && press_.pointer() && child == button(press_.key)) abortPress();
        return 0;
    case WM_MOUSEWHEEL:
        if (wheel(child, wp, lp)) return 0;
        break;
    case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR: case WM_SYSKEYDOWN: case WM_SYSKEYUP: case WM_SYSCHAR: {
        if ((message == WM_KEYDOWN || message == WM_SYSKEYDOWN) && wp == VK_PROCESSKEY) {
            dismiss();
            return 0;
        }
        const bool modified = !app_->testing_ && (GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0 ||
                              GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0);
        if (key(child, message, wp, lp, modified, !app_->testing_ && GetKeyState(VK_SHIFT) < 0)) return 0;
        break;
    }
    case BM_CLICK: {
        const auto* msg = app_->dispatched_;
        if (!(msg && msg->hwnd == child && msg->message == BM_CLICK)) activate(target(child));
        return 0;
    }
    case WM_LBUTTONDBLCLK: case WM_LBUTTONDOWN:
        if (insideButton(child, lp) && !(wp & ~WPARAM{MK_LBUTTON}) &&
            (app_->testing_ || (GetKeyState(VK_MENU) >= 0 && GetKeyState(VK_LWIN) >= 0 &&
                                GetKeyState(VK_RWIN) >= 0)))
            down(BlowSource::Pointer, target(child), app_->testBlowMessage_.value_or(app_->eventTime()));
        return 0;
    case WM_LBUTTONUP:
        up(BlowSource::Pointer, target(child), app_->testBlowMessage_.value_or(app_->eventTime()),
           insideButton(child, lp));
        return 0;
    case WM_MOUSEMOVE: {
        const bool inside = insideButton(child, lp);
        if (press_.pointer() && child == button(press_.key)) {
            if (inside_ != inside) {
                inside_ = inside;
                InvalidateRect(child, nullptr, FALSE);
            }
        } else if (hot_ != child && inside) {
            hot_ = child;
            TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, child, 0};
            if (!app_->testing_) TrackMouseEvent(&tracking);
            InvalidateRect(child, nullptr, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (hot_ == child) {
            hot_ = nullptr;
            InvalidateRect(child, nullptr, FALSE);
        }
        break;
    default: break;
    }
    return DefSubclassProc(child, message, wp, lp);
}
} // namespace pv
