#pragma once

#include "desk_single.hpp"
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
              trial.observations() == Record{both,0,0,0} && (trial.state().flags & PV_DESK_DIRTY),
              "forget under lock should hide memory and preserve grants");
        sql("ROLLBACK");
        check(trial.core.sync({trial.noon+31000,0}, 0), "forget retry");
        trial.step(0);
        check(!(trial.state().flags & PV_DESK_DIRTY), "dirty after retry");
        sql("INSERT INTO verified SELECT options=63 AND calm=0 AND play=0 AND correction=0 FROM pet_desktop");
        sql("BEGIN IMMEDIATE");
        check(trial.edit(PV_DESK_CORRECT, PV_DESK_CALM) == PV_LIFE_STORAGE && !trial.state().correction,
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
              trial.observations() == Record{initial,0,0,0}, "failed grant took effect");
        sql("ROLLBACK");
    }, 60000);
    check(std::filesystem::remove(file), "writer cleanup");
    std::cout << "PASS writer busy: line withdrawn, old choice rejected, dirty vs durable, crash, "
                 "forget, grant/correction refusal, sync and EXIT recovery\n";
}

} // namespace pv::test
