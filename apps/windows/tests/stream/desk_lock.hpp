#pragma once

#include "desk_single.hpp"
#include "../../src/exit_guard.hpp"
#include "../../src/journal_page.hpp"
#include <sqlite3.h>

namespace pv::test {

// Darwin test links the static core's SQLite. The Win32 controls run their
// own equivalent test only with the real system SQLite provider.
inline void deskLock(const Pack& pack, const std::filesystem::path& root) {
    using Record = DeskEvidence::Memory;
    constexpr auto initial = PV_DESK_DEFAULT, remember = initial | PV_DESK_MEMORY;
    constexpr auto both = remember | PV_DESK_SHARE;
    const auto file = root / "journal-busy.sqlite3";
    check(!std::filesystem::exists(file), "stale writer fixture");
    DeskEvidence proof;
    const auto verify = [&](auto body, Time elapsed) {
        DeskSingle session(pack, file, elapsed);
        DeskCase<DeskSingle> trial(session, 96, proof);
        sqlite3* raw = nullptr;
        const auto rc = sqlite3_open(file.string().c_str(), &raw);
        std::unique_ptr<sqlite3, decltype(&sqlite3_close)> connection(raw, sqlite3_close);
        check(rc == SQLITE_OK, "journal writer");
        const auto sql = [&](const char* command) {
            check(sqlite3_exec(raw, command, nullptr, nullptr, nullptr) == SQLITE_OK, "journal storage check");
        };
        sql("CREATE TEMP TABLE verified(n INTEGER CHECK(n=1))");
        body(trial, sql);
    };
    verify([&](auto& trial, auto sql) {
        check(!trial.edit(PV_DESK_SET, remember) && !trial.edit(PV_DESK_SET, both) &&
              !trial.edit(PV_DESK_CORRECT, PV_DESK_PLAY), "writer grants");
        trial.pat();
        trial.sample();
        PvDesktopInput old{};
        old.token = trial.talk();
        check(!trial.core.deskText(trial.epoch, old.token, PV_DESK_LINE).empty(), "missing displayed question");
        sql("BEGIN IMMEDIATE");
        check(trial.edit(PV_DESK_SET, remember) == PV_LIFE_STORAGE &&
              trial.observations() == Record{remember,1,0,PV_DESK_PLAY} && (trial.state().flags & PV_DESK_DIRTY) &&
              !trial.state().token && !(trial.state().flags & PV_DESK_CHOICES) &&
              trial.core.deskText(trial.epoch, old.token, PV_DESK_LINE).empty() &&
              trial.core.deskText(trial.epoch, old.token, PV_DESK_LABEL_A).empty() &&
              trial.host.issue(trial.core, trial.now, PV_DESK_FIRST, &old) == PV_PACK_REJECTED,
              "locked display revocation leaked question or old callback");
        check(!trial.core.sync({trial.noon + 1000,0}, 0) &&
              trial.edit(PV_DESK_SET, initial) == PV_LIFE_STORAGE &&
              trial.observations() == Record{initial,0,0,0} && !trial.state().preference &&
              (trial.state().flags & PV_DESK_DIRTY) && trial.edit(PV_DESK_SET, remember) == PV_LIFE_STORAGE &&
              trial.observations() == Record{initial,0,0,0}, "locked memory removal or unsafe regrant");
        sql("INSERT INTO verified SELECT options=63 AND calm=1 AND correction=2 FROM pet_desktop; ROLLBACK;");
        // No more sync. Abrupt close cannot turn a failed write into success.
    }, 0);
    verify([&](auto& trial, auto sql) {
        check(trial.observations() == Record{both,1,0,PV_DESK_PLAY}, "claimed unsaved removal was durable");
        sql("BEGIN IMMEDIATE");
        check(trial.host.issue(trial.core, trial.now, PV_DESK_FORGET) == PV_LIFE_STORAGE &&
              trial.observations() == Record{both,0,0,0} && (trial.state().flags & PV_DESK_DIRTY) &&
              trial.host.privacyPending(),
              "forget under lock should hide memory and preserve grants");
        sql("ROLLBACK");
        check(trial.host.syncAndRead(trial.core, {trial.noon+31000,0}, 0, trial.now), "forget retry");
        trial.step(0);
        check(!(trial.state().flags & PV_DESK_DIRTY) && !trial.host.privacyPending(), "dirty after retry");
        sql("INSERT INTO verified SELECT options=63 AND calm=0 AND play=0 AND correction=0 FROM pet_desktop");
        sql("BEGIN IMMEDIATE");
        check(trial.edit(PV_DESK_CORRECT, PV_DESK_CALM) == PV_LIFE_STORAGE && !trial.state().correction &&
              !trial.host.privacyPending(),
              "failed correction applied");
        check(trial.edit(PV_DESK_SET, initial) == PV_LIFE_STORAGE && (trial.state().flags & PV_DESK_DIRTY),
              "locked revocation not disclosed");
        sql("ROLLBACK");
        check(trial.core.sync({trial.noon+32000,0}, PV_HOST_EXIT), "exit retry");
    }, 30000);
    verify([&](auto& trial, auto sql) {
        check(trial.observations() == Record{initial,0,0,0} && !(trial.state().flags & PV_DESK_DIRTY),
              "exit retry not durable");
        sql("BEGIN IMMEDIATE");
        check(trial.edit(PV_DESK_SET, remember) == PV_LIFE_STORAGE &&
              trial.observations() == Record{initial,0,0,0} && !trial.host.privacyPending(), "failed grant took effect");
        sql("ROLLBACK");
    }, 60000);
    check(std::filesystem::remove(file), "writer cleanup");
    for (const bool leave : {false,true}) {
        verify([&](auto& trial, auto sql) {
            ExitGuard guard;
            int prompts = 0, syncs = 0, exits = 0;
            const auto unexpected = [] { throw std::runtime_error("unexpected exit work"); return 0; };
            check(guard.allow(true, false, unexpected, unexpected), "ordinary exit");
            check(!trial.edit(PV_DESK_SET, remember) && !trial.edit(PV_DESK_SET, both) &&
                  !trial.edit(PV_DESK_CORRECT, PV_DESK_PLAY), "exit grants");
            trial.pat();
            sql("BEGIN IMMEDIATE");
            check(trial.edit(PV_DESK_SET, initial) == PV_LIFE_STORAGE, "exit revoke");
            trial.reset(); // panel closed, state is read again at menu entry
            check(trial.host.privacyPending() && guard.allow(false, true, unexpected, unexpected),
                  "noninteractive exit should not ask");
            const auto retry = [&] {
                ++syncs;
                const bool saved = trial.host.syncAndRead(trial.core, {trial.noon + 2000,0}, 0, trial.now);
                trial.step(0);
                check(saved != trial.host.privacyPending(), "live save disagreed with readback");
                return !trial.host.privacyPending();
            };
            const auto ask = [&] {
                ++prompts;
                check(!guard.allow(true,true,unexpected,unexpected), "nested confirmation");
                return leave ? ExitGuard::leaveId : 2; // IDCANCEL: default, X or Esc
            };
            const bool allowed = guard.allow(true, trial.host.privacyPending(), retry, ask);
            check(allowed == leave && prompts == 1 && syncs == 1 && !exits &&
                  trial.observations() == Record{initial,0,0,0} && trial.host.privacyPending(), "exit decision");
            if (!allowed) {
                trial.pat(); // still live and still opted out
                check(trial.observations() == Record{initial,0,0,0}, "cancel restored memory");
                sql("ROLLBACK");
                check(guard.allow(true, trial.host.privacyPending(), retry, unexpected) &&
                      !trial.host.privacyPending() && syncs == 2, "unlocked retry prompted");
            }
            ++exits;
            const bool saved = trial.core.sync({trial.noon + 3000,0}, PV_HOST_EXIT);
            check(exits == 1 && saved != leave, "exit checkpoint");
            if (leave) {
                trial.core.session.reset(); // keep writer held until after the session is gone
                sql("ROLLBACK");
            }
            std::cout << "exit leave=" << leave << " prompts=" << prompts << " live_sync=" << syncs
                      << " EXIT=" << exits << " saved=" << saved << '\n';
        },0);
        verify([&](auto& trial, auto) {
            check(trial.observations() == (leave ? Record{both,1,0,PV_DESK_PLAY} : Record{initial,0,0,0}) &&
                  !trial.host.privacyPending(), "exit persisted state");
            std::cout << "exit reopen options=" << trial.state().options << " calm=" << trial.state().calm
                      << " correction=" << trial.state().correction << '\n';
        },30000);
        check(std::filesystem::remove(file), "exit fixture cleanup");
    }
    for (const bool corrected : {false,true}) {
        verify([&](auto& trial, auto sql) {
            check(!trial.edit(PV_DESK_SET, remember) && !trial.edit(PV_DESK_SET, both), "gift grants");
            if (corrected) check(!trial.edit(PV_DESK_CORRECT, PV_DESK_PLAY), "gift correction");
            trial.depart();
            trial.advance(11999);
            sql("BEGIN IMMEDIATE");
            trial.tick(1);
            trial.reset();
            const auto due = PV_DESK_PENDING | PV_DESK_DIRTY;
            check((trial.state().flags & due) == due && !trial.host.privacyPending(), "gift is not a revocation");
            ExitGuard gate;
            int prompts = 0;
            const auto retry = [&] {
                trial.host.syncAndRead(trial.core, {trial.noon + 12000,0}, 0, trial.now);
                return trial.host.enabled() && !trial.host.privacyPending();
            };
            const auto request = [&] {
                return gate.allow(true, trial.host.privacyPending(), retry, [&] { ++prompts; return 0; });
            };
            check(request() && !prompts, "unrelated dirty exit warning");
            const auto forget = [&] { return trial.host.issue(trial.core, trial.now, PV_DESK_FORGET); };
            const auto before = trial.state();
            const int first = forget();
            check(first == (corrected ? PV_LIFE_STORAGE : PV_PACK_OK) &&
                  !trial.state().correction && trial.host.privacyPending() == corrected,
                  "empty forget or correction removal misclassified");
            if (!corrected) {
                check(!std::memcmp(&before, &trial.state(), sizeof(before)), "empty forget changed state");
                check(request() && !prompts && trial.edit(PV_DESK_SET, remember) == PV_LIFE_STORAGE,
                      "empty record caused an exit warning");
            }
            const int repeated = forget();
            check(repeated == PV_LIFE_STORAGE && trial.host.privacyPending() &&
                  !request() && prompts == 1, "no-op cancelled an earlier privacy operation");
            const auto busy = pv_life_sync(trial.core.ctx(), trial.noon + 12000, 0, 0);
            check(busy == PV_LIFE_STORAGE, "busy sync appeared durable");
            sql("ROLLBACK");
            check(request() && prompts == 1 && !trial.host.privacyPending() &&
                  (trial.state().flags & due) == due, "pending gift misreported as unsaved privacy");
            sql(corrected ? "INSERT INTO verified SELECT options=63 AND correction=0 FROM pet_desktop" :
                            "INSERT INTO verified SELECT options=31 AND correction=0 FROM pet_desktop");
            std::cout << "gift busy corrected=" << corrected << " first=" << first << " repeated=" << repeated
                      << " raw life_sync busy=" << busy << " raw success=" << trial.core.lastSync
                      << " host_success=" << (trial.core.lastSync == PV_PACK_OK)
                      << " prompts=" << prompts << " synced options=" << trial.state().options
                      << " flags=" << trial.state().flags << " privacy=" << trial.host.privacyPending() << '\n';
        },0);
        verify([&](auto& trial, auto) {
            check(trial.observations() == Record{corrected ? both : remember,0,0,0} &&
                  !trial.host.privacyPending(), "gift conflict lost saved privacy on reopen");
            std::cout << "gift reopen options=" << trial.state().options
                      << " correction=" << trial.state().correction << '\n';
        },30000);
        check(std::filesystem::remove(file), "gift lock cleanup");
    }
    verify([&](auto& trial, auto sql) {
        check(!trial.edit(PV_DESK_SET, remember) && !trial.edit(PV_DESK_SET, both) &&
              !trial.edit(PV_DESK_CORRECT, PV_DESK_PLAY), "anniversary permission");
        const Calendar daySeven{trial.noon + 6 * 86400000LL,0};
        check(trial.core.sync({trial.noon,0}, PV_HOST_ASLEEP) &&
              trial.core.sync(daySeven,0), "advance to anniversary");
        for (int i = 0; i < 1200 && trial.state().phase != PV_DESK_ANNIVERSARY; ++i) trial.tick(100);
        check(trial.state().phase == PV_DESK_ANNIVERSARY, "no anniversary");
        trial.reset();
        check(!trial.edit(PV_DESK_CORRECT, PV_DESK_AUTO) && trial.observations() == Record{both,0,0,0} &&
              !(trial.state().flags & PV_DESK_DIRTY), "anniversary was not the only record");
        const auto page = journalPage(true, trial.state());
        check(page == JournalPage::Memory && journalAllows(page, Command::Forget, trial.state(), false) &&
              journalAllows(page, Command::Automatic, trial.state(), true), "cannot clear anniversary from memory");
        sql("BEGIN IMMEDIATE; INSERT INTO verified SELECT anniversary=7 AND calm=0 AND play=0 AND correction=0 FROM pet_desktop");
        const auto rc = trial.host.issue(trial.core,trial.now,PV_DESK_FORGET);
        check(rc == PV_LIFE_STORAGE && trial.host.privacyPending() &&
              (trial.state().flags & PV_DESK_DIRTY) && trial.observations() == Record{both,0,0,0},
              "unreported anniversary deletion");
        ExitGuard gate;
        int prompts = 0;
        const auto request = [&] {
            return gate.allow(true, trial.host.privacyPending(), [&] {
                trial.host.syncAndRead(trial.core,daySeven,0,trial.now);
                return trial.host.enabled() && !trial.host.privacyPending();
            }, [&] { ++prompts; return 0; });
        };
        check(!request() && trial.core.lastSync == PV_LIFE_STORAGE && trial.host.privacyPending() &&
              prompts == 1, "anniversary did not protect exit");
        std::cout << "anniversary=7 counters=0/0 correction=0 FORGET=" << rc << " retry=" << trial.core.lastSync
                  << " pending=" << trial.host.privacyPending() << " prompts=" << prompts << '\n';
        sql("ROLLBACK");
        check(request() && !trial.core.lastSync && !trial.host.privacyPending() && prompts == 1 &&
              trial.observations() == Record{both,0,0,0}, "anniversary did not recover");
        sql("INSERT INTO verified SELECT anniversary=0 AND options=63 FROM pet_desktop");
        std::cout << "anniversary=0 sync=" << trial.core.lastSync << " pending=" << trial.host.privacyPending()
                  << " options=" << trial.state().options << '\n';
    },0);
    verify([&](auto& trial, auto sql) {
        check(trial.observations() == Record{both,0,0,0} && !trial.host.privacyPending(), "anniversary reopen");
        sql("INSERT INTO verified SELECT anniversary=0 AND options=63 FROM pet_desktop");
    },6 * 86400000u + 30000u);
    check(std::filesystem::remove(file), "anniversary cleanup");
    ExitGuard guard;
    const auto retry = [] { return false; };
    check(!guard.allow(true,true,retry,[&] {
        guard.session(true);
        guard.session(false);
        return ExitGuard::leaveId;
    }) && !guard.allow(true,true,retry,[] { return 0; }), "shutdown interrupt or dialog failure");
    check(std::wstring(ExitGuard::warning) == L"这次更改还没保存。现在退出，重开时可能恢复之前的记忆和授权。" &&
          std::wstring(ExitGuard::stay) == L"暂不退出" && std::wstring(ExitGuard::leave) == L"仍然退出",
          "privacy exit labels");
    std::cout << "PASS writer busy: line withdrawn, old choice rejected, dirty vs durable, crash, "
                 "forget, grant/correction refusal, sync and EXIT recovery\n";
}

} // namespace pv::test
