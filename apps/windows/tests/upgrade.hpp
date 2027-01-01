#pragma once

#include "../src/windows.hpp"
#include <fstream>

namespace pv::test {

inline void fixedProfile(Core& core, const fs::path& file, WORD fixture = 2) {
    const auto module = GetModuleHandleW(nullptr);
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(fixture), RT_RCDATA);
    require(resource && !fs::exists(file), "v5 test fixture");
    const auto data = LockResource(LoadResource(module, resource));
    const auto bytes = SizeofResource(module, resource);
    require(data && bytes, "empty fixture resource");
    std::ofstream out(file, std::ios::binary);
    out.write(static_cast<const char*>(data), bytes);
    out.close();
    require(out.good(), "write isolated fixture");
    core.open(file, fixture == 2 ? PV_OPEN_LOCAL : PV_OPEN_SINGLE);
}

// The system connection only accesses fictional files under Profiles.
// No fallback provider: absent winsqlite3 is an explicit failed native gate.
class FixtureDatabase {
    using Callback = int (*)(void*, int, char**, char**);
    using Open = int (*)(const char*, void**);
    using Execute = int (*)(void*, const char*, Callback, void*, char**);
    using Close = int (*)(void*);
    HMODULE module_ = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    void* db_ = nullptr;

    template<class Fn>
    Fn resolve(const char* name) const {
        const auto proc = module_ ? GetProcAddress(module_, name) : nullptr;
        Fn fn = nullptr;
        static_assert(sizeof(proc) == sizeof(fn));
        std::memcpy(&fn, &proc, sizeof(fn));
        return fn;
    }

public:
    FixtureDatabase() = default;
    FixtureDatabase(const FixtureDatabase&) = delete;
    FixtureDatabase& operator=(const FixtureDatabase&) = delete;
    ~FixtureDatabase() {
        if (db_) resolve<Close>("sqlite3_close")(db_);
        if (module_) FreeLibrary(module_);
    }
    bool available() const {
        return resolve<Open>("sqlite3_open") && resolve<Close>("sqlite3_close") &&
               resolve<Execute>("sqlite3_exec");
    }
    void open(const fs::path& file) {
        require(resolve<Open>("sqlite3_open")(utf8(file.wstring()).c_str(), &db_) == 0,
                "test fixture creation");
    }
    void run(const char* sql) const {
        require(resolve<Execute>("sqlite3_exec")(db_, sql, nullptr, nullptr, nullptr) == 0,
                "test fixture SQL");
    }
    void close() {
        require(resolve<Close>("sqlite3_close")(db_) == 0, "test fixture close");
        db_ = nullptr;
    }
};

inline bool nativeStore(Core& core, const fs::path& root) {
    FixtureDatabase db;
    if (!db.available()) return false;
    constexpr Calendar stamp{1704067200000LL, 480};
    const Monitor screen{nullptr, {0, 0, 1000, 720}, {96}, {0, 0, 1000, 760}};
    const auto old = root / L"old.sqlite3";
    db.open(old);
    db.run("PRAGMA user_version=2; CREATE TABLE pet(slot INTEGER PRIMARY KEY,nickname TEXT);"
           "INSERT INTO pet VALUES(1,'原档');");
    require(core.openStatus(old) == PV_STORE_VERSION, "legacy database accepted");
    db.run("CREATE TEMP TABLE verified(n INTEGER CHECK(n=1));"
           "INSERT INTO verified SELECT count(*) FROM pragma_user_version WHERE user_version=2;"
           "INSERT INTO verified SELECT count(*) FROM pet WHERE slot=1 AND nickname='原档';"
           "INSERT INTO verified SELECT count(*)=0 FROM sqlite_master WHERE name='pet_life';");
    db.close();

    const auto file = root / L"v5.sqlite3";
    const auto start = [&] {
        core.open(file);
        require(core.sync(stamp, 0), "store sync");
        core.bounds(screen);
    };
    const auto finish = [&] {
        require(core.sync(stamp, PV_HOST_EXIT), "store flush");
        core.close();
    };
    start();
    require(!core.namePet(0, false, L"合成甲"), "create v5 profile");
    const auto first = core.identity();
    require(!core.another(first.epoch, L"合成乙"), "second v5 profile");
    const auto other = core.identity();
    require(core.sync(stamp, 0) && core.life().days == 1, "new profile day");
    require(!core.select(other.epoch, first.instance_id), "activate first");
    finish();
    db.open(file);
    db.run("CREATE TEMP TABLE verified(n INTEGER CHECK(n=1));"
           "INSERT INTO verified SELECT count(*) FROM pragma_user_version WHERE user_version=5;"
           "INSERT INTO verified SELECT count(*)=28 FROM pragma_table_info('pet_life');"
           "INSERT INTO verified SELECT count(*)=2 AND count(DISTINCT instance_id)=2 "
           "AND count(DISTINCT pack_id)=1 FROM pet JOIN pack USING(pack_id) "
           "JOIN pet_life USING(instance_id) JOIN pet_desktop USING(instance_id) JOIN pet_proactive USING(instance_id) WHERE trait_version=1;"
           "INSERT INTO verified SELECT count(*) FROM app_state s JOIN pet p "
           "ON p.instance_id=s.active_instance_id WHERE p.nickname='合成甲' AND s.epoch>0;"
           "UPDATE pet SET seed=19,mood=71 WHERE nickname='合成甲';"
           "UPDATE pet_life SET rng_state=19 WHERE instance_id=(SELECT active_instance_id FROM app_state);");
    db.close();
    start();
    const auto epoch = core.identity().epoch;
    const auto traits = core.life();
    require(core.name() == L"合成甲" && traits.mood == 71 &&
            !core.configureSpeech(epoch, PV_PRO_ON | PV_PRO_IDLE), "real v5 permission");
    db.open(file);
    db.run("BEGIN IMMEDIATE;");
    require(core.namePet(epoch, true, L"不应保存") == PV_STORE_BUSY && core.name() == L"合成甲" &&
            core.event(epoch, Command::Large) == PV_STORE_BUSY && core.step().size == 96 &&
            core.select(epoch, other.instance_id) == PV_STORE_BUSY && core.identity().epoch == epoch,
            "rename, preference or switch bypassed write lock");
    const auto pat = [&] {
        const auto ticket = core.probe(core.step(), {48, 24}, 96);
        require(ticket && core.commit(ticket) == PV_EFFECT_HEART, "direct pat through displayed frame");
    };
    pat();
    const auto failed = core.life();
    require(core.step().has(PV_FLAG_PAT) && failed.mood == 71 && !failed.calm_habit &&
            !failed.reward_left_ms, "failed reward changed mood or cooldown");
    require(core.configureSpeech(epoch, 0) == PV_LIFE_STORAGE &&
            core.configureSpeech(epoch, PV_PRO_ON) != PV_PACK_OK &&
            !core.proactive().options && (core.proactive().flags & PV_PRO_DIRTY),
            "locked revocation or rejected grant");
    require(core.select(epoch, other.instance_id) == PV_LIFE_STORAGE &&
            core.another(epoch, L"未保存") == PV_LIFE_STORAGE &&
            core.identity().epoch == epoch && core.name() == L"合成甲", "locked switch committed");
    require(!core.sync(stamp, PV_HOST_ASLEEP) && !core.step().next_ms &&
            core.life().flags == (PV_LIFE_SILENT | PV_LIFE_SAVE_PENDING), "lock bypassed silence");
    db.run("ROLLBACK;");
    db.close();
    require(core.sync(stamp, PV_HOST_ASLEEP) && core.sync(stamp, 0) && !core.life().flags,
            "sleep checkpoint retry failed");
    require(!core.namePet(epoch, true, L"合成改名") && !core.select(epoch, other.instance_id) &&
            !core.proactive().options && core.name() == L"合成乙", "switch after unlock");
    require(core.sync(stamp, 0) && !core.select(core.identity().epoch, first.instance_id) &&
            !core.proactive().options && !core.proactive().saved_options, "unlocked revoke not saved");
    finish();
    for (int n = 0; n < 3; ++n) {
        start();
        require(core.name() == L"合成改名" && core.step().mood == 71 &&
                core.life().activity == traits.activity && core.life().curiosity == traits.curiosity,
                "reopened temperament or name changed");
        finish();
    }
    db.open(file);
    db.run("CREATE TEMP TABLE verified(n INTEGER CHECK(n=1));"
           "INSERT INTO verified SELECT count(*) FROM pet JOIN pet_life USING(instance_id) "
           "JOIN pet_proactive USING(instance_id) WHERE seed=19 AND trait_version=1 AND mood=71 "
           "AND habit=0 AND away=1 AND offset_min=480 AND reward_left_ms=0 AND options=0;"
           "INSERT INTO verified SELECT count(*) FROM pet JOIN pet_proactive USING(instance_id) "
           "WHERE nickname='合成乙' AND mood=65 AND habit=0 AND revision=0 AND options=0;"
           "PRAGMA foreign_keys=OFF;"
           "UPDATE pet_life SET instance_id='00000000-0000-4000-8000-000000000000' "
           "WHERE instance_id=(SELECT active_instance_id FROM app_state);");
    require(core.openStatus(file) != PV_PACK_OK, "mismatched life accepted");
    db.run("UPDATE pet_life SET instance_id=(SELECT active_instance_id FROM app_state) "
           "WHERE instance_id='00000000-0000-4000-8000-000000000000';"
           "PRAGMA ignore_check_constraints=ON; UPDATE pet_life SET energy=101 "
           "WHERE instance_id=(SELECT active_instance_id FROM app_state);");
    require(core.openStatus(file) != PV_PACK_OK, "damaged life accepted");
    db.run("INSERT INTO verified SELECT count(*) FROM pet_life WHERE energy=101;"
           "INSERT INTO verified SELECT count(*) FROM pet WHERE mood=71 AND habit=0;"
           "UPDATE pet_life SET energy=75 WHERE energy=101; PRAGMA ignore_check_constraints=OFF;");
    db.close();
    start();
    pat();
    require(core.step().mood == 76 && core.life().reward_left_ms == 5000, "post-repair reward");
    db.open(file);
    db.run("BEGIN IMMEDIATE;");
    require(!core.sync(stamp, PV_HOST_EXIT), "ignored exit write lock");
    db.run("ROLLBACK;");
    db.close();
    finish();
    start();
    pat();
    require(core.step().mood == 76 && core.life().calm_habit == 1 && core.life().reward_left_ms == 5000,
            "reopening bypassed cooldown");
    finish();
    return true;
}

} // namespace pv::test
