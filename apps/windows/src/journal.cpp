#include "app.hpp"
#include "panel_art.hpp"

namespace pv {
namespace {
constexpr int collection = 170, outing = 171, notification = 172, detail = 173;
struct JournalRow {
    int code, x, y, w, h;
    const wchar_t* label;
    unsigned flag = 0;
};
constexpr JournalRow rows[]{
    {collection, 35,  88, 445, 26, L""},
    {outing,     35, 124, 290, 26, L""},
    {id(Command::Explore), 339, 118, 139, 36, L"出门逛逛"},
    {detail,     35, 158, 445, 24, L"只在本机模拟外出。不用等它，礼物会自动收好。"},
    {id(Command::Nearby),      35, 211, 210, 32, L"安静靠近",     PV_DESK_QUIET},
    {id(Command::Daily),      258, 211, 214, 32, L"独处时做点小事", PV_DESK_DAILY},
    {id(Command::Environment), 35, 249, 210, 32, L"回应窗口变化", PV_DESK_ENV},
    {id(Command::Trips),      258, 249, 214, 32, L"允许本地探索", PV_DESK_TRIPS},
    {notification, 35, 308, 445, 30, L""}
};

constexpr auto unsaved = L"这次更改尚未保存。请稍后检查，重启后可能恢复旧设置。";
}

void Panel::createJournal() {
    for (const auto& row : rows) {
        const bool action = journalCommand(static_cast<Command>(row.code));
        const auto style = action ? WS_TABSTOP | (row.flag ? BS_CHECKBOX : BS_PUSHBUTTON)
                                  : SS_NOPREFIX | SS_CENTERIMAGE;
        const auto child = CreateWindowExW(0, action ? L"BUTTON" : L"STATIC", row.label,
            WS_CHILD | WS_VISIBLE | style, 0, 0, 1, 1, window_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(row.code)), GetModuleHandleW(nullptr), nullptr);
        require(child && (!action || SetWindowSubclass(child, childProcedure, 1,
                reinterpret_cast<DWORD_PTR>(this))), "journal control");
    }
    refreshJournal(journal_);
}

void Panel::positionJournal() {
    const auto font = uiFont(px(15), FW_NORMAL);
    require(font != nullptr, "journal font");
    for (const auto& row : rows) {
        const auto child = GetDlgItem(window_, row.code);
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        SetWindowPos(child, nullptr, px(row.x), px(row.y), px(row.w), px(row.h), SWP_NOACTIVATE | SWP_NOZORDER);
    }
    if (editFont_) DeleteObject(editFont_);
    editFont_ = font;
}

void Panel::journalArt() {
    art::vectors(background_, scale_, false, [&](g::Graphics& canvas) {
        const auto spec = art::form(view_);
        const auto height = static_cast<float>(spec.height);
        canvas.Clear(art::color(0xffffff));
        art::Path card(0,0);
        card.rounded(2,2,510,height - 4,26);
        art::wash(canvas, card, 0xf0eaff, 0xfff5e8, 0, height);
        art::stroke(canvas, card, 0x614887, 2.f);
        drawPortrait(canvas, *assets_.portrait, 26, 15, 45);
        const auto page = [&](float y, float h) {
            art::Path sheet(0,0);
            sheet.rounded(20,y,474,h,16);
            art::fill(canvas, sheet, 0xffffff);
            art::stroke(canvas, sheet, 0xdfd6ef, 1.f);
        };
        page(73,119);
        page(200,92);
        page(height - 62,46);
    });
    label(background_.dc(), L"收藏与陪伴", 83,17,347,40,21,RGB(56,38,90),FW_BOLD,DT_LEFT);
}

void Panel::journalNotice(const wchar_t* message) {
    journalNotice_ = message;
    refreshJournal(journal_);
}

void Panel::refreshJournal(const PvDesktopState& state) {
    if (!window_ || view_ != View::Journal) return;
    // Real Win32 controls, including checked states and accessible names,
    // are always projections of the accepted state, never optimistic edits.
    const bool pending = (state.flags & PV_DESK_PENDING) != 0;
    const bool enabled = (state.flags & PV_DESK_ENABLED) != 0;
    const bool dirty = (state.flags & PV_DESK_DIRTY) != 0;
    const auto text = [&](int code, const std::wstring& message) {
        const auto child = GetDlgItem(window_, code);
        wchar_t old[256]{};
        GetWindowTextW(child, old, static_cast<int>(std::size(old)));
        if (old != message) SetWindowTextW(child, message.c_str());
    };
    const std::array<unsigned,3> counts{state.stars, state.leaves, state.letters};
    std::wstring items;
    for (unsigned i = 0; i < counts.size(); ++i) {
        if (i) items += L"     ";
        items += itemNames_[i] + L" × " + std::to_wstring(counts[i]);
    }
    text(collection, items);
    text(outing, pending ? L"已经出门了，回来再看收藏吧。" : L"想带点什么回来呢？");
    const auto enable = [&](int code, bool allowed) {
        const auto child = GetDlgItem(window_, code);
        if (!allowed && focus_ == child) focus(GetDlgItem(window_, id(Command::Dismiss)));
        if (!!IsWindowEnabled(child) != allowed) EnableWindow(child, allowed);
    };
    enable(id(Command::Explore), enabled && !pending && !dirty && (state.options & PV_DESK_TRIPS));
    for (const auto& row : rows) if (row.flag) {
        const auto child = GetDlgItem(window_, row.code);
        const WPARAM check = (state.options & row.flag) ? BST_CHECKED : BST_UNCHECKED;
        if (static_cast<WPARAM>(SendMessageW(child, BM_GETCHECK, 0, 0)) != check)
            SendMessageW(child, BM_SETCHECK, check, 0);
        enable(row.code, enabled);
    }
    text(notification, !enabled ? L"当前伙伴已更换，请关闭后再打开。" : dirty ? unsaved :
         journalNotice_.empty() ? L"设置仅对这位伙伴生效。按 Esc 收起。" : journalNotice_);
    journal_ = state;
}

void App::openJournal(HWND previous) {
    if (!formal() || !current(epoch_) || !desk_.enabled() || inMenu_ || quitting_ || exitStarted_ ||
        visibility_.hidden() || gesture_.held() || gesture_.waiting() || blowing() || drum_.window() ||
        panel_.window() || prompt_.window() != previous || (previous && !prompt_.preview())) return;
    resetDesktop();
    setRoam(false);
    core_.sync(calendar(), visibility_.mask());
    readDesktop();
    if (!desk_.enabled()) return;
    for (unsigned index = PV_DESK_STAR; index <= PV_DESK_LETTER; ++index) {
        auto& name = panel_.itemNames_[index - 1];
        name = core_.deskText(epoch_, 0, PV_DESK_ITEM_NAME, index);
        if (name.empty()) return;
    }
    panel_.open(pet_, View::Journal, core_.name(), screen_, origin_, sprite_.width(),
                {}, core_.identity(), false, previous, &desk_.state());
    if (previous) prompt_.close();
    step();
}

void App::journalAction(Command code) {
    if (panel_.view() != View::Journal || !current(panel_.epoch_) || !formal() || inMenu_ ||
        visibility_.hidden() || quitting_ || exitStarted_ || changing_ || syncing_ || deskBusy_) return;
    const auto owner = epoch_;
    deskBusy_ = true;
    step(true);
    const auto loaded = core_.sync(calendar(), visibility_.mask());
    readDesktop();
    if (!loaded || !desk_.enabled() || !current(owner) || panel_.view() != View::Journal) {
        panel_.journalNotice(unsaved);
        deskBusy_ = false;
        return;
    }
    if (code == Command::Explore) {
        // End the competing UI and acquire an entirely new unobstructed
        // snapshot. Never reuse a pre-menu SAFE bit or retry a failed trip.
        panel_.close();
        resetDesktop();
        step(true);
        const auto result = current(owner) && desktopReady() && !desk_.expired(awake()) &&
            desk_.sampled() && (desk_.state().flags & PV_DESK_SAFE)
            ? desk_.issue(core_, lastTick_, PV_DESK_EXPLORE) : PV_PACK_REJECTED;
        step();
        deskBusy_ = false;
        if (result && !testing_ && !visibility_.hidden() && current(owner)) {
            // The tray is passive even if the user has already switched away.
            NOTIFYICONDATAW notice{};
            notice.cbSize = sizeof(notice);
            notice.hWnd = pet_;
            notice.uID = trayId();
            notice.uFlags = NIF_INFO;
            notice.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND | NIIF_RESPECT_QUIET_TIME;
            lstrcpynW(notice.szInfoTitle, L"收藏与陪伴", static_cast<int>(std::size(notice.szInfoTitle)));
            lstrcpynW(notice.szInfo, result == PV_LIFE_STORAGE ? unsaved :
                      L"这会儿不方便出门。等桌面空下来再试吧。", static_cast<int>(std::size(notice.szInfo)));
            Shell_NotifyIconW(NIM_MODIFY, &notice);
        }
        return;
    }
    for (const auto& row : rows) if (row.flag && row.code == id(code)) {
        PvDesktopInput change{};
        change.arg = desk_.state().options ^ row.flag;
        const auto result = desk_.issue(core_, lastTick_, PV_DESK_SET, &change);
        step();
        panel_.journalNotice(result ? unsaved : L"");
        break;
    }
    deskBusy_ = false;
}

} // namespace pv
