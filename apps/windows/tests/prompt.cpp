#include "prompt.hpp"
#include "upgrade.hpp"

namespace pv {
namespace {
using Action = PromptAction;

bool enabledItem(HMENU menu, UINT command) {
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        if (const auto child = GetSubMenu(menu, i)) {
            if (enabledItem(child, command)) return true;
        } else if (GetMenuItemID(menu, i) == command) {
            return !(GetMenuState(menu, static_cast<UINT>(i), MF_BYPOSITION) & (MF_DISABLED | MF_GRAYED));
        }
    }
    return false;
}
}

void PromptTest::menu(Command choice) {
    app.beginMenu();
    const auto root = app.menu();
    const bool enabled = enabledItem(root, static_cast<UINT>(id(choice)));
    DestroyMenu(root);
    require(enabled && app.endMenu(id(choice)), "missing or disabled speech menu command");
    app.check();
}

void PromptTest::key(Action action, UINT code) {
    MSG message{};
    message.hwnd = child(action);
    message.message = WM_KEYDOWN;
    message.wParam = code;
    require(message.hwnd && app.prompt_.translate(message), "speech keyboard input");
    app.check();
}

void PromptTest::click(Action action) {
    const auto button = child(action);
    require(button != nullptr, "missing clickable speech button");
    SendMessageW(button, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(12, 12));
    app.check();
    require(app.prompt_.pressed_ == button, "button failed to track press");
    SendMessageW(button, WM_LBUTTONUP, 0, MAKELPARAM(12, 12));
    app.check();
}

void PromptTest::examples(bool exportView) {
    const auto before = app.core_.proactive();
    const auto life = app.core_.life();
    const auto frame = app.frame_.displayed();
    const auto reads = app.testSignals_.reads, gates = app.testSignals_.gates;
    menu(Command::Examples);
    for (const auto theme : exampleOrder) {
        auto& prompt = app.prompt_;
        checkControls();
        const auto entry = app.core_.example(theme);
        require(prompt.preview() && !prompt.ticket() && prompt.entry().line_id == entry.line_id &&
                prompt.entry().kind == entry.kind, "wrong preview order");
        if (theme == exampleOrder[0] && exportView) save(folder / L"preview.png");
        key(Action::Another, VK_TAB);
        if (entry.kind == PV_PRO_ASK) {
            key(Action::Accept, VK_RETURN);
            checkControls();
            require(prompt.entry().kind == PV_PRO_REPLY && prompt.entry().line_id == entry.line_id,
                    "preview did not show an answer");
        }
        key(Action::Another, VK_SPACE);
    }
    key(Action::Another, VK_ESCAPE);
    require(!app.prompt_.window(), "Esc left example open");
    menu(Command::Examples);
    click(Action::Later);
    require(!app.prompt_.window(), "deferred preview stayed open");
    menu(Command::Examples);
    click(Action::Close);
    const auto after = app.core_.proactive();
    const auto lifeAfter = app.core_.life();
    const auto frameAfter = app.frame_.displayed();
    require(!app.prompt_.window() && !std::memcmp(&before, &after, sizeof(before)) &&
            !std::memcmp(&life, &lifeAfter, sizeof(life)) && !std::memcmp(&frame, &frameAfter, sizeof(frame)) &&
            app.testSignals_.reads == reads && app.testSignals_.gates == gates, "preview changed real state");
    proof.previewClean = true;
}

void PromptTest::environment() {
    auto& signals = app.testSignals_;
    menu(Command::Reduce);
    const auto before = app.core_.proactive();
    advance(180000);
    SendMessageW(app.pet_, WM_SETFOCUS, 0, 0);
    SendMessageW(app.pet_, WM_SETTINGCHANGE, 0, 0);
    proof.defaultOff = !before.options && !before.saved_options && !before.next_ms &&
                       !app.speech_.active() && !app.safety_.active() && !app.prompt_.window() &&
                       !signals.gates && !signals.reads && !signals.readers;
    require(proof.defaultOff, "disabled speech consulted system state or armed a wake");
    menu(Command::Speak);
    require(!app.nextWake(app.now()), "no consent or interaction but host started polling");
    advance(180000);
    menu(Command::Pat);
    advance(29999);
    require(!app.prompt_.window(), "follow-up interrupted an interaction");
    advance(1);
    waitForDisplay();
    require(app.core_.proactive().flags & PV_PRO_FOLLOWUP, "missing recent-interaction fallback");
    proof.disabledIdle += signals.reads;
    require(!proof.disabledIdle, "idle read without authorization");
    signals.notifications = QUNS_BUSY;
    advance(1000);
    require(!app.prompt_.window() && !app.core_.proactive().missed && !signals.reads, "busy signal ignored");
}

void PromptTest::revoke() {
    enable();
    auto& signals = app.testSignals_;
    signals.idleMs = 19999;
    advance(180000);
    signals.idleMs = 90001;
    advance(60000);
    signals.sampleValid = false;
    advance(60000);
    require(!app.prompt_.window() && signals.reads == 3, "busy, away or faulty sample was accepted");
    signals.sampleValid = true;
    signals.idleMs = 20000;
    signals.result = E_FAIL;
    advance(60000);
    require(!app.prompt_.window() && signals.reads == 3, "notification failure sampled idle");
    signals.result = S_OK;
    app.testForeground_.reliable = false;
    advance(60000);
    app.testForeground_.reliable = true;
    signals.sessionKnown = false;
    advance(60000);
    signals.sessionKnown = true;
    signals.unlocked = false;
    advance(60000);
    require(!app.prompt_.window() && signals.reads == 3, "unknown visibility or lock sampled idle");
    signals.unlocked = true;
    waitForDisplay();
    const auto positive = signals.reads;
    require(positive > 3, "positive idle calibration missing");
    menu(Command::IdleTime);
    advance(360000);
    require(!app.prompt_.window() && positive == signals.reads &&
            !(app.core_.proactive().options & PV_PRO_IDLE), "idle revocation did not stick");
    menu(Command::IdleTime);
    menu(Command::Goodnight);
    menu(Command::Mute);
    const auto gates = signals.gates;
    advance(360000);
    examples(false);
    require((app.core_.proactive().options & PV_PRO_MUTED) && !app.speech_.active() &&
            positive == signals.reads && signals.gates == gates, "muted speech still awake");
    menu(Command::Speak);
    SendMessageW(app.pet_, WM_SETFOCUS, 0, 0);
    SendMessageW(app.pet_, WM_SETTINGCHANGE, 0, 0);
    advance(360000);
    const auto off = app.core_.proactive();
    proof.revoked = !off.options && !off.saved_options && !off.next_ms && positive == signals.reads &&
                    !app.prompt_.window() && !app.speech_.active() && !app.safety_.active() &&
                    gates == signals.gates;
    require(proof.revoked, "disabled speech retained consent or restarted after focus");
    proof.idle += positive;
}

SpeechEvidence PromptTest::run(Core& core, Assets& assets, const fs::path& root, const fs::path& output) {
    SpeechEvidence proof;
    const auto folder = output / L"proactive";
    std::wstring firstReply;
    const auto scenario = [&](const wchar_t* name, auto exercise) {
        test::fixedProfile(core, root / (std::wstring(name) + L".sqlite3"));
        App app(core, assets, true);
        app.start();
        PromptTest test{app, folder, proof};
        try {
            exercise(test);
            app.check();
        } catch (const std::exception& failure) {
            throw std::runtime_error(utf8(name) + " / " + failure.what());
        }
    };
    scenario(L"试读", [&](PromptTest& test) {
        test.catalogue();
        test.examples(true);
        firstReply = test.doubleClick();
    });
    scenario(L"本地互动", [&](PromptTest& test) {
        require(firstReply == test.doubleClick(), "preview consumed a legacy response");
    });
    scenario(L"正式回应", [&](PromptTest& test) {
        test.accept();
        proof.manualUntouched = test.doubleClick() == firstReply;
        require(proof.manualUntouched, "invitation changed the greeting cursor");
    });
    scenario(L"阅读", [](PromptTest& test) { test.pause(); });
    scenario(L"撤下", [](PromptTest& test) { test.interruption(); });
    scenario(L"降级", [](PromptTest& test) { test.environment(); });
    scenario(L"撤权", [](PromptTest& test) { test.revoke(); });
    scenario(L"按下", [&](PromptTest& test) {
        test.enable();
        test.waitForDisplay();
        require(test.doubleClick() == firstReply && !test.app.core_.proactive().missed,
                "speech broke body press / double-click");
    });
    Calendar reopen{};
    scenario(L"冷却", [&](PromptTest& test) {
        test.sequence();
        reopen = test.app.testCalendar_;
    });
    core.open(root / L"冷却.sqlite3");
    {
        App app(core, assets, true);
        app.testCalendar_ = reopen;
        app.start();
        PromptTest test{app, folder, proof};
        const auto restored = core.proactive();
        proof.reopened = restored.missed == 2 && restored.interval_ms == proof.intervals[1] &&
                         restored.options == (PV_PRO_ON | PV_PRO_IDLE);
        require(proof.reopened, "lost cooldown after restart");
        test.examples(false);
        test.advance(3600000);
        require(!app.prompt_.window() && core.proactive().missed == 2, "restart shortened cooldown");
        test.menu(Command::Pat);
        proof.missed[3] = core.proactive().missed;
        proof.intervals[2] = core.proactive().interval_ms;
        require(!proof.missed[3] && proof.intervals[2] == proof.intervals[0] && !app.prompt_.window(),
                "direct interaction failed to reset policy");
    }
    return proof;
}

void SpeechEvidence::report(std::ostream& out) const {
    out << R"(,"proactive":{"variants":)" << variants << R"(,"lines":)" << lines
        << R"(,"invitations":)" << invitations << R"(,"default_off":)" << defaultOff
        << R"(,"preview_clean":)" << previewClean << R"(,"focus_kept":)" << focusKept
        << R"(,"manual_untouched":)" << manualUntouched << R"(,"paused_reading":)" << pausedReading
        << R"(,"interrupted":)" << interrupted << R"(,"cooldown_reopened":)" << reopened
        << R"(,"reply_once":)" << replyOnce << R"(,"signals_revoked":)" << revoked
        << R"(,"hidden_clean":)" << hidden << R"(,"disabled_idle_reads":)" << disabledIdle
        << R"(,"idle_reads":)" << idle << R"(,"durations_ms":[)" << durations[0] << ',' << durations[1]
        << R"(],"unanswered":[)" << missed[0] << ',' << missed[1] << ',' << missed[2] << ',' << missed[3]
        << R"(],"intervals_ms":[)" << intervals[0] << ',' << intervals[1] << ',' << intervals[2] << "]}";
}

} // namespace pv
