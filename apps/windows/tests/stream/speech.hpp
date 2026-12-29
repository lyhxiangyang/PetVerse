#pragma once

#include "fixtures.hpp"
#include "../../src/proactive.hpp"
#include <sqlite3.h>

namespace pv::test {

// Only the off-Windows staticlib test uses the bundled SQLite symbols.
// Lock a fresh fictional profile across the actual acknowledgement.
inline void retrySpeech(const Pack& pack, const std::filesystem::path& input) {
    for (const bool expiry : {false, true}) {
        FixedProfile fixed(input, expiry ? "expiry" : "shown");
        std::unique_ptr<void, decltype(&pv_close)> ctx{
            openSession(fixed.path.string().c_str(), pack.handle.get()), pv_close};
        check(ctx != nullptr, "speech fixture");
        sqlite3* db = nullptr;
        const int opened = sqlite3_open(fixed.path.string().c_str(), &db);
        std::unique_ptr<sqlite3, decltype(&sqlite3_close)> writer(db, sqlite3_close);
        check(opened == SQLITE_OK, "second connection to speech fixture");
        const auto sql = [&](const char* statement) {
            check(sqlite3_exec(db, statement, nullptr, nullptr, nullptr) == SQLITE_OK, "speech lock or record");
        };

        std::int64_t clock = adoption;
        syncLife(ctx.get());
        pv_bounds(ctx.get(), 0, 0, 1000, 720);
        pv_command(ctx.get(), epochOf(ctx.get()), id(Command::Reduce));
        check(!pv_proactive_set(ctx.get(), epochOf(ctx.get()), PV_PRO_ON | PV_PRO_IDLE), "speech permissions");
        PvProactiveState state{};
        unsigned reads = 0;
        const auto refresh = [&] {
            check(!pv_proactive_state(ctx.get(), &state), "speech state");
        };
        const auto tick = [&](Time delta) {
            PvFrameEx frame{};
            check(!pv_step_v2(ctx.get(), delta, &frame), "speech frame");
            clock += delta;
            refresh();
        };
        const auto send = [&](unsigned op, int expected = PV_PACK_OK) {
            syncLife(ctx.get(), 0, clock);
            refresh();
            constexpr auto gate = PV_PRO_UNAVAILABLE;
            unsigned flags = PV_PRO_READY, idle = PV_PRO_NO_SAMPLE;
            if (op >= PV_PRO_SHOWN) flags |= PV_PRO_VISIBLE;
            if (op > PV_PRO_SHOWN) flags |= PV_PRO_CONTINUOUS;
            if (needsIdle(state, op, gate)) {
                ++reads;
                idle = idleBand(90000, 50000);
            }
            const PvProactiveInput event{state.token, op, gate, flags, 0, idle, 0};
            check(pv_proactive_event(ctx.get(), &event, &state) == expected, "speech receipt");
            if (expected) refresh();
        };
        tick(0);
        send(PV_PRO_ENV);
        check(state.next_ms == 180000, "initial speech deadline");
        tick(state.next_ms);
        send(speechWake(state, false));
        check(state.phase == PV_PRO_PREPARED && state.kind == PV_PRO_ASK, "real scheduled invitation");
        send(PV_PRO_VERIFY);
        check(state.phase == PV_PRO_VERIFIED && reads == 2, "real positive idle samples");
        if (expiry) {
            send(PV_PRO_SHOWN);
            check(state.remaining_ms == 15000, "invitation duration");
            tick(state.remaining_ms);
        }

        sql("CREATE TEMP TABLE original AS SELECT revision FROM pet_proactive;"
            "CREATE TEMP TABLE verified(n INTEGER CHECK(n=1)); BEGIN IMMEDIATE;");
        send(expiry ? PV_PRO_EXPIRE : PV_PRO_SHOWN, PV_LIFE_STORAGE);
        for (const Time wait : {60000u, 120000u}) {
            check(!state.token && state.next_ms == wait &&
                  (state.flags & (PV_PRO_DIRTY | PV_PRO_SAMPLE)) == PV_PRO_DIRTY, "speech retry backoff");
            tick(wait - 1);
            check(state.next_ms == 1 && reads == 2, "early persistence wake");
            if (wait == 120000) sql("ROLLBACK;");
            tick(1);
            const auto op = speechWake(state, false);
            check(op == PV_PRO_ENV, "persistence wake did not select ENV");
            send(op);
            check(!state.token && !(state.flags & PV_PRO_SAMPLE) && reads == 2, "retry sampled or replayed");
        }
        check(!(state.flags & PV_PRO_DIRTY) && state.missed == unsigned(expiry), "persistence retry failed");
        send(PV_PRO_ENV);
        sql("INSERT INTO verified SELECT count(*) FROM pet_proactive p, original o "
            "WHERE p.revision=o.revision+1 AND p.last_shown_ms=1704067380000;");
        sql(expiry ? "INSERT INTO verified SELECT count(*) FROM pet_proactive WHERE missed=1;"
                   : "INSERT INTO verified SELECT count(*) FROM pet_proactive WHERE missed=0;");
        if (!expiry) {
            const auto change = [&](Command command, unsigned requested, int expected) {
                const int result = pv_proactive_set(ctx.get(), epochOf(ctx.get()), requested);
                check(result == expected, "muted permission write");
                refresh();
                const auto notice = speechSaveFailure(command, result == PV_PACK_OK, requested, state.options);
                return std::wstring(notice ? notice : L"");
            };
            constexpr auto muted = PV_PRO_ON | PV_PRO_MUTED;
            check(change(Command::Mute, muted | PV_PRO_IDLE, PV_PACK_OK).empty(), "initial mute");
            sql("BEGIN IMMEDIATE;");
            check(change(Command::IdleTime, muted, PV_LIFE_STORAGE).empty() && speechPending(state),
                  "pending idle revocation");
            check(change(Command::Goodnight, muted | PV_PRO_NIGHT, PV_LIFE_STORAGE) == L"未保存，未开启" &&
                  change(Command::Mute, PV_PRO_ON, PV_LIFE_STORAGE) == L"未保存，仍保持静音" &&
                  state.options == muted && !state.next_ms && speechPending(state),
                  "failed grant or unmute lost pending notice");
            sql("ROLLBACK;");
            syncLife(ctx.get(), 0, clock);
            refresh();
            check(state.options == muted && !state.next_ms, "silent grant after unlock");
            check(change(Command::Mute, PV_PRO_ON, PV_PACK_OK).empty() && !speechPending(state) &&
                  state.options == PV_PRO_ON && state.saved_options == PV_PRO_ON, "stale unmute notice");
            std::cout << "PASS muted write lock, distinct notices, pending revocation and explicit retry\n";
        }
        syncLife(ctx.get(), PV_HOST_EXIT, clock);
        std::cout << "PASS " << (expiry ? "EXPIRE" : "SHOWN")
                  << " write lock, 60/120 s deadlines, one persisted revision, "
                  << reads << " initial samples, zero on retry and unlock\n";
    }
}

} // namespace pv::test
