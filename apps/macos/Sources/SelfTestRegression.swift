import AppKit
import SQLite3

extension SelfTest {
    /// A private fixture with the original v1 columns. Exercise migration and
    /// a busy writer with the same database path handed to the pack engine.
    func testMigration(in temp: URL) throws {
        let file = temp.appendingPathComponent("模拟旧档.sqlite3")
        var database: OpaquePointer?
        guard sqlite3_open(file.path, &database) == SQLITE_OK, let db = database else {
            sqlite3_close(database)
            throw PetError.test("无法创建旧版档案夹具")
        }
        defer { sqlite3_close(db) }
        func execute(_ sql: String) throws {
            try expect(sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK, "旧档夹具写入失败")
        }
        try execute("""
            CREATE TABLE pet(slot INTEGER PRIMARY KEY, pet_id TEXT, adopted_at INTEGER,
                             seed INTEGER, nickname TEXT, mood INTEGER) STRICT;
            INSERT INTO pet VALUES(1,'11111111-2222-4333-8444-555555555555',1600000000,-123,'团团',73);
            PRAGMA user_version=1;
            """)
        do {
            let engine = try makeEngine(storage: .file(file), uptime: { 0 })
            try expect(engine.name == "团团" && engine.frame.mood == 73 && engine.frame.size == 96 &&
                       engine.frame.paused == 0 && engine.frame.reduced == 0, "旧档升级更改了原有信息")
            try execute("BEGIN IMMEDIATE")
            try expect(!engine.save(name: "未提交", renaming: true) && engine.name == "团团", "占用时改名没有回滚")
            try execute("ROLLBACK")
            try expect(engine.save(name: "团子", renaming: true), "释放写锁后改名失败")
            engine.send(.size104)
            engine.send(.pause)
            engine.send(.reduceMotion)
        }
        for _ in 0..<3 {
            let engine = try makeEngine(storage: .file(file), uptime: { 0 })
            try expect(engine.frame.hasPet && engine.name == "团子" && engine.frame.mood == 73 &&
                       engine.frame.size == 104 && engine.frame.paused == 1 && engine.frame.reduced == 1,
                       "已升级档案重开时丢失信息")
        }
        let sql = """
            SELECT count(*) FROM pet WHERE slot=1 AND pet_id='11111111-2222-4333-8444-555555555555'
                AND adopted_at=1600000000 AND seed=-123 AND habit=0 AND (SELECT user_version FROM pragma_user_version)=2
            """
        var statement: OpaquePointer?
        defer { sqlite3_finalize(statement) }
        try expect(sqlite3_prepare_v2(db, sql, -1, &statement, nil) == SQLITE_OK &&
                   sqlite3_step(statement) == SQLITE_ROW && sqlite3_column_int(statement, 0) == 1,
                   "升级改写了原始身份、时间或种子")
        facts["migration_reopens"] = 3
    }

    /// Real pre-0.7 columns and fixed fictional adoption facts. Seeded runs
    /// open these through the same pack/database path as an upgraded install.
    func legacyFile(in temp: URL, seed: Int64, habit: Int = 0) throws -> URL {
        let file = temp.appendingPathComponent("合成档案-\(UUID()).sqlite3")
        var database: OpaquePointer?
        defer { sqlite3_close(database) }
        let sql = """
            CREATE TABLE pet(
                slot INTEGER PRIMARY KEY CHECK(slot=1), pet_id TEXT NOT NULL UNIQUE,
                adopted_at INTEGER NOT NULL DEFAULT (unixepoch()), seed INTEGER NOT NULL DEFAULT (random()),
                nickname TEXT NOT NULL CHECK(length(nickname) BETWEEN 1 AND 24),
                mood INTEGER NOT NULL DEFAULT 65 CHECK(mood BETWEEN 0 AND 100),
                habit INTEGER NOT NULL DEFAULT 0 CHECK(habit BETWEEN 0 AND 20),
                paused INTEGER NOT NULL DEFAULT 0 CHECK(paused IN (0,1)),
                reduced INTEGER NOT NULL DEFAULT 0 CHECK(reduced IN (0,1)),
                size INTEGER NOT NULL DEFAULT 96 CHECK(size IN (96,104))
            ) STRICT;
            INSERT INTO pet VALUES(1,'11111111-2222-4333-8444-555555555555',1700000000,\(seed),'团团',65,\(habit),0,0,96);
            PRAGMA user_version=2;
            """
        try expect(sqlite3_open(file.path, &database) == SQLITE_OK &&
                   sqlite3_exec(database, sql, nil, nil, nil) == SQLITE_OK, "无法创建 0.6 合成档案")
        return file
    }

    func seededEngine(in temp: URL, seed: Int64 = 1, uptime: @escaping () -> TimeInterval) throws -> Engine {
        try makeEngine(storage: .file(legacyFile(in: temp, seed: seed)), uptime: uptime)
    }

    func testRoutine(in temp: URL) throws {
        let programs: Set<UInt32> = [9, 10, 11, 19, 22, 23, 24, 25, 26]
        var walks: [Int] = [], intervals: [Int] = [], wakeups: [Int] = []
        var traces: [[UInt32]] = []
        for (seed, size) in [(Int64(1), 96), (4, 96), (4, 104)] {
            var firstRun: [[UInt32]] = []
            for pass in 0..<2 {
                let engine = try seededEngine(in: temp, seed: seed, uptime: { 0 })
                engine.bounds(base.flip(base.displays[0].usable))
                engine.send(size == 96 ? .size96 : .size104)
                engine.drag(to: CGPoint(x: 500, y: 740 - size))
                engine.release(velocity: .zero)
                engine.step(350)
                let position = engine.frame.rect, mood = engine.frame.mood
                var history: [UInt32] = []
                var t = 0, prior = 0, wakes = 0, firstWalk = 0, index = 0
                while t < 1_200_000 {
                    let before = engine.frame
                    let delta = min(Int(before.next_ms), 1_200_000 - t)
                    if pass == 1 { _ = engine.life; engine.step(0) }
                    try expect(delta > 0 && engine.step(UInt32(delta)), "自主调度中断")
                    t += delta
                    let frame = engine.frame
                    let state = try require(engine.life, "自主决策缺少快照")
                    let sample = [UInt32(t), frame.action, frame.tile, frame.facing_left, frame.next_ms,
                                  state.energy, state.mind, state.quiet_left_ms, state.reward_left_ms]
                    if pass == 0 { firstRun.append(sample) }
                    else {
                        try expect(firstRun.indices.contains(index) && firstRun[index] == sample,
                                   "同档重放或只读查询改变了动作、节拍或状态")
                    }
                    index += 1
                    try expect(frame.mood == mood && state.calm_habit + state.play_habit == 0,
                               "自主活动虚假奖励")
                    if t <= 300_000 {
                        wakes += 1
                        try expect(frame.rect == position && ![3, 18].contains(frame.action) &&
                                   state.quiet_left_ms == 300_000 - UInt32(t), "五分钟内自行走开或保护期错误")
                    }
                    if firstWalk == 0 && [3, 18].contains(frame.action) { firstWalk = t }
                    if programs.contains(frame.action) && before.action != frame.action {
                        try expect(!history.suffix(2).contains(frame.action), "自主表演重复最近两次动作")
                        if prior > 0 && pass == 0 && t <= 300_000 && (seed == 1 || size == 104) {
                            intervals.append(t - prior)
                        }
                        prior = t
                        history.append(frame.action)
                    }
                }
                try expect(index == firstRun.count && (300_001...1_200_000).contains(firstWalk) &&
                           Set(history) == programs && wakes < 1500, "未恢复走跑、唤醒过密或遗漏自主动作")
                if pass == 0 && (seed == 1 || size == 104) {
                    walks.append(firstWalk)
                    wakeups.append(wakes)
                }
                if pass == 0 && size == 96 { traces.append(Array(history.prefix(50))) }
            }
        }
        // Two profiles on the very same display, placement and 96 pt scale.
        let play = traces.map { $0.filter { [10, 19, 24, 25].contains($0) }.count }
        try expect(traces.allSatisfy { $0.count == 50 } && play[1] > play[0], "两档前 50 次自主活动没有体现性格差异")
        facts["first_walk_after_placement_ms"] = walks
        facts["autonomous_intervals_ms"] = intervals
        facts["autonomous_programs"] = traces
        facts["play_in_50"] = play
        facts["placement_wakeups"] = wakeups
    }
}
