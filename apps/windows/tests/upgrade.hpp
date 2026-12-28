#pragma once

#include "../src/windows.hpp"
#include <fstream>

namespace pv::test {

inline void fixedProfile(Core& core, const fs::path& file) {
    const auto module = GetModuleHandleW(nullptr);
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(2), RT_RCDATA);
    require(resource && !fs::exists(file), "v2 test fixture");
    const auto data = LockResource(LoadResource(module, resource));
    const auto bytes = SizeofResource(module, resource);
    require(data && bytes, "empty fixture resource");
    std::ofstream out(file, std::ios::binary);
    out.write(static_cast<const char*>(data), bytes);
    out.close();
    require(out.good(), "write isolated fixture");
    core.open(file);
}

// Use Windows' SQLite only to construct and inspect a fictional old file.
// All migration, rename and reopen operations go through production Core.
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

inline bool upgrade(Core& core, const fs::path& file) {
    FixtureDatabase db;
    // A developer cross-test under Wine may lack the Windows 10 component.
    // Always record this separately. The Windows CI script requires it.
    if (!db.available()) return false;
    db.open(file);
    db.run("PRAGMA user_version=1;"
           "CREATE TABLE pet(slot INTEGER PRIMARY KEY CHECK(slot=1),pet_id TEXT UNIQUE,"
           "adopted_at INTEGER,seed INTEGER,nickname TEXT,mood INTEGER);"
           "INSERT INTO pet VALUES(1,'d78f859c-112c-4d78-89ee-bf4432da90c4',1234,-42,'小桂花',71);");
    db.run("BEGIN IMMEDIATE;");
    require(!core.tryOpen(file), "migration bypassed write lock");
    db.run("ROLLBACK; UPDATE pet SET mood=101;");
    require(!core.tryOpen(file), "damaged v1 migrated");
    db.run("CREATE TEMP TABLE verified(n INTEGER CHECK(n=1));"
           "INSERT INTO verified SELECT count(*) FROM pragma_user_version WHERE user_version=1;"
           "INSERT INTO verified SELECT count(*)=0 FROM pragma_table_info('pet') WHERE name='habit';"
           "INSERT INTO verified SELECT count(*)=0 FROM sqlite_master WHERE name='pet_life';"
           "UPDATE pet SET mood=71;");
    db.close();

    constexpr Calendar stamp{1704067200000LL, 480};
    const Monitor screen{nullptr, {0, 0, 1000, 720}, {96}, {0, 0, 1000, 760}};
    const auto start = [&] {
        core.open(file);
        require(core.sync(stamp, 0), "migration sync");
        core.bounds(screen);
        const auto life = core.life();
        require(life.days > 1 && !life.flags, "old adoption fabricated offline time");
    };
    const auto finish = [&] {
        require(core.sync(stamp, PV_HOST_EXIT), "migration flush");
        core.close();
    };
    start();
    const auto old = core.step();
    require(old.adopted && !old.paused && !old.reduced && old.size == 96 && old.mood == 71 &&
                core.name() == L"小桂花", "old adoption was not preserved");
    db.open(file);
    db.run("BEGIN IMMEDIATE;");
    require(!core.namePet(true, L"写入失败") && core.name() == L"小桂花", "failed rename changed profile");
    core.event(Command::Pat);
    const auto failed = core.life();
    require(core.step().has(PV_FLAG_PAT) && failed.mood == 71 && !failed.calm_habit &&
            !failed.reward_left_ms, "failed reward changed mood or cooldown");
    require(!core.sync(stamp, PV_HOST_ASLEEP) && !core.step().next_ms &&
            core.life().flags == (PV_LIFE_SILENT | PV_LIFE_SAVE_PENDING), "lock bypassed silence");
    db.run("ROLLBACK;");
    db.close();
    require(core.sync(stamp, PV_HOST_ASLEEP) && core.sync(stamp, 0) && !core.life().flags,
            "sleep checkpoint retry failed");
    require(core.namePet(true, L"桂花糖"), "rename after rollback");
    finish();
    for (int n = 0; n < 3; ++n) {
        start();
        require(core.name() == L"桂花糖" && core.step().mood == 71, "migrated profile reopen");
        finish();
    }
    db.open(file);
    db.run("CREATE TEMP TABLE verified(n INTEGER CHECK(n=1));"
           "INSERT INTO verified SELECT count(*) FROM pet WHERE slot=1 AND "
           "pet_id='d78f859c-112c-4d78-89ee-bf4432da90c4' AND adopted_at=1234 AND seed=-42 "
           "AND mood=71 AND habit=0 AND nickname='桂花糖' AND paused=0 AND reduced=0 AND size=96;"
           "INSERT INTO verified SELECT count(*) FROM pragma_user_version WHERE user_version=2;"
           "INSERT INTO verified SELECT count(*) FROM pet_life JOIN pet USING(pet_id) "
           "WHERE version=1 AND offset_min=480 AND away=1 AND reward_left_ms=0;"
           // A 0.6 writer only knows the main row. Its edits must survive two
           // opens and the new total habit must be absorbed just once.
           "UPDATE pet SET nickname='月桂', paused=1, reduced=1, size=104, mood=76, habit=1;");
    db.close();
    for (int n = 0; n < 2; ++n) {
        start();
        const auto restored = core.step();
        require(core.name() == L"月桂" && restored.size == 104 && restored.paused &&
                restored.reduced && restored.mood == 76 && core.life().calm_habit == 1 &&
                !core.life().play_habit, "old writer changes lost or double counted");
        finish();
    }
    db.open(file);
    db.run("UPDATE pet_life SET pet_id='00000000-0000-4000-8000-000000000000';");
    require(!core.tryOpen(file), "mismatched extension accepted");
    db.run("UPDATE pet_life SET pet_id=(SELECT pet_id FROM pet);"
           "PRAGMA ignore_check_constraints=ON; UPDATE pet_life SET energy=101;");
    require(!core.tryOpen(file), "damaged extension accepted");
    db.run("CREATE TEMP TABLE intact(n INTEGER CHECK(n=1));"
           "INSERT INTO intact SELECT count(*) FROM pet_life WHERE energy=101;"
           "INSERT INTO intact SELECT count(*) FROM pet WHERE mood=76 AND habit=1;"
           "UPDATE pet_life SET energy=75; PRAGMA ignore_check_constraints=OFF;");
    db.close();
    start();
    core.event(Command::Pat);
    require(core.step().mood == 81 && core.life().reward_left_ms == 5000, "post-repair reward");
    db.open(file);
    db.run("BEGIN IMMEDIATE;");
    require(!core.sync(stamp, PV_HOST_EXIT), "ignored exit write lock");
    db.run("ROLLBACK;");
    db.close();
    finish();
    start();
    core.event(Command::Pat);
    require(core.step().mood == 81 && core.life().calm_habit == 2 && core.life().reward_left_ms == 5000,
            "reopening bypassed cooldown");
    finish();
    return true;
}

} // namespace pv::test
