#pragma once

#include "../src/app.hpp"
#include <sstream>

namespace pv::test {
void saveGuide(Panel& panel, PlayTips tips, const fs::path& folder, const std::string& prefix);
struct MenuItem {
    unsigned choice;
    std::wstring title;
};
} // namespace pv::test

namespace pv {
// Exercise the same help button and window procedures as an explicit
// interaction. Do not enter a visible TrackPopupMenuEx in a hidden test.
struct KeyboardTest {
    static void manage(App& app, unsigned choice, bool tray) {
        require(app.testing_ && !app.inMenu_ && !app.keys_.window, "unexpected menu reentry");
        const auto serial = app.menuSerial_;
        app.testMenuReturn_ = choice;
        if (tray) SendMessageW(app.pet_, trayMessage, 0, MAKELPARAM(WM_CONTEXTMENU, app.trayId()));
        else {
            SendMessageW(app.pet_, WM_RBUTTONDOWN, MK_RBUTTON, 0);
            SendMessageW(app.pet_, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(app.pet_), 0);
        }
        app.check();
        require(app.menuSerial_ == serial + 1 && !app.inMenu_ && !app.management_ &&
                !app.testMenuReturn_ && !app.jumpOffer_.token, "management tracking");
    }
    static HWND open(App& app, bool tray = true) {
        const auto samples = app.testPlaySamples_;
        manage(app, id(Command::Help), tray);
        const auto help = app.panel_.window();
        const auto button = GetDlgItem(help, id(Command::Keyboard));
        require(help && app.panel_.view() == View::Help && button && !IsWindowVisible(help) &&
                !app.keys_.window && app.testPlaySamples_ == samples, "help sampled play");
        const auto generation = app.menuSerial_;
        app.testHandoff_ = "button";
        app.testInterruption_ = 0;
        SendMessageW(button, BM_CLICK, 0, 0);
        app.check();
        const auto window = app.keys_.window;
        const auto first = window ? GetDlgItem(window, id(Command::Open)) : nullptr;
        if (IsWindow(help) || app.panel_.window() || app.panel_.view() != View::Hidden ||
            !window || IsWindowVisible(window) || !app.inMenu_ || !app.keyboardLive() ||
            app.roamReady_ || !first || app.keys_.focus != first || generation + 1 != app.menuSerial_) {
            std::ostringstream log;
            log << "keyboard handoff at " << app.testHandoff_ << " help=" << IsWindow(help)
                << " panel=" << app.panel_.window() << " view=" << static_cast<int>(app.panel_.view())
                << " keys=" << window << " visible=" << (window && IsWindowVisible(window))
                << " busy=" << app.inMenu_ << '/' << app.menuHandoff_ << " live=" << app.keyboardLive()
                << " roam=" << app.roamReady_ << " serial=" << generation << '/' << app.menuSerial_
                << '/' << app.keys_.serial << " epoch=" << app.epoch_ << '/' << app.keys_.epoch
                << " focus=" << app.keys_.focus << '/' << first << " cancel=" << app.testInterruption_
                << " pressed=" << app.gesture_.held() << '/' << app.gesture_.waiting() << '/'
                << app.contextPress_ << " prompt=" << app.prompt_.window() << " active=" << app.play_.active()
                << " discarded=" << app.discardedPlay_ << " effect=" << app.feedback_;
            throw std::runtime_error(log.str());
        }
        return window;
    }
    static std::vector<test::MenuItem> items(const App& app) {
        std::vector<test::MenuItem> result;
        const auto window = app.keys_.window;
        if (const auto invite = GetDlgItem(window, performanceBase)) {
            wchar_t title[64]{};
            require(GetWindowTextW(invite, title, 64) && IsWindowEnabled(invite) && app.hasInvite(),
                    "invitation label or binding");
            result.push_back({performanceBase, title});
        }
        const auto list = app.keys_.manual;
        if (!list) return result;
        const auto count = SendMessageW(list, LB_GETCOUNT, 0, 0);
        require(IsWindowEnabled(list) && count > 0, "disabled manual list");
        for (LRESULT j = 0; j < count; ++j) {
            wchar_t title[PV_PACK_TEXT_CAPACITY]{};
            const auto n = SendMessageW(list, LB_GETTEXTLEN, j, 0);
            const auto choice = SendMessageW(list, LB_GETITEMDATA, j, 0);
            require(n > 0 && n < static_cast<LRESULT>(std::size(title)) &&
                    SendMessageW(list, LB_GETTEXT, j, reinterpret_cast<LPARAM>(title)) == n &&
                    choice == static_cast<LRESULT>(performanceBase + result.size()), "manual name or index");
            result.push_back({static_cast<unsigned>(choice), title});
        }
        return result;
    }
    static void perform(App& app, unsigned choice) {
        if (const auto button = GetDlgItem(app.keys_.window, static_cast<int>(choice))) {
            SendMessageW(button, BM_CLICK, 0, 0);
        } else {
            const auto list = app.keys_.manual;
            const auto index = choice - performanceBase - app.keys_.first;
            require(list && SendMessageW(list, LB_SETCURSEL, index, 0) == static_cast<LRESULT>(index),
                    "manual selection");
            app.keyFocus(list);
            SendMessageW(list, WM_KEYDOWN, VK_RETURN, 0);
        }
        app.check();
        require(!app.inMenu_ && !app.keys_.window && (app.frame_.event == PV_EVT_MANUAL ||
                app.frame_.event == PV_EVT_INVITE_OFFER), "manual or invitation not performed");
    }
    // Public motion commands remain ABI regression cases, never UI routes.
    static void command(App& app, Command code) {
        if (app.inMenu_) return;
        if (code == Command::Sit || code == Command::Stand || code == Command::Walk || code == Command::Run) {
            app.cancelGroundPlay();
            app.resetChain();
            app.closeBlow();
            app.closeEcho();
            app.leaveHover();
            app.settleIdle();
            app.dismiss();
            app.core_.event(app.epoch_, code);
            app.step();
        } else app.command(app.epoch_, code);
        app.check();
    }
};
} // namespace pv
