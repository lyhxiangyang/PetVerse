#include "panel.hpp"
#include "panel_art.hpp"
#include "status.hpp"

namespace pv {
namespace {

constexpr auto panelClass = L"PetVerse.Starmoon.Card";
constexpr COLORREF ink = RGB(54, 38, 82);
constexpr COLORREF white = RGB(255, 255, 255);
constexpr int editId = 100;

} // namespace

void Panel::background() {
    if (view_ == View::Journal) return journalArt();
    HDC dc = background_.dc();
    const int top = cardTop();
    if (view_ == View::Chat) {
        // Chat shells include the portrait, unlike the compact prompt shells.
        assets_.balloons.draw(background_, {bubble_, scale_.dpi, background_.width(), background_.height(),
                                            below_, tailX_, true}, [&] {
            art::vectors(background_, scale_, false, [&](g::Graphics& graphics) {
                graphics.TranslateTransform(0.f, static_cast<float>(top));
                art::bubble(graphics, bubble_, scale_, below_, tailX_);
                drawPortrait(graphics, *assets_.portrait, 47, 30, 38);
            });
        });
        const auto palette = art::palette(bubble_);
        nameFits_ = label(dc, name_, 89, top + 27, 147, 27, 16, art::rgb(palette.ink), FW_BOLD, DT_LEFT);
        label(dc, L"本地互动", 89, top + 49, 142, 21, 12, art::rgb(palette.detail), FW_NORMAL, DT_LEFT);
        statusFits_ = !status_.empty() &&
            label(dc, status_, 37, top + 68, 298, 25, 13, art::rgb(palette.detail), FW_SEMIBOLD, DT_CENTER, 11);
        paragraph(dc, text_, 38, top + 92, 296, 73, 18);
    } else {
        art::vectors(background_, scale_, false, [&](g::Graphics& graphics) { formArt(graphics); });
        formLabels(dc);
    }
}

void Panel::button(HWND control, HDC target, UINT state) {
    const int code = GetDlgCtrlID(control);
    RECT rect{};
    GetWindowRect(control, &rect);
    MapWindowPoints(nullptr, window_, reinterpret_cast<POINT*>(&rect), 2);
    const int width = rect.right - rect.left, height = rect.bottom - rect.top;
    if (width < 1 || height < 1) return;
    if (view_ == View::Identity && code >= 150) {
        BitBlt(target, 0, 0, width, height, background_.dc(), rect.left, rect.top, SRCCOPY);
        return;
    }
    Surface local(width, height);
    BitBlt(local.dc(), 0, 0, width, height, background_.dc(), rect.left, rect.top, SRCCOPY);
    const int w = static_cast<int>(std::lround(scale_.points(width)));
    const int h = static_cast<int>(std::lround(scale_.points(height)));
    const bool close = code == id(Command::Dismiss);
    const bool options = view_ == View::Chat && !close;
    const int index = code - id(Command::Greet);
    const bool active = !close && code != id(Command::Keyboard) && (!options || index == choice_);
    const bool pressed = (state & ODS_SELECTED) != 0;
    const bool hover = control == hot_;
    const bool focus = (state & ODS_FOCUS) != 0 && !(state & ODS_NOFOCUSRECT);
    COLORREF labelColor = ink;
    art::vectors(local, scale_, true, [&](g::Graphics& graphics) {
        const auto widthPt = static_cast<float>(w), heightPt = static_cast<float>(h);
        const art::Key key{active, pressed, hover, focus};
        if (close) {
            labelColor = art::rgb(art::closeKey(graphics, view_ == View::Chat ? bubble_ : art::form(view_).theme,
                                                 widthPt, heightPt, view_ == View::Chat, key));
        } else if (options) {
            labelColor = art::rgb(art::drawKey(graphics, bubble_, index, widthPt, heightPt, key));
        } else {
            labelColor = art::rgb(art::actionKey(graphics, view_, widthPt, heightPt, key));
        }
    });
    if (close && view_ == View::Chat) label(local.dc(), L"关闭", 20, pressed ? 1 : 0, w - 25, h, 13, labelColor);
    else if (!close) {
        wchar_t value[128]{};
        GetWindowTextW(control, value, static_cast<int>(std::size(value)));
        const int pad = view_ == View::Help || view_ == View::Identity ? 28 : 48;
        label(local.dc(), value, options ? 23 : pad, (pressed ? 2 : 0) - 1,
              options ? w - 25 : w - pad * 2, h, options ? 14 : 17, labelColor, FW_BOLD, DT_CENTER, 12);
    }
    BitBlt(target, 0, 0, width, height, local.dc(), 0, 0, SRCCOPY);
}

void Panel::refresh() {
    if (!window_ || layout_ || !background_.width()) return;
    background();
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void Panel::setShape() {
    const auto region = view_ == View::Chat ? art::bubbleRegion(bubble_, scale_, below_, tailX_) :
                        art::formRegion(view_, scale_);
    if (!region || !SetWindowRgn(window_, region, TRUE)) {
        if (region) DeleteObject(region);
        throw std::runtime_error("panel window shape");
    }
}

// Opening chat releases a clinging pet. Move the bubble with it, reusing the
// painted card and controls until the tail needs to switch sides or shift.
void Panel::follow(Monitor screen, Point pet, int size) {
    if (!window_ || layout_ || view_ != View::Chat) return;
    const auto location = placeBubble(screen.work, pet, size, background_.width(),
                                      background_.height(), px(bubbleMargin));
    if (location.below != below_ || location.tailX != tailX_) {
        position(screen, pet, size);
        return;
    }
    SetWindowPos(window_, nullptr, location.origin.x, location.origin.y, 0, 0,
                 SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
}

void Panel::position(Monitor screen, Point pet, int size) {
    if (!window_ || layout_) return;
    layout_ = true;
    const bool chat = view_ == View::Chat;
    const auto form = chat ? art::Form{} : art::form(view_);
    const int width = chat ? bubbleWidth : form.width;
    const int height = chat ? bubbleHeight : form.height;
    const auto area = screen.work;
    const int fit = std::min((area.width() - 12) * 96 / width, (area.height() - 12) * 96 / height);
    scale_.dpi = std::min(screen.scale.dpi, static_cast<unsigned>(std::max(1, fit)));
    const int w = px(width), h = px(height);
    Point pos = area.fit(area.left + (area.width() - w) / 2, area.top + (area.height() - h) / 2, w, h);
    below_ = false;
    if (chat) {
        const auto location = placeBubble(area, pet, size, w, h, px(bubbleMargin));
        pos = location.origin;
        below_ = location.below;
        tailX_ = location.tailX;
    }
    background_.resize(w, h);
    SetWindowPos(window_, nullptr, pos.x, pos.y, w, h, SWP_NOACTIVATE | SWP_NOZORDER);
    setShape();
    const auto place = [this](int code, int x, int y, int itemWidth, int itemHeight) {
        SetWindowPos(GetDlgItem(window_, code), nullptr, px(x), px(y), px(itemWidth), px(itemHeight),
                     SWP_NOACTIVATE | SWP_NOZORDER);
    };
    if (chat) {
        place(id(Command::Dismiss), 282, cardTop() + 36, 56, 30);
        for (int i = 0; i < 3; ++i)
            place(id(Command::Greet) + i, 27 + 108 * i, cardTop() + 169, 102, 42);
    } else {
        place(id(Command::Dismiss), form.close.x, form.close.y, 36, 36);
        if (edit_) {
            HFONT previous = editFont_;
            editFont_ = uiFont(px(17), FW_NORMAL);
            SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), FALSE);
            if (previous) DeleteObject(previous);
            place(editId, fieldLeft() + 14, fieldTop() + 10, 356 - fieldLeft(), 26);
        }
        if (view_ == View::Identity) positionNumbers();
        if (view_ == View::Help) place(id(Command::Keyboard), 52, 353, 168, 40);
        if (view_ == View::Journal) positionJournal();
        else {
            const auto& buttonArea = form.action;
            place(id(submit()), buttonArea.left, buttonArea.top, buttonArea.width(), buttonArea.height());
        }
    }
    layout_ = false;
    refresh();
}

void Panel::addButton(Command command, const wchar_t* text) {
    auto control = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                   0, 0, 0, 0, window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id(command))),
                                   GetModuleHandleW(nullptr), nullptr);
    require(control && SetWindowSubclass(control, childProcedure, 1, reinterpret_cast<DWORD_PTR>(this)),
            "button creation");
}

void Panel::open(HWND owner, View view, const std::wstring& name, Monitor screen, Point pet, int size,
                 std::wstring status, const PvIdentity& identity, bool canInvite, HWND previous,
                 const PvDesktopState* journal, bool privacyPending) {
    close();
    owner_ = owner;
    ++generation_;
    epoch_ = identity.epoch;
    view_ = view;
    name_ = name;
    status_ = std::move(status);
    text_ = assets_.welcome;
    bubble_ = assets_.welcomeBubble;
    choice_ = -1;
    layout_ = true;
    auto instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW info{};
    info.cbSize = sizeof(info);
    info.hInstance = instance;
    info.lpszClassName = panelClass;
    info.style = CS_DROPSHADOW;
    info.lpfnWndProc = procedure;
    info.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    require(RegisterClassExW(&info) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS, "panel class");
    std::wstring title = view == View::Journal ? L"收藏 · " + name :
                       view == View::Identity ? L"伙伴身份卡 · " + name :
                       view == View::Another ? L"再领养一位，原伙伴会保留，可在「我的伙伴」切回" :
                       view == View::Adoption ? L"领养" + assets_.displayName : view == View::Rename ? renameTitle() :
                       view == View::Help ? L"手势帮助" : L"本地互动";
    if (view == View::Help) {
        title += L" · " + assets_.tips.text();
        if (assets_.tips.enabled) title += L"不用回应，它也会自己玩完。";
        title += guide() + L"单击托盘头像可找回桌宠。";
        if (assets_.crossesWindows || assets_.visitsWindows) title += L"闲时会上窗，稍后自己下来。";
        title.append(keyboardName).append(keyboardHint).append(L"。键盘不能指定触摸部位。");
        if (canInvite) title += L"它举手时，键盘操作里可能出现『回应击掌』。";
        if (assets_.crossesWindows) title += L"有安全落脚点时可向左跳或向右跳。";
        if (assets_.blowsBubbles)
            title += L"选「吹泡泡」，按住空格吹，松开后滚一下或点送风。按回车可吹中泡。";
    }
    const DWORD style = WS_EX_CONTROLPARENT | WS_EX_TOPMOST |
                        (view == View::Adoption ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW);
    window_ = CreateWindowExW(style, panelClass, title.c_str(), WS_POPUP | WS_SYSMENU | WS_CLIPCHILDREN,
                              screen.work.left, screen.work.top, 1, 1, owner_, nullptr, instance, this);
    require(window_ != nullptr, "panel creation");
    if (assets_.icon) SendMessageW(window_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(assets_.icon));
    if (adopting() || view == View::Rename) {
        edit_ = CreateWindowExW(0, L"EDIT", view == View::Rename ? name.c_str() : L"",
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                0, 0, 0, 0, window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(editId)), instance, nullptr);
        require(edit_ && SetWindowSubclass(edit_, childProcedure, 1, reinterpret_cast<DWORD_PTR>(this)),
                "nickname edit");
        SendMessageW(edit_, EM_SETLIMITTEXT, 128, 0);
        SendMessageW(edit_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(assets_.defaultName.c_str()));
        if (view == View::Another) addButton(Command::ConfirmAnother, L"确认再领养");
        else if (view == View::Adoption) addButton(Command::Adopt, title.c_str());
        else addButton(Command::Save, L"保存昵称");
    } else if (view == View::Journal) {
        require(journal != nullptr, "missing journal state");
        journal_ = *journal;
        privacyPending_ = privacyPending;
        createJournal();
        refreshJournal(journal_, privacyPending_);
    } else if (view == View::Identity) {
        createNumbers(identity);
        addButton(Command::Close, L"收好身份卡");
    } else if (view == View::Chat) {
        for (int i = 0; i < 3; ++i)
            addButton(static_cast<Command>(id(Command::Greet) + i), assets_.choices[i].c_str());
    } else {
        addButton(Command::Close, L"合上图鉴");
        addButton(Command::Keyboard, keyboardName);
    }
    addButton(Command::Dismiss, L"关闭");
    layout_ = false;
    position(screen, pet, size);
    if (!activate(previous) && view == View::Journal) close();
}

bool Panel::activate(HWND previous) {
    if (!window_) return false;
    if (previous && !testing_) {
        if (!transferActivation(previous, window_)) return false;
    } else if (!testing_) {
        ShowWindow(window_, SW_SHOWNORMAL);
        if (GetForegroundWindow() != window_ && !SetForegroundWindow(window_)) return false;
    }
    focus(edit_ ? edit_ : GetNextDlgTabItem(window_, nullptr, FALSE));
    if (edit_) SendMessageW(edit_, EM_SETSEL, 0, -1);
    return testing_ || (GetForegroundWindow() == window_ && IsChild(window_, GetFocus()));
}

void Panel::focus(HWND control) {
    if (!control) return;
    if (testing_) SendMessageW(control, WM_SETFOCUS, reinterpret_cast<WPARAM>(focus_), 0);
    else if (GetActiveWindow() == window_ && GetForegroundWindow() == window_) SetFocus(control);
}

void Panel::close() {
    layout_ = true;
    if (window_) DestroyWindow(window_);
    if (editFont_) DeleteObject(editFont_);
    editFont_ = nullptr;
    sending_ = 0;
    focus_ = window_ = edit_ = reading_ = hot_ = packId_ = instanceId_ = nullptr;
    name_.clear();
    text_.clear();
    status_.clear();
    error_ = nullptr;
    composing_ = false;
    journal_ = {};
    privacyPending_ = false;
    journalPage_ = JournalPage::Collection;
    journalNotice_.clear();
    confirmForget_ = false;
    view_ = View::Hidden;
    layout_ = false;
}

std::wstring Panel::nickname() const {
    wchar_t name[130]{};
    if (edit_) GetWindowTextW(edit_, name, 130);
    return name;
}

void Panel::invalid(int status) {
    error_ = nameError(status);
    if (view_ == View::Rename && error_)
        SetWindowTextW(window_, (renameTitle() + L" · " + error_).c_str());
    refresh();
    if (!testing_) SetFocus(edit_);
}

void Panel::reply(int category, Speech speech, std::wstring status) {
    status_ = std::move(status);
    choice_ = category;
    text_ = std::move(speech.text);
    if (bubble_ != speech.bubble) {
        bubble_ = speech.bubble;
        setShape();
    }
    refresh();
}

void Panel::updateStatus(std::wstring status) {
    if (view_ != View::Chat || status == status_) return;
    status_ = std::move(status);
    refresh();
}

bool Panel::translate(const MSG& message, bool reverse) {
    if (!window_ || (message.hwnd != window_ && !IsChild(window_, message.hwnd)) ||
        message.message != WM_KEYDOWN || composing_) return false;
    if (message.wParam == VK_ESCAPE) {
        SendMessageW(window_, WM_CLOSE, 0, 0);
        return true;
    }
    if (message.wParam == VK_TAB) {
        HWND next = GetNextDlgTabItem(window_, message.hwnd, testing_ ? reverse : GetKeyState(VK_SHIFT) < 0);
        focus(next);
        return true;
    }
    const bool space = message.wParam == VK_SPACE && (view_ == View::Help || view_ == View::Journal) &&
                       message.hwnd != reading_ && IsChild(window_, message.hwnd);
    if (!space && message.wParam != VK_RETURN) return false;
    if (message.lParam & (LPARAM{1} << 30)) return true;
    if (message.hwnd == edit_) {
        send(submit());
    } else if (message.hwnd == instanceId_ || message.hwnd == packId_) {
        SendMessageW(message.hwnd, EM_SETSEL, 0, -1);
    } else if (IsChild(window_, message.hwnd)) {
        SendMessageW(message.hwnd, BM_CLICK, 0, 0);
    }
    return true;
}

LRESULT CALLBACK Panel::childProcedure(HWND child, UINT message, WPARAM wp, LPARAM lp,
                                       UINT_PTR, DWORD_PTR ref) {
    auto& panel = *reinterpret_cast<Panel*>(ref);
    // Native BM_CLICK can synthesize a pointer press and activate the
    // source window just as it closes. Forward a synchronous invocation
    // without artificial pointer capture, including for screen readers.
    const auto source = GetDlgCtrlID(child);
    if (message == BM_CLICK && ((panel.view_ == View::Help && source == id(Command::Keyboard)) ||
                                panel.view_ == View::Journal)) {
        if (!panel.layout_ && IsWindowEnabled(child))
            SendMessageW(panel.window_, WM_COMMAND, MAKEWPARAM(source, BN_CLICKED),
                         reinterpret_cast<LPARAM>(child));
        return 0;
    }
    if (message == WM_SETFOCUS) panel.focus_ = child;
    if (message == WM_KILLFOCUS && panel.focus_ == child) panel.focus_ = nullptr;
    if (child == panel.instanceId_ || child == panel.packId_) {
        if (message == WM_SETFOCUS) {
            const auto result = DefSubclassProc(child, message, wp, lp);
            SendMessageW(child, EM_SETSEL, 0, -1);
            return result;
        }
        if (message == WM_CHAR && wp == 1) {
            SendMessageW(child, EM_SETSEL, 0, -1);
            return 0;
        }
    }
    if (message == WM_IME_STARTCOMPOSITION || message == WM_IME_ENDCOMPOSITION) {
        panel.composing_ = message == WM_IME_STARTCOMPOSITION;
        if (panel.testing_) return 0; // Never start a system IME during synthetic checks.
    }
    if (child != panel.edit_ && message == WM_MOUSEMOVE && panel.hot_ != child) {
        panel.hot_ = child;
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, child, 0};
        if (!panel.testing_) TrackMouseEvent(&track);
        InvalidateRect(child, nullptr, FALSE);
    }
    if (message == WM_MOUSELEAVE) {
        if (panel.hot_ == child) panel.hot_ = nullptr;
        InvalidateRect(child, nullptr, FALSE);
    }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(child, childProcedure, 1);
    return DefSubclassProc(child, message, wp, lp);
}

LRESULT CALLBACK Panel::procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    auto* panel = reinterpret_cast<Panel*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        panel = static_cast<Panel*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(panel));
    }
    if (!panel) return DefWindowProcW(window, message, wp, lp);
    try {
        return panel->handle(window, message, wp, lp);
    } catch (...) {
        panel->failed_ = true;
        if (!panel->testing_) PostQuitMessage(1);
        return 0;
    }
}

LRESULT Panel::handle(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_COMMAND:
        if (reinterpret_cast<HWND>(lp) == edit_ && edit_) {
            // The native EDIT paints its own value. Its surrounding artwork
            // changes only when focus moves or a validation hint clears.
            if (HIWORD(wp) == EN_CHANGE && error_) {
                error_ = nullptr;
                if (view_ == View::Rename) SetWindowTextW(window_, renameTitle().c_str());
                refresh();
            } else if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) refresh();
        } else if (!layout_ && !composing_ && lp && HIWORD(wp) == BN_CLICKED &&
                   reinterpret_cast<HWND>(lp) == GetDlgItem(window, LOWORD(wp)) &&
                   reinterpret_cast<HWND>(lp) != reading_ && reinterpret_cast<HWND>(lp) != instanceId_ &&
                   reinterpret_cast<HWND>(lp) != packId_) {
            const auto code = static_cast<Command>(LOWORD(wp));
            if (code == Command::Dismiss || code == submit() ||
                (view_ == View::Journal && journalCommand(code) && IsWindowEnabled(reinterpret_cast<HWND>(lp))) ||
                (view_ == View::Help && code == Command::Keyboard) ||
                (view_ == View::Chat && id(code) >= id(Command::Greet) && id(code) <= id(Command::Joke)))
                send(code);
        }
        return 0;
    case WM_CLOSE:
        if (!layout_) send(Command::Dismiss);
        return 0;
    case WM_LBUTTONDOWN:
        if (edit_ && GET_X_LPARAM(lp) >= px(fieldLeft()) && GET_X_LPARAM(lp) <= px(384) &&
            GET_Y_LPARAM(lp) >= px(fieldTop()) && GET_Y_LPARAM(lp) <= px(fieldTop() + 45)) {
            if (!testing_) SetFocus(edit_);
        } else if (view_ != View::Chat && !testing_) {
            SendMessageW(window, WM_NCLBUTTONDOWN, HTCAPTION, lp);
        }
        return 0;
    case WM_DPICHANGED:
        if (!testing_ && !layout_) {
            const auto& suggested = *reinterpret_cast<RECT*>(lp);
            const Point point{static_cast<int>(suggested.left), static_cast<int>(suggested.top)};
            if (view_ != View::Chat) {
                const auto monitor = screenNear(point);
                if (!monitor) return 0;
                position(*monitor, {}, 0);
                const auto origin = monitor->work.fit(point.x, point.y, background_.width(), background_.height());
                SetWindowPos(window, nullptr, origin.x, origin.y, 0, 0,
                             SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOSIZE);
            }
        }
        return 0;
    case WM_CTLCOLORBTN:
        if (view_ != View::Journal) return DefWindowProcW(window, message, wp, lp);
        [[fallthrough]];
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        auto dc = reinterpret_cast<HDC>(wp);
        SetTextColor(dc, ink);
        SetBkColor(dc, white);
        return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
    }
    case WM_ERASEBKGND:
        return TRUE;
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (!layout_) button(item.hwndItem, item.hDC, item.itemState);
        return TRUE;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        auto dc = BeginPaint(window, &paint);
        BitBlt(dc, 0, 0, background_.width(), background_.height(), background_.dc(), 0, 0, SRCCOPY);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_PRINTCLIENT: {
        // Paint directly from the persistent card and the real child controls.
        // This also works with a hidden HWND in a noninteractive test session.
        auto dc = reinterpret_cast<HDC>(wp);
        BitBlt(dc, 0, 0, background_.width(), background_.height(), background_.dc(), 0, 0, SRCCOPY);
        if (lp & PRF_CHILDREN) {
            for (auto child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
                RECT rect{};
                GetWindowRect(child, &rect);
                MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&rect), 2);
                Surface image(rect.right - rect.left, rect.bottom - rect.top);
                if (child == edit_ || child == reading_ || child == instanceId_ || child == packId_ ||
                    (view_ == View::Journal && GetDlgCtrlID(child) != id(Command::Dismiss))) {
                    SendMessageW(child, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(image.dc()), PRF_CLIENT);
                } else {
                    button(child, image.dc(), 0);
                }
                BitBlt(dc, rect.left, rect.top, image.width(), image.height(), image.dc(), 0, 0, SRCCOPY);
            }
        }
        return TRUE;
    }
    default:
        return DefWindowProcW(window, message, wp, lp);
    }
}

} // namespace pv
