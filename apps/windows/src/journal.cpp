#include "app.hpp"
#include "panel_art.hpp"

namespace pv {
namespace {
constexpr int collection = 170, outing = 171, notification = 172, detail = 173,
              scope = 174, revoke = 175, observations = 176, leaf = 177, letter = 178;
constexpr int shelves[]{collection, leaf, letter};
enum class Group { Shelf, Permission, Records, Common };
struct JournalRow {
    Group group;
    int code, x, y, w, h;
    const wchar_t* label;
    bool present(JournalPage page) const {
        switch (group) {
        case Group::Shelf: return page == JournalPage::Collection;
        case Group::Permission: return page != JournalPage::Collection;
        case Group::Records: return page == JournalPage::Memory;
        case Group::Common: return true;
        }
        return false;
    }
};
constexpr JournalRow rows[]{
    {Group::Shelf, collection,  34, 183, 144, 30, L""},
    {Group::Shelf, leaf,       185, 183, 144, 30, L""},
    {Group::Shelf, letter,     336, 183, 144, 30, L""},
    {Group::Shelf, outing,  35, 268, 274, 30, L""},
    {Group::Shelf, id(Command::Explore), 321, 263, 153, 40, L"出去走走"},
    {Group::Shelf, detail,  35, 320, 444, 25, L"只在本机模拟外出。不用等它，礼物会自动收好。"},
    {Group::Shelf, id(Command::MemoryPage), 166, 399, 182, 42, L"陪伴记忆"},

    {Group::Permission, id(Command::Remember), 42, 100, 410, 34, L"允许在本机记忆互动"},
    {Group::Permission, scope,  42, 144, 428, 28, L"只记抚摸和玩耍次数，用于调整偏好。不启用也能照常相处。"},
    {Group::Permission, revoke, 42, 176, 428, 28, L"停用记忆会清除记录和更正，保留收藏。"},
    {Group::Records, id(Command::Share), 42, 248, 419, 33, L"允许在气泡中提及记忆"},
    {Group::Records, observations, 36, 297, 442, 28, L""},
    {Group::Records, id(Command::Automatic), 35, 342, 100, 36, L"按记录判断"},
    {Group::Records, id(Command::Calm),     142, 342, 100, 36, L"偏爱安静"},
    {Group::Records, id(Command::Playful),  249, 342, 100, 36, L"偏爱玩耍"},
    {Group::Records, id(Command::Forget),   356, 342, 120, 36, L"清除记忆…"},
    {Group::Permission, id(Command::CollectionPage), 166, 415, 182, 41, L"返回收藏"},
    {Group::Common, notification, 35, 490, 445, 30, L""}
};
constexpr auto unsaved = L"这次更改尚未保存。请稍后检查，重启后可能恢复旧设置。";

void drawGifts(g::Graphics& canvas) {
    art::dot(canvas, 106,134,36,36,0xfff2cd);
    art::star(canvas,106,134,22,0xb76725,0xffcc55);
    art::dot(canvas,257,134,36,36,0xdbf6e8);
    art::Path sprout(242,149);
    sprout.bend(232,123,254,116,277,115);
    sprout.bend(275,139,268,157,242,149);
    sprout.close();
    art::fill(canvas,sprout,0x83d39f);
    art::stroke(canvas,sprout,0x317d67,2);
    art::line(canvas,0x317d67,2,{{238,154},{264,128}});
    art::dot(canvas,408,134,36,36,0xf0eaff);
    art::Path envelope(0,0);
    envelope.rounded(385,118,46,33,5);
    art::fill(canvas,envelope,0xffffff);
    art::stroke(canvas,envelope,0x8263b6,2);
    art::line(canvas,0x8263b6,2,{{387,121},{408,137},{429,121}});
    art::dot(canvas,408,136,5,5,0xe87883);
}
} // namespace

void Panel::createJournal() {
    for (const auto& row : rows) {
        if (!row.present(journalPage_)) continue;
        const auto code = static_cast<Command>(row.code);
        const bool action = journalCommand(code);
        const auto style = action ? WS_TABSTOP | (journalGrant(code) ? BS_CHECKBOX : BS_PUSHBUTTON)
            : SS_NOPREFIX | SS_CENTERIMAGE | (row.code == collection || row.code == leaf ||
                row.code == letter || row.code == notification ? SS_CENTER : SS_LEFT);
        const auto child = CreateWindowExW(0, action ? L"BUTTON" : L"STATIC", row.label,
            WS_CHILD | WS_VISIBLE | style, 0, 0, 1, 1, window_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(row.code)), GetModuleHandleW(nullptr), nullptr);
        require(child && (!action || SetWindowSubclass(child, childProcedure, 1,
                reinterpret_cast<DWORD_PTR>(this))), "journal control");
    }
}

void Panel::positionJournal() {
    const auto font = uiFont(px(15), FW_NORMAL);
    require(font != nullptr, "journal font");
    for (const auto& row : rows) {
        if (!row.present(journalPage_)) continue;
        const auto child = GetDlgItem(window_, row.code);
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        SetWindowPos(child, nullptr, px(row.x), px(row.y), px(row.w), px(row.h), SWP_NOACTIVATE | SWP_NOZORDER);
    }
    if (editFont_) DeleteObject(editFont_);
    editFont_ = font;
}

void Panel::journalArt() {
    const bool shelf = journalPage_ == JournalPage::Collection;
    art::vectors(background_, scale_, false, [&](g::Graphics& canvas) {
        const auto height = static_cast<float>(art::form(view_).height);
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
        if (shelf) {
            page(73,158);
            drawGifts(canvas);
            page(246,118);
        } else {
            page(73,146);
            if (journalPage_ == JournalPage::Memory) page(233,162);
            else {
                art::dot(canvas,257,313,72,72,0xffffff,152);
                art::glint(canvas,184,283,9,0xa084da);
                art::star(canvas,326,344,11,0xb76725,0xffcc55);
                drawPortrait(canvas, *assets_.portrait, 205,261,104);
            }
        }
        page(height - 62,46);
    });
    label(background_.dc(), shelf ? L"收藏" : L"陪伴记忆", 83,17,347,40,21,RGB(56,38,90),FW_BOLD,DT_LEFT);
}

void Panel::journalNotice(const wchar_t* message) {
    journalNotice_ = message;
    refreshJournal(journal_, privacyPending_);
}

void Panel::refreshJournal(const PvDesktopState& state, bool privacyPending, bool navigate) {
    if (!window_ || view_ != View::Journal) return;
    const bool shelf = journalPage_ == JournalPage::Collection;
    const auto target = journalPage(navigate ? shelf : !shelf, state);
    const bool changed = target != journalPage_;
    if (changed) {
        // Detached pages have no HWND, accessible object, hit area, or tab stop.
        layout_ = true;
        confirmForget_ = false;
        focus_ = hot_ = nullptr;
        for (const auto& row : rows) if (row.present(journalPage_))
            require(DestroyWindow(GetDlgItem(window_, row.code)) != FALSE, "journal detach");
        journalPage_ = target;
        createJournal();
        positionJournal();
        const auto title = (target == JournalPage::Collection ? L"收藏 · " : L"陪伴记忆 · ") + name_;
        SetWindowTextW(window_, title.c_str());
        layout_ = false;
    }
    const bool pending = (state.flags & PV_DESK_PENDING) != 0;
    const bool enabled = (state.flags & PV_DESK_ENABLED) != 0;
    const bool dirty = (state.flags & PV_DESK_DIRTY) != 0;
    if (navigate || (!dirty && (journal_.flags & PV_DESK_DIRTY))) journalNotice_.clear();
    const auto text = [&](int code, const std::wstring& message) {
        const auto child = GetDlgItem(window_, code);
        wchar_t old[256]{};
        GetWindowTextW(child, old, static_cast<int>(std::size(old)));
        if (old != message) SetWindowTextW(child, message.c_str());
    };
    if (target == JournalPage::Collection) {
        const std::array<unsigned,3> counts{state.stars, state.leaves, state.letters};
        for (unsigned i = 0; i < counts.size(); ++i)
            text(shelves[i], itemNames_[i] + L" × " + std::to_wstring(counts[i]));
        text(outing, pending ? L"已经出门了，回来再看收藏吧。" : L"想带点什么回来呢？");
    } else if (target == JournalPage::Memory) {
        const wchar_t* const choices[]{L"未定", L"安静", L"玩耍"};
        text(observations, L"抚摸 " + std::to_wstring(state.calm) + L" 次   玩耍 " + std::to_wstring(state.play) +
            L" 次     偏好 " + choices[state.preference] +
            L"     更正 " + (state.correction ? choices[state.correction] : L"无"));
        text(id(Command::Automatic), confirmForget_ ? L"确认清除" : L"按记录判断");
        text(id(Command::Forget), confirmForget_ ? L"取消" : L"清除记忆…");
    }
    for (const auto& row : rows) {
        const auto code = static_cast<Command>(row.code);
        if (!row.present(target) || !journalCommand(code)) continue;
        const auto child = GetDlgItem(window_, row.code);
        if (const auto flag = journalGrant(code)) {
            const WPARAM check = (state.options & flag) ? BST_CHECKED : BST_UNCHECKED;
            if (static_cast<WPARAM>(SendMessageW(child, BM_GETCHECK, 0, 0)) != check)
                SendMessageW(child, BM_SETCHECK, check, 0);
        }
        const bool allowed = journalAllows(target, code, state, confirmForget_);
        if (!allowed && focus_ == child) focus(GetDlgItem(window_, id(Command::Dismiss)));
        if (!!IsWindowEnabled(child) != allowed) EnableWindow(child, allowed);
    }
    privacyPending_ = privacyPending;
    text(notification, !enabled ? L"当前伙伴已更换，请关闭后再打开。" : privacyPending ? unsaved :
         confirmForget_ ? L"清除记录和更正，保留记忆开关与收藏。请确认或取消。" :
         dirty && pending ? L"礼物还没保存，稍后会自动重试。" : dirty ? L"档案正在等待保存。" :
         journalNotice_.empty() ? L"按 Esc 收起。" : journalNotice_);
    journal_ = state;
    if (changed) {
        refresh();
        const auto first = GetDlgItem(window_, id(target == JournalPage::Collection ?
            Command::MemoryPage : Command::Remember));
        focus(IsWindowEnabled(first) ? first : GetDlgItem(window_, id(Command::CollectionPage)));
    }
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
    if (!journalAllows(panel_.journalPage_, code, panel_.journal_, panel_.confirmForget_)) return;
    if (code == Command::MemoryPage || code == Command::CollectionPage) {
        deskBusy_ = true;
        panel_.refreshJournal(desk_.state(), desk_.privacyPending(), true);
        deskBusy_ = false;
        return;
    }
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
    if (!desk_.enabled() || shown != desk_.state().options || (!loaded && !restrict) ||
        !journalAllows(panel_.journalPage_, code, desk_.state(), panel_.confirmForget_)) {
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
            lstrcpynW(notice.szInfoTitle, L"收藏", static_cast<int>(std::size(notice.szInfoTitle)));
            lstrcpynW(notice.szInfo, result == PV_LIFE_STORAGE ? unsaved :
                      L"这会儿不方便出门。等桌面空下来再试吧。", static_cast<int>(std::size(notice.szInfo)));
            Shell_NotifyIconW(NIM_MODIFY, &notice);
        }
        return;
    }
    const auto options = desk_.state().options;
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
    } else if (!confirm && journalGrant(code)) {
        change.arg = journalOptions(options, code);
        result = desk_.issue(core_, lastTick_, PV_DESK_SET, &change);
    }
    step();
    panel_.journalNotice(result && !(desk_.state().flags & PV_DESK_DIRTY) ? unsaved : L"");
    deskBusy_ = false;
}

} // namespace pv
