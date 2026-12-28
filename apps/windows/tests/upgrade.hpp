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
    db.close();

    core.open(file);
    const auto old = core.step();
    require(old.adopted && !old.paused && !old.reduced && old.size == 96 && old.mood == 71 &&
                core.name() == L"小桂花", "old adoption was not preserved");
    db.open(file);
    db.run("BEGIN IMMEDIATE;");
    require(!core.namePet(true, L"写入失败") && core.name() == L"小桂花", "failed rename changed profile");
    db.run("ROLLBACK;");
    db.close();
    require(core.namePet(true, L"桂花糖"), "rename after rollback");
    core.close();
    for (int n = 0; n < 3; ++n) {
        core.open(file);
        require(core.name() == L"桂花糖" && core.step().mood == 71, "migrated profile reopen");
        core.close();
    }
    db.open(file);
    db.run("CREATE TEMP TABLE verified(n INTEGER CHECK(n=1));"
           "INSERT INTO verified SELECT count(*) FROM pet WHERE slot=1 AND "
           "pet_id='d78f859c-112c-4d78-89ee-bf4432da90c4' AND adopted_at=1234 AND seed=-42 "
           "AND mood=71 AND habit=0 AND nickname='桂花糖' AND paused=0 AND reduced=0 AND size=96;"
           "INSERT INTO verified SELECT count(*) FROM pragma_user_version WHERE user_version=2;");
    return true;
}

} // namespace pv::test
