#include "app.hpp"
#include "panel_art.hpp"

namespace pv {
namespace {
constexpr int collection = 170, outing = 171, notification = 172, detail = 173,
              scope = 174, revoke = 175, observations = 176;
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
    {id(Command::Remember), 35, 309, 214, 31, L"允许在本机记忆互动", PV_DESK_MEMORY},
    {id(Command::Share),   258, 309, 219, 31, L"允许展示记忆", PV_DESK_SHARE},
    {scope,        35, 342, 445, 24, L"只记抚摸和玩耍次数，用于调整偏好。展示需另行同意。"},
    {revoke,       35, 366, 445, 24, L"停用记忆会清除记录和更正，保留收藏。"},
    {observations, 35, 393, 445, 25, L""},
    {id(Command::Automatic), 35, 425, 100, 35, L"按记录判断"},
    {id(Command::Calm),     142, 425, 100, 35, L"偏爱安静"},
    {id(Command::Playful),  249, 425, 100, 35, L"偏爱玩耍"},
    {id(Command::Forget),   356, 425, 120, 35, L"清除记忆…"},
    {notification, 35, 490, 445, 30, L""}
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
    refreshJournal(journal_, privacyPending_);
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
        page(302,170);
        page(height - 62,46);
    });
    label(background_.dc(), L"收藏与陪伴", 83,17,347,40,21,RGB(56,38,90),FW_BOLD,DT_LEFT);
}

void Panel::journalNotice(const wchar_t* message) {
    journalNotice_ = message;
    refreshJournal(journal_, privacyPending_);
}

void Panel::refreshJournal(const PvDesktopState& state, bool privacyPending) {
    if (!window_ || view_ != View::Journal) return;
    // Real Win32 controls, including checked states and accessible names,
    // are always projections of the accepted state, never optimistic edits.
    const bool pending = (state.flags & PV_DESK_PENDING) != 0;
    const bool enabled = (state.flags & PV_DESK_ENABLED) != 0;
    const bool dirty = (state.flags & PV_DESK_DIRTY) != 0;
    if (!dirty && (journal_.flags & PV_DESK_DIRTY)) journalNotice_.clear();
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
        enable(row.code, enabled && (!dirty || (state.options & row.flag)));
    }
    const bool memory = (state.options & PV_DESK_MEMORY) != 0;
    if (!memory) confirmForget_ = false;
    enable(id(Command::Share), enabled && memory && (!dirty || (state.options & PV_DESK_SHARE)));
    const wchar_t* const choices[]{L"未定", L"安静", L"玩耍"};
    text(observations, !memory ? L"记忆未启用。可以照常互动和收藏。" :
        L"抚摸 " + std::to_wstring(state.calm) + L" 次   玩耍 " + std::to_wstring(state.play) +
        L" 次     偏好 " + choices[state.preference] +
        L"     更正 " + (state.correction ? choices[state.correction] : L"无"));
    // Confirm and cancel occupy different buttons. A double-click on
    // Forget can only cancel, never implicitly erase a record.
    text(id(Command::Automatic), confirmForget_ ? L"确认清除" : L"按记录判断");
    text(id(Command::Forget), confirmForget_ ? L"取消" : L"清除记忆…");
    for (auto code : {Command::Automatic, Command::Calm, Command::Playful, Command::Forget})
        enable(id(code), enabled && memory &&
            (!confirmForget_ || code == Command::Forget || code == Command::Automatic));
    privacyPending_ = privacyPending;
    text(notification, !enabled ? L"当前伙伴已更换，请关闭后再打开。" : privacyPending ? unsaved :
         confirmForget_ ? L"清除记录和更正，保留记忆开关与收藏。请确认或取消。" :
         dirty && pending ? L"礼物还没保存，稍后会自动重试。" : dirty ? L"档案正在等待保存。" :
         journalNotice_.empty() ? L"设置仅对这位伙伴生效。按 Esc 收起。" : journalNotice_);
    journal_ = state;
}

void App::openJournal(HWND previous) {
    if (!formal() || !current(epoch_) || !desk_.enabled() || inMenu_ || quitting_ || exitStarted_ ||
        visibility_.hidden() || gesture_.held() || gesture_.waiting() || blowing() || drum_.window() ||
        panel_.window() || prompt_.window() != previous || (previous && !prompt_.preview())) return;
    resetDesktop();
    setRoam(false);
    desk_.syncAndRead(core_, calendar(), visibility_.mask(), lastTick_);
    if (!desk_.enabled()) return;
    for (unsigned index = PV_DESK_STAR; index <= PV_DESK_LETTER; ++index) {
        auto& name = panel_.itemNames_[index - 1];
        name = core_.deskText(epoch_, 0, PV_DESK_ITEM_NAME, index);
        if (name.empty()) return;
    }
    panel_.open(pet_, View::Journal, core_.name(), screen_, origin_, sprite_.width(),
                {}, core_.identity(), false, previous, &desk_.state(), desk_.privacyPending());
    if (previous) prompt_.close();
    step();
}

void App::journalAction(Command code) {
    if (panel_.view() != View::Journal || !current(panel_.epoch_) || !formal() || inMenu_ ||
        visibility_.hidden() || quitting_ || exitStarted_ || changing_ || syncing_ || deskBusy_) return;
    const auto owner = epoch_;
    const auto generation = panel_.generation_;
    const auto shown = panel_.journal_.options;
    deskBusy_ = true;
    step(true);
    const auto loaded = desk_.syncAndRead(core_, calendar(), visibility_.mask(), lastTick_);
    if (!current(owner) || panel_.generation_ != generation || panel_.view() != View::Journal) {
        deskBusy_ = false;
        return;
    }
    // A failed sync can itself be a pending privacy change. Do not
    // block revocation or deletion behind that same write lock.
    const bool restrict = (code == Command::Remember && (shown & PV_DESK_MEMORY)) ||
                          (code == Command::Share && (shown & PV_DESK_SHARE)) || code == Command::Forget ||
                          (code == Command::Automatic && panel_.confirmForget_);
    if (!desk_.enabled() || shown != desk_.state().options || (!loaded && !restrict)) {
        panel_.refreshJournal(desk_.state(), desk_.privacyPending());
        panel_.journalNotice(!loaded ? unsaved : L"设置已变化，请重新核对。");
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
    const auto options = desk_.state().options;
    const bool memory = (options & PV_DESK_MEMORY) != 0;
    if ((code == Command::Share || id(code) >= id(Command::Automatic)) && !memory) {
        deskBusy_ = false;
        return;
    }
    if (code == Command::Forget) {
        panel_.confirmForget_ = !panel_.confirmForget_;
        panel_.journalNotice(L"");
        if (panel_.confirmForget_) panel_.focus(GetDlgItem(panel_.window(), id(Command::Automatic)));
        deskBusy_ = false;
        return;
    }
    PvDesktopInput change{};
    const bool confirm = std::exchange(panel_.confirmForget_, false);
    int result = PV_PACK_REJECTED;
    if (confirm && code == Command::Automatic) {
        result = desk_.issue(core_, lastTick_, PV_DESK_FORGET);
    } else if (!confirm && id(code) >= id(Command::Automatic) && id(code) <= id(Command::Playful)) {
        change.arg = code == Command::Automatic ? PV_DESK_AUTO :
                     code == Command::Calm ? PV_DESK_CALM : PV_DESK_PLAY;
        result = desk_.issue(core_, lastTick_, PV_DESK_CORRECT, &change);
    } else {
        for (const auto& row : rows) if (row.flag && row.code == id(code)) {
            // One explicit action changes only its own grant. Revocation
            // also removes the dependent display permission.
            change.arg = options ^ row.flag;
            if (!(change.arg & PV_DESK_MEMORY)) change.arg &= ~PV_DESK_SHARE;
            result = desk_.issue(core_, lastTick_, PV_DESK_SET, &change);
            break;
        }
    }
    step();
    panel_.journalNotice(result && !(desk_.state().flags & PV_DESK_DIRTY) ? unsaved : L"");
    deskBusy_ = false;
}

} // namespace pv
