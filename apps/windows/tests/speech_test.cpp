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

bool hasNotice(HMENU menu, const wchar_t* expected) {
    for (int i = 0; i < GetMenuItemCount(menu); ++i) {
        if (const auto child = GetSubMenu(menu, i)) {
            if (hasNotice(child, expected)) return true;
        } else {
            wchar_t label[80]{};
            if (GetMenuStringW(menu, static_cast<UINT>(i), label, 80, MF_BYPOSITION) > 0 &&
                std::wcscmp(label, expected) == 0) return true;
        }
    }
    return false;
}
}

void PromptTest::directPat() {
    const auto side = app.sprite_.width();
    const Point local{side / 2, side / 4};
    require(app.hit({app.origin_.x + local.x, app.origin_.y + local.y}), "head hit");
    const auto ticket = app.core_.probe(app.frame_, local, side);
    require(ticket && app.touch(ticket) && app.frame_.has(PV_FLAG_PAT), "speech contact");
}

void PromptTest::menu(Command choice) {
    app.beginMenu();
    const auto root = app.menu();
    const bool enabled = enabledItem(root, static_cast<UINT>(id(choice)));
    DestroyMenu(root);
    require(enabled && app.endMenu(app.menuEpoch_, app.menuSerial_, id(choice)), "missing or disabled speech menu command");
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
        constexpr unsigned examples[]{3, 10, 1, 24, 6, 33};
        require(entry.line_id == examples[theme - 1] && entry.bubble == theme &&
                entry.kind == PV_PRO_SAY, "incorrect framework example");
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
    // A style preview is always a monologue. Check the native deferred
    // preview path separately with the real invitation and answer controls.
    if (const auto ask = app.core_.example(0, 7); ask.kind == PV_PRO_ASK) {
        const auto layout = promptLayout(app.screen_.work, app.screen_.scale, app.origin_,
                                         app.sprite_.width(), true, true);
        require(layout && app.prompt_.prepare(ask, 0, *layout) && app.prompt_.present(), "ask example");
        click(Action::Later);
        require(!app.prompt_.window(), "deferred preview stayed open");
        require(app.prompt_.prepare(ask, 0, *layout) && app.prompt_.present(), "preview answer");
        key(Action::Accept, VK_RETURN);
        require(app.prompt_.entry().kind == PV_PRO_REPLY, "missing preview answer");
        click(Action::Close);
    }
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
    directPat();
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
    // Same session type and preview flag as --character-pack, using the
    // bundled test input. Exercise the real submenu before any disk profile.
    core.open(L":memory:", PV_OPEN_PREVIEW);
    {
        App app(core, assets, true, true);
        app.start();
        const auto rootMenu = app.menu();
        const bool readOnly = enabledItem(rootMenu, id(Command::Examples)) &&
                              !enabledItem(rootMenu, id(Command::Speak)) &&
                              !enabledItem(rootMenu, id(Command::IdleTime));
        DestroyMenu(rootMenu);
        require(readOnly && core.transient(), "external preview menu permissions");
        PromptTest test{app, folder, proof};
        test.examples(false);
        test.advance(180000);
        require(!app.prompt_.window() && !app.testSignals_.gates && !app.testSignals_.reads &&
                !app.testSignals_.readers && !app.speech_.active() && !app.safety_.active() &&
                !core.proactive().options, "external preview started monitoring");
    }
    const auto scenario = [&](const wchar_t* name, auto exercise, Time start = 0) {
        test::fixedProfile(core, root / (std::wstring(name) + L".sqlite3"));
        App app(core, assets, true);
        app.testCalendar_.unixMs += start;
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
    scenario(L"键盘回应", [](PromptTest& test) {
        test.enable();
        test.waitForDisplay();
        const auto reads = test.app.testSignals_.reads;
        test.key(Action::Accept, VK_RETURN);
        const auto reply = test.app.core_.proactive();
        require(reply.phase == PV_PRO_ANSWERED && !(reply.flags & PV_PRO_HELD) &&
                reply.remaining_ms == 6000, "keyboard response invented a pointer");
        test.advance(reply.remaining_ms);
        require(!test.app.prompt_.window() && test.app.testSignals_.reads == reads,
                "keyboard response did not expire cleanly");
    });
    scenario(L"撤下", [](PromptTest& test) { test.interruption(); });
    scenario(L"降级", [](PromptTest& test) { test.environment(); });
    scenario(L"撤权", [](PromptTest& test) { test.revoke(); });
    // The native store check independently requires this system component.
    // Keep the lock real, including when a second permission change fails.
    if (test::FixtureDatabase writer; writer.available()) {
        scenario(L"补存", [&](PromptTest& test) {
            auto& app = test.app;
            test.enable();
            test.waitForDisplay();
            const auto reads = app.testSignals_.reads;
            writer.open(root / L"补存.sqlite3");
            writer.run("CREATE TEMP TABLE original AS SELECT revision FROM pet_proactive;"
                       "CREATE TEMP TABLE verified(n INTEGER CHECK(n=1)); BEGIN IMMEDIATE;");
            test.advance(15000);
            const auto menu = app.menu();
            const bool notice = hasNotice(menu, L"记录待保存，暂不主动说话");
            DestroyMenu(menu);
            require(notice && !app.prompt_.window() && app.core_.proactive().missed == 1,
                    "missing pending receipt notice");
            for (const Time wait : {60000u, 120000u}) {
                const auto pending = app.core_.proactive();
                require((pending.flags & (PV_PRO_DIRTY | PV_PRO_SAMPLE)) == PV_PRO_DIRTY &&
                        pending.next_ms == wait && app.nextWake(app.now()) == wait,
                        "pending write lost its deadline");
                const auto gates = app.testSignals_.gates;
                test.advance(wait - 1);
                require(app.testSignals_.gates == gates, "early retry");
                if (wait == 120000) writer.run("ROLLBACK;");
                test.advance(1);
                require(!app.prompt_.window() && app.testSignals_.reads == reads &&
                        !(app.core_.proactive().flags & PV_PRO_SAMPLE), "retry sampled or replayed");
            }
            require(!(app.core_.proactive().flags & PV_PRO_DIRTY) && app.speech_.active(),
                    "successful retry did not rearm");
            writer.run("INSERT INTO verified SELECT count(*) FROM pet_proactive p, original o "
                       "WHERE p.revision=o.revision+1 AND p.missed=1 AND p.last_shown_ms=1704067380000;");
            writer.close();
        });
        scenario(L"设置写锁", [&](PromptTest& test) {
            auto& app = test.app;
            test.enable();
            writer.open(root / L"设置写锁.sqlite3");
            writer.run("BEGIN IMMEDIATE;");
            test.menu(Command::IdleTime);
            test.menu(Command::IdleTime);
            const auto pending = app.core_.proactive();
            const auto menu = app.menu();
            const bool notices = hasNotice(menu, L"未保存，未开启") &&
                                 hasNotice(menu, L"本次已停，设置待保存");
            DestroyMenu(menu);
            require(notices && pending.options == PV_PRO_ON &&
                    pending.saved_options == (PV_PRO_ON | PV_PRO_IDLE) &&
                    (pending.flags & PV_PRO_DIRTY), "new grant hidden by pending revocation");
            writer.run("ROLLBACK;");
            writer.close();
            test.advance(pending.next_ms);
            const auto saved = app.core_.proactive();
            require(saved.options == PV_PRO_ON && saved.saved_options == PV_PRO_ON &&
                    !(saved.flags & PV_PRO_DIRTY) && !app.testSignals_.reads,
                    "retry restored failed idle grant");
        });
        scenario(L"静音写锁", [&](PromptTest& test) {
            auto& app = test.app;
            const auto notices = [&](bool unmute, bool grant) {
                const auto menu = app.menu();
                const bool matches = hasNotice(menu, L"未保存，仍保持静音") == unmute &&
                                     hasNotice(menu, L"未保存，未开启") == grant;
                DestroyMenu(menu);
                require(matches, "wrong or stale muted setting notice");
            };
            test.menu(Command::Speak);
            test.menu(Command::Mute);
            writer.open(root / L"静音写锁.sqlite3");
            writer.run("BEGIN IMMEDIATE;");
            test.menu(Command::Mute);
            notices(true, false);
            test.menu(Command::IdleTime);
            notices(false, true);
            test.menu(Command::Mute);
            notices(true, false);
            writer.run("ROLLBACK;");
            writer.close();
            test.advance(180000);
            const auto muted = app.core_.proactive();
            require(muted.options == (PV_PRO_ON | PV_PRO_MUTED) && muted.options == muted.saved_options &&
                    !muted.next_ms && !app.testSignals_.reads, "unlock restored a failed permission");
            test.menu(Command::Mute);
            notices(false, false);
            const auto saved = app.core_.proactive();
            require(saved.options == PV_PRO_ON && saved.saved_options == PV_PRO_ON &&
                    !(saved.flags & PV_PRO_DIRTY), "explicit unmute did not persist");
        });
    }
    scenario(L"悬停离开", [](PromptTest& test) {
        auto& app = test.app;
        test.menu(Command::Speak);
        test.menu(Command::IdleTime);
        const auto point = MAKELPARAM(app.sprite_.width() / 2, app.sprite_.height() * 2 / 3);
        SendMessageW(app.pet_, WM_MOUSEMOVE, 0, point);
        require(app.hover_.inside() && !app.speech_.active(), "body hover retained speech timer");
        test.advance(180000);
        require(!app.prompt_.window() && !app.testSignals_.reads, "hover sampled idle");
        SendMessageW(app.pet_, WM_MOUSELEAVE, 0, 0);
        require(!app.hover_.inside() && app.speech_.active(), "leaving body did not rearm speech");
        for (int i = 0; i < 10 && !app.prompt_.window(); ++i)
            test.advance(app.speech_.remaining(app.now()));
        require(app.prompt_.visible() && app.testSignals_.reads >= 2, "no delivery after leaving body");
    });
    scenario(L"时钟", [](PromptTest& test) {
        auto& app = test.app;
        test.enable();
        test.waitForDisplay();
        const auto reads = app.testSignals_.reads;
        const auto stamp = app.testCalendar_;
        app.testCalendar_.unixMs = 999;
        SendMessageW(app.pet_, WM_TIMECHANGE, 0, 0);
        app.check();
        require(!app.prompt_.window() && !app.core_.proactive().missed &&
                !app.core_.proactive().next_ms, "invalid wall time did not invalidate speech");
        app.testCalendar_ = stamp;
        app.testCalendar_.unixMs -= 60000;
        SendMessageW(app.pet_, WM_TIMECHANGE, 0, 0);
        test.advance(59999);
        require(!app.prompt_.window() && app.testSignals_.reads == reads, "rollback sampled or replayed");
        app.testCalendar_ = stamp;
        SendMessageW(app.pet_, WM_TIMECHANGE, 0, 0);
        require(app.speech_.active(), "valid clock did not recover");
    });
    scenario(L"正常动效", [](PromptTest& test) {
        test.menu(Command::Speak);
        test.menu(Command::IdleTime);
        test.advance(180000);
        test.waitForDisplay();
        const auto& app = test.app;
        const auto before = app.frame_.clip;
        require(!app.frame_.reduced && app.prompt_.entry().kind == PV_PRO_ASK, "ordinary invitation");
        test.click(Action::Accept);
        const auto started = app.frame_.physical;
        require(app.frame_.clip != before && app.frame_.next_ms &&
                app.core_.proactive().phase == PV_PRO_ANSWERED, "ordinary reply first frame");
        test.advance(app.frame_.next_ms);
        require(app.frame_.physical != started && app.prompt_.visible(), "reply did not animate");
        test.click(Action::Close);
        require(!app.prompt_.window() && !app.core_.proactive().missed, "close kept an answer");
    });
    scenario(L"未上屏", [](PromptTest& test) {
        auto& app = test.app;
        test.enable();
        app.testSignals_.display = false;
        test.advance(180000);
        require(!app.core_.proactive().token && !app.prompt_.window() && app.testSignals_.reads == 2,
                "failed display left a ticket");
        const auto failed = app.now();
        app.testSignals_.display = true;
        test.waitForDisplay();
        require(app.now() - failed < 3600000 && !app.core_.proactive().missed,
                "failed display consumed a cooldown");
        const auto pose = app.frame_.clip;
        test.click(Action::Later);
        require(!app.prompt_.window() && !app.core_.proactive().missed && app.frame_.clip == pose,
                "later button played an action or retained a ticket");
    });
    for (const bool night : {false, true}) {
        scenario(night ? L"晚安截止" : L"日间截止", [night](PromptTest& test) {
            auto& app = test.app;
            test.menu(Command::Reduce);
            test.menu(Command::Speak);
            if (night) test.menu(Command::Goodnight);
            test.menu(Command::IdleTime);
            test.advance(180000);
            test.waitForDisplay();
            SendMessageW(test.child(Action::Body), WM_MOUSEMOVE, 0, MAKELPARAM(14, 14));
            const auto held = app.core_.proactive();
            require((held.flags & PV_PRO_HELD) && held.next_ms == 3000, "no held daypart deadline");
            test.advance(2999);
            require(app.prompt_.visible() && app.core_.proactive().remaining_ms == held.remaining_ms,
                    "daypart hold leaked time");
            test.advance(1);
            require(!app.prompt_.window() && !app.core_.proactive().missed && !app.safety_.active(),
                    "held prompt crossed a daypart");
        }, (night ? 15u : 13u) * 3600000 - 183000);
    }
    for (const bool preview : {false, true}) {
        scenario(preview ? L"示例中退出" : L"邀请中退出", [preview](PromptTest& test) {
            auto& app = test.app;
            if (preview) test.menu(Command::Examples);
            else {
                test.enable();
                test.waitForDisplay();
            }
            const auto popup = app.prompt_.window();
            const auto button = test.child(preview ? Action::Another : Action::Accept);
            require(popup && button, "missing popup before exit");
            SendMessageW(app.pet_, WM_CLOSE, 0, 0);
            require(!IsWindow(popup) && !IsWindow(button) && app.exitSaved_ &&
                    !app.timer_.active() && !app.speech_.active() && !app.safety_.active(),
                    "exit left a visible or timed prompt");
        });
    }
    core.open(root / L"邀请中退出.sqlite3");
    {
        App app(core, assets, true);
        app.testCalendar_.unixMs += 180000;
        app.start();
        PromptTest test{app, folder, proof};
        test.advance(180000);
        require(!app.prompt_.window() && !core.proactive().missed, "exit counted or replayed an invitation");
    }
    scenario(L"按下", [&](PromptTest& test) {
        test.enable();
        test.waitForDisplay();
        require(test.doubleClick() == firstReply && !test.app.core_.proactive().missed,
                "speech broke body press / double-click");
    });
    Calendar reopen{};
    // Fixed 09:00 UTC+8 start. Each display is selected by the real core
    // on its own deadline. Do not force a line or synthesize a receipt.
    scenario(L"冷却", [&](PromptTest& test) {
        test.sequence();
        reopen = test.app.testCalendar_;
    }, 3600000);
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
        test.directPat();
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
