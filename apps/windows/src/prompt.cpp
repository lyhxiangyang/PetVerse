#include "app.hpp"
#include "panel_art.hpp"

namespace pv {
namespace {
constexpr auto promptClass = L"PetVerse.Speech";
using Action = PromptAction;

bool copyPixels(HDC to, int x, int y, const Surface& from, Area rect) {
    return BitBlt(to, x, y, rect.width(), rect.height(), from.dc(), rect.left, rect.top, SRCCOPY) != FALSE;
}

void shape(HWND window, const PromptLayout& layout, unsigned theme) {
    const art::Proportions fit{static_cast<float>(layout.width) / bubbleWidth,
                               static_cast<float>(layout.height() - layout.tail) / bubbleCard};
    const auto mask = art::bubbleRegion(theme, layout.scale, layout.place.below, layout.place.tailX, fit);
    if (!SetWindowRgn(window, mask, FALSE)) {
        DeleteObject(mask);
        throw std::runtime_error("compact popup region");
    }
}
} // namespace

void Prompt::clearChildren() {
    hovered_ = pressed_ = focused_ = nullptr;
    for (auto& item : controls_) {
        if (item.window) DestroyWindow(item.window);
        item = {};
    }
    painted_ = 0;
}

void Prompt::close() {
    changing_ = true;
    presented_ = false;
    ticket_ = 0;
    inside_ = assist_ = false;
    clearChildren();
    if (window_) DestroyWindow(std::exchange(window_, nullptr));
    changing_ = false;
}

// Native STATIC and BUTTON children keep their ordinary accessible names.
// Painting is redirected into the same DIBs for the hidden integration test.
void Prompt::add(Action key, Area rect, const std::wstring& label) {
    require(!label.empty(), "missing proactive text");
    auto& item = control(key);
    item.label = label;
    item.rect = rect;
    const bool body = key == Action::Body;
    const DWORD style = WS_CHILD | WS_VISIBLE | (body ? SS_LEFT | SS_NOPREFIX : WS_TABSTOP | BS_OWNERDRAW);
    item.window = CreateWindowExW(0, body ? L"STATIC" : L"BUTTON", label.c_str(), style,
        rect.left, rect.top, rect.width(), rect.height(), window_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(key)), GetModuleHandleW(nullptr), nullptr);
    require(item.window && SetWindowSubclass(item.window, childProcedure, 1, reinterpret_cast<DWORD_PTR>(this)),
            "speech control");
}

void Prompt::configure() {
    const auto scale = layout_.scale;
    const auto theme = entry_.bubble;
    const auto place = layout_.place;
    const auto instance = GetModuleHandleW(nullptr);
    const auto width = scale.pixels(layout_.width), height = scale.pixels(layout_.height());
    if (!window_) {
        WNDCLASSEXW info{};
        info.cbSize = sizeof(info);
        info.hInstance = instance;
        info.lpszClassName = promptClass;
        info.lpfnWndProc = procedure;
        info.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        info.style = CS_DROPSHADOW;
        require(RegisterClassExW(&info) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS, "speech class");
        const DWORD style = WS_EX_CONTROLPARENT | WS_EX_TOOLWINDOW | WS_EX_TOPMOST |
                            (layout_.preview ? 0 : WS_EX_NOACTIVATE);
        window_ = CreateWindowExW(style, promptClass, contextual_ ? L"情境回应" : layout_.preview ? L"主动交流示例" : L"主动交流",
            WS_POPUP | WS_CLIPCHILDREN, place.origin.x, place.origin.y, width, height,
            owner_->pet_, nullptr, instance, this);
        require(window_ != nullptr, "speech popup");
    } else {
        require(SetWindowPos(window_, nullptr, place.origin.x, place.origin.y, width, height,
                             SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOREDRAW) != FALSE, "resize speech");
    }
    shape(window_, layout_, theme);
    background_.resize(width, height);
    owner_->assets_.balloons.draw(background_, {theme, scale.dpi, width, height, place.below, place.tailX, false}, [&] {
        art::vectors(background_, scale, false, [&](g::Graphics& canvas) {
            canvas.TranslateTransform(0, static_cast<float>(layout_.top()));
            art::bubble(canvas, theme, scale, place.below, place.tailX,
                        {static_cast<float>(layout_.width) / bubbleWidth,
                         static_cast<float>(layout_.height() - layout_.tail) / bubbleCard});
        });
    });
    const int shift = !layout_.preview ? 0 : layout_.asking ? 18 : 38;
    const auto body = layout_.body;
    const auto text = contextual_ ? owner_->core_.deskText(epoch_, ticket_, PV_DESK_LINE) :
        owner_->core_.line(entry_.line_id, entry_.kind == PV_PRO_REPLY ? PV_PRO_RESPONSE : PV_PRO_TEXT);
    std::wstring typeface;
    const auto textTop = layout_.top() + body.top + shift;
    require(drawParagraph(background_.dc(), scale, theme, typeface, text, body.left,
                          textTop, body.width(), body.height(), 18, true,
                          layout_.asking || layout_.preview ? 0 : 10),
            "proactive text did not fit");
    add(Action::Body, layout_.physical(body, shift), text);
    if (layout_.asking) {
        add(Action::Accept, layout_.physical(layout_.accept, shift), contextual_ ?
            owner_->core_.deskText(epoch_, ticket_, PV_DESK_LABEL_A) : owner_->core_.line(entry_.line_id, PV_PRO_ACCEPT));
        add(Action::Later, layout_.physical(layout_.later, shift), contextual_ ?
            owner_->core_.deskText(epoch_, ticket_, PV_DESK_LABEL_B) : owner_->core_.line(entry_.line_id, PV_PRO_DEFER));
    }
    if (layout_.preview && owner_->formal()) {
        add(Action::Another, layout_.physical({43,32,139,62}), L"示例 · 换一句");
        add(Action::Journal, layout_.physical({144,32,250,62}), L"收藏与记忆");
    } else if (layout_.preview) add(Action::Another, layout_.physical(layout_.another), L"示例 · 换一句");
    add(Action::Close, layout_.physical(layout_.close), L"关闭");
    Surface proof(width, height);
    require(paintAll(proof.dc()), "speech controls did not fit");
    painted_ = 0; // a preflight render is never a delivery receipt
}

bool Prompt::prepare(PvProactiveExample entry, Ticket token, PromptLayout layout) {
    if (window_ && layout.preview != layout_.preview) close();
    changing_ = true;
    failed_ = presented_ = false;
    inside_ = false;
    clearChildren();
    epoch_ = owner_->epoch_;
    ticket_ = token;
    entry_ = entry;
    layout_ = layout;
    try {
        configure();
    } catch (...) {
        close();
        return false;
    }
    return true;
}

bool Prompt::paint(HWND window, HDC dc) {
    if (window == window_) {
        if (!copyPixels(dc, 0, 0, background_, {0, 0, background_.width(), background_.height()})) return false;
        painted_ |= 1;
        return true;
    }
    const auto action = static_cast<Action>(GetDlgCtrlID(window));
    auto& item = control(action);
    const auto rect = item.rect;
    if (action == Action::Body) {
        if (!copyPixels(dc, 0, 0, background_, rect)) return false;
    } else {
        // This child lives only for one prepared message. Reuse its validated
        // neutral bitmap for the first paint and subsequent exposures.
        const bool neutral = pressed_ != window && hovered_ != window && focused_ != window;
        if (neutral && item.resting) {
            if (!copyPixels(dc, 0, 0, *item.resting, {0, 0, rect.width(), rect.height()})) return false;
            painted_ |= 1u << static_cast<unsigned>(action);
            return true;
        }
        auto surface = std::make_unique<Surface>(rect.width(), rect.height());
        auto& button = *surface;
        if (!copyPixels(button.dc(), 0, 0, background_, rect)) return false;
        const auto scale = layout_.scale;
        const float w = static_cast<float>(scale.points(rect.width()));
        const float h = static_cast<float>(scale.points(rect.height()));
        const auto theme = entry_.bubble;
        const art::Key state{action == Action::Accept, pressed_ == window, hovered_ == window, focused_ == window};
        auto color = art::palette(theme).ink;
        art::vectors(button, scale, true, [&](g::Graphics& canvas) {
            if (action == Action::Close) {
                art::closeKey(canvas, theme, w, h, false, state);
            } else if (action == Action::Another || action == Action::Journal) {
                art::Path pill(0, 0);
                pill.rounded(2, 2, w - 4, h - 4, 13);
                const auto palette = art::palette(theme);
                art::fill(canvas, pill, state.pressed || state.hover ? palette.bottom : palette.top);
                art::stroke(canvas, pill, palette.detail, state.focus || state.hover ? 2.f : 1.f);
            } else {
                color = art::drawKey(canvas, theme, state.active ? 0 : 1, w, h, state, true);
            }
        });
        if (action != Action::Close) {
            const bool change = action == Action::Another || action == Action::Journal;
            if (!drawLabel(button.dc(), scale, item.label, change ? 4 : 32, (state.pressed ? 2 : 0) - 1,
                           change ? static_cast<int>(std::lround(w)) - 8 : contextual_ ? 77 : 70, static_cast<int>(std::lround(h)), change ? 13 : 15,
                           art::rgb(color), FW_BOLD, DT_CENTER, contextual_ ? 12 : 13)) return false;
        }
        if (!copyPixels(dc, 0, 0, button, {0, 0, button.width(), button.height()})) return false;
        if (neutral) item.resting = std::move(surface);
    }
    painted_ |= 1u << static_cast<unsigned>(action);
    return true;
}

bool Prompt::paintAll(HDC dc) {
    if (!paint(window_, dc)) return false;
    for (const auto& item : controls_) {
        if (!item.window) continue;
        const auto r = item.rect;
        Surface local(r.width(), r.height());
        if (!paint(item.window, local.dc()) ||
            !copyPixels(dc, r.left, r.top, local, {0, 0, r.width(), r.height()})) return false;
    }
    return true;
}

bool Prompt::present() {
    if (!window_ || failed_) return false;
    painted_ = 0;
    changing_ = false;
    if (owner_->testing_) {
        // Inject only the physical display boundary. No visible UI or input.
        Surface image(background_.width(), background_.height());
        if (!owner_->testSignals_.display ||
            !SendMessageW(window_, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(image.dc()),
                          PRF_CLIENT | PRF_CHILDREN)) return false;
    } else {
        ShowWindow(window_, layout_.preview ? SW_SHOWNORMAL : SW_SHOWNOACTIVATE);
        if (!RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW))
            return false;
        if (layout_.preview) SetFocus(GetNextDlgTabItem(window_, nullptr, FALSE));
    }
    presented_ = true;
    return visible();
}

bool Prompt::visible() const {
    if (!window_ || !presented_ || failed_ || !(painted_ & 1)) return false;
    if (owner_->testing_ ? !owner_->testSignals_.display : !IsWindowVisible(window_)) return false;
    RECT outer{};
    const auto origin = layout_.place.origin;
    if (!GetWindowRect(window_, &outer) || outer.left != origin.x || outer.top != origin.y ||
        outer.right - outer.left != background_.width() || outer.bottom - outer.top != background_.height())
        return false;
    for (const auto& item : controls_) {
        if (!item.window) continue;
        const auto rect = item.rect;
        RECT bounds{};
        if (!GetWindowRect(item.window, &bounds) ||
            !(GetWindowLongPtrW(item.window, GWL_STYLE) & WS_VISIBLE) ||
            bounds.left != origin.x + rect.left || bounds.top != origin.y + rect.top ||
            bounds.right != origin.x + rect.right || bounds.bottom != origin.y + rect.bottom ||
            !(painted_ & (1u << GetDlgCtrlID(item.window)))) return false;
    }
    return true;
}

} // namespace pv
