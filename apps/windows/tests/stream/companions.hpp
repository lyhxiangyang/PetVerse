#pragma once

#include "fixtures.hpp"
#include <sqlite3.h>
#include <cstring>

namespace pv::test {

// Independent handles exercise the persisted epoch as well as the local
// binding guard. The bundled SQLite writer is not the Windows native gate.
inline void companionStream(const Pack& pack, const Pack& grid, const std::filesystem::path& input) {
    FixedProfile copy(input, "partners");
    const auto file = copy.path.string();
    auto* const model = pack.handle.get();
    void* refused = nullptr;
    check(pv_open_pack_ex(file.c_str(), grid.handle.get(), PV_OPEN_LOCAL, &refused) != PV_PACK_OK && !refused,
          "external manifest opened local storage");
    check(pv_open_pack_ex(file.c_str(), model, PV_OPEN_PREVIEW, &refused) != PV_PACK_OK && !refused,
          "preview opened file");

    using Handle = std::unique_ptr<void, decltype(&pv_close)>;
    const auto open = [&] {
        Handle handle{openSession(file, model), pv_close};
        syncLife(handle.get());
        pv_bounds(handle.get(), 0, 0, 1000, 720);
        return handle;
    };
    auto active = open();
    const auto first = epochOf(active.get());
    const auto identity = [&] {
        PvIdentity out{};
        check(!pv_identity(active.get(), &out), "missing identity");
        return out;
    };
    const auto state = [&] {
        PvProactiveState out{};
        check(!pv_proactive_state(active.get(), &out), "missing companion permissions");
        return out;
    };
    const auto frame = [&] {
        PvFrameEx out{};
        check(!pv_step_v2(active.get(), 0, &out) && Frame(out).valid(pack.info), "companion frame");
        return out;
    };
    const auto a = identity();
    check(!std::strcmp(a.pack_id, pack.text(PV_TEXT_ID, 0).c_str()) &&
          std::strcmp(a.pack_id, a.instance_id), "inconsistent pack and instance");
    check(!pv_command(active.get(), first, PV_CMD_PAUSE) && !pv_command(active.get(), first, PV_CMD_REDUCE) &&
          !pv_proactive_set(active.get(), first, PV_PRO_ON | PV_PRO_IDLE), "first profile defaults");
    const auto direct = frame();
    const auto pat = pv_probe_touch_v2(active.get(), &direct, .5, .25);
    check(pat && pv_commit_touch(active.get(), pat) == PV_EFFECT_HEART, "first direct touch");
    check(!pv_command(active.get(), first, PV_CMD_SIT), "first neutral pose");
    const auto life = snapshotOf(active.get());
    check(life.reward_left_ms == 5000 && life.calm_habit == 1, "first reward");
    sqlite3* raw = nullptr;
    check(sqlite3_open(file.c_str(), &raw) == SQLITE_OK, "companion writer");
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> writer(raw, sqlite3_close);
    const auto sql = [&](const char* statement) {
        check(sqlite3_exec(raw, statement, nullptr, nullptr, nullptr) == SQLITE_OK, "companion database assertion");
    };
    sql("BEGIN IMMEDIATE;");
    check(pv_rename(active.get(), first, "busy") == PV_STORE_BUSY &&
          pv_command(active.get(), first, PV_CMD_SIZE_104) == PV_STORE_BUSY && frame().base.size == 96 &&
          pv_adopt_new(active.get(), first, model, "busy") == PV_STORE_BUSY,
          "busy changed first profile");
    check(pv_proactive_set(active.get(), first, PV_PRO_ON) == PV_LIFE_STORAGE &&
          pv_proactive_set(active.get(), first, PV_PRO_ON | PV_PRO_NIGHT) == PV_LIFE_STORAGE &&
          state().options == PV_PRO_ON && state().saved_options == (PV_PRO_ON | PV_PRO_IDLE) &&
          pv_adopt_new(active.get(), first, model, "busy") == PV_LIFE_STORAGE && identity().epoch == first,
          "switch bypassed pending privacy restriction");
    sql("ROLLBACK;");
    check(!pv_proactive_set(active.get(), first, PV_PRO_ON) && state().saved_options == PV_PRO_ON,
          "failed to restore writer");
    auto stale = open();
    const auto before = frame();
    auto forged = before;
    ++forged.input_stamp;
    check(!pv_probe_touch_v2(active.get(), &forged, .5, .25) &&
          !pv_probe_intent(active.get(), &forged, PV_INTENT_PAT), "accepted forged stamp");
    const auto oldTicket = pv_probe_intent(active.get(), &before, PV_INTENT_PAT);
    check(oldTicket && !pv_adopt_new(active.get(), first, model, "小星团"), "same-name adoption");
    const auto b = identity();
    check(b.epoch != first && std::strcmp(b.instance_id, a.instance_id) && !std::strcmp(a.pack_id, b.pack_id) &&
          !frame().base.paused && !frame().base.reduced && !state().options &&
          !snapshotOf(active.get()).reward_left_ms, "inherited first profile");
    check(pv_rename(stale.get(), first, "stale") == PV_STALE_EPOCH &&
          pv_command(stale.get(), first, PV_CMD_SIZE_104) == PV_STALE_EPOCH, "other handle wrote stale profile");
    stale.reset();
    PvInstanceRow rows[2]{};
    uint32_t count = 0;
    check(pv_list_instances(active.get(), rows, 1, &count) == PV_BUFFER_TOO_SMALL && count == 2 &&
          !pv_list_instances(active.get(), rows, 2, &count) && count == 2 &&
          !std::strcmp(rows[0].nickname, rows[1].nickname) &&
          (rows[0].flags ^ rows[1].flags) == PV_INSTANCE_ACTIVE, "same-name roster");
    check(!pv_rename(active.get(), b.epoch, "第二位") && !pv_command(active.get(), b.epoch, PV_CMD_SIZE_104),
          "second changes");
    syncLife(active.get());
    check(!pv_select_instance(active.get(), b.epoch, model, a.instance_id), "switch to first");
    pv_bounds(active.get(), 0, 0, 1000, 720);
    const auto again = identity();
    check(again.epoch != first && !std::strcmp(again.instance_id, a.instance_id) &&
          !pv_command(active.get(), again.epoch, PV_CMD_SIT), "returned to first");
    const auto visible = frame();
    check(visible.physical == before.physical && visible.input_stamp != before.input_stamp &&
          !pv_probe_intent(active.get(), &before, PV_INTENT_PAT) &&
          !pv_probe_touch_v2(active.get(), &before, .5, .25) && pv_commit_touch(active.get(), oldTicket) < 0 &&
          pv_proactive_set(active.get(), first, 0) == PV_STALE_EPOCH && state().options == PV_PRO_ON,
          "old visual or permission crossed bindings");
    const auto restored = snapshotOf(active.get());
    check(restored.activity == life.activity && restored.curiosity == life.curiosity &&
          restored.reward_left_ms == 5000 && restored.calm_habit == 1 &&
          visible.base.size == 96 && visible.base.reduced && visible.base.paused, "first profile lost");
    syncLife(active.get());
    check(!pv_select_instance(active.get(), again.epoch, model, b.instance_id), "return to second");
    syncLife(active.get(), PV_HOST_EXIT);
    active.reset();
    active = open();
    check(!std::strcmp(identity().instance_id, b.instance_id) && frame().base.size == 104 &&
          !frame().base.paused && !state().options, "second did not reopen");
    syncLife(active.get(), 0, adoption + 35 * 60000);
    check(!pv_select_instance(active.get(), identity().epoch, model, a.instance_id) &&
          !snapshotOf(active.get()).reward_left_ms &&
          !(snapshotOf(active.get()).flags & (PV_LIFE_REUNION_ACTIVE | PV_LIFE_REUNION_PENDING)),
          "selection replayed reunion or froze cooldown");
    syncLife(active.get(), PV_HOST_EXIT, adoption + 35 * 60000);
    active.reset();
    sql("CREATE TEMP TABLE verified(n INTEGER CHECK(n=1));"
        "INSERT INTO verified SELECT count(*) FROM pragma_user_version WHERE user_version=5;"
        "INSERT INTO verified SELECT count(*)=2 AND count(DISTINCT instance_id)=2 AND count(DISTINCT pack_id)=1 "
        "FROM pet JOIN pack USING(pack_id) JOIN pet_life USING(instance_id) JOIN pet_desktop USING(instance_id) JOIN pet_proactive USING(instance_id);"
        "INSERT INTO verified SELECT count(*) FROM app_state s JOIN pet p ON s.active_instance_id=p.instance_id "
        "JOIN pet_proactive USING(instance_id) WHERE nickname='小星团' AND options=1;"
        "INSERT INTO verified SELECT count(*) FROM pet JOIN pet_proactive USING(instance_id) "
        "WHERE nickname='第二位' AND options=0;");
    std::cout << "PASS v5 same-name profiles, independent handles, busy writes, stale input and 35-minute switch\n";
}

} // namespace pv::test
