#include "app.hpp"

namespace pv {

bool App::talkDesktop() {
    if (keys_.finishing || !desktopReady() || deskBusy_ || gesture_.waiting() || deskPrompt_.window()) return false;
    // Resolve the ordinary double-click first. Settle the awake clock and
    // obtain a fresh screen before consuming this specific context.
    deskRefresh_ = true;
    step(true);
    if (!desktopReady() || desk_.hidden() || !(desk_.state().flags & PV_DESK_CONTEXT)) return false;
    if (desk_.issue(core_, lastTick_, PV_DESK_TALK) != PV_PACK_OK) return false;
    step();
    return true;
}

void App::syncDeskPrompt() {
    const auto s = desk_.state();
    auto& view = deskPrompt_;
    if (!s.token || desk_.hidden() || visibility_.hidden() || !desktopReady()) {
        if (view.window()) view.close();
        return;
    }
    const auto live = [&] {
        return desk_.state().token == s.token && !desk_.expired(awake()) &&
               !visibility_.hidden() && !desk_.hidden() && desktopReady();
    };
    if (deskLayout_ && live()) {
        const auto& layout = *deskLayout_;
        const bool shown = view.ticket() == s.token && view.window();
        if (shown && view.layout_.place.origin.x == layout.place.origin.x &&
            view.layout_.place.origin.y == layout.place.origin.y && view.visible()) return;
        // A geometry change retires a pressed button. Never move a live
        // target under the pointer or rebind an old answer to the next line.
        if (!shown) {
            const auto kind = (s.flags & PV_DESK_CHOICES) ? PV_PRO_ASK : PV_PRO_REPLY;
            if (view.prepare({0, s.bubble, kind}, s.token, layout) && live() &&
                view.present() && live()) return;
        }
    }
    view.close();
    if (s.token != desk_.state().token) return;
    PvDesktopInput in{};
    in.token = s.token;
    desk_.issue(core_, lastTick_, PV_DESK_DISMISS, &in);
    frame_ = core_.step();
    readDesktop();
    render();
}

void App::deskAnswer(Epoch epoch, Ticket token, PromptAction action) {
    if (deskBusy_ || !current(epoch) || deskPrompt_.epoch_ != epoch || deskPrompt_.ticket() != token ||
        !token || !desktopReady() || !deskPrompt_.window()) return;
    const bool answer = action == PromptAction::Accept || action == PromptAction::Later;
    if (!answer && action != PromptAction::Close) return;
    deskBusy_ = true;
    // The original message can arrive after expiry, including during a
    // synchronous focus/capture change. Settle before checking its token.
    step(true);
    if (current(epoch) && desktopReady() && deskPrompt_.ticket() == token &&
        validDeskChoice(desk_.state(), token, awake(), desk_, answer)) {
        PvDesktopInput in{};
        in.token = token;
        const auto op = action == PromptAction::Accept ? PV_DESK_FIRST :
                        action == PromptAction::Later ? PV_DESK_SECOND : PV_DESK_DISMISS;
        desk_.issue(core_, lastTick_, op, &in);
        step();
    }
    deskBusy_ = false;
}

} // namespace pv
