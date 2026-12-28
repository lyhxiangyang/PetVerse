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
            let engine = try Engine(art: art, storage: .file(file), uptime: { 0 })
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
            let engine = try Engine(art: art, storage: .file(file), uptime: { 0 })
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

    func testRoutine() throws {
        var walks: [Int] = [], intervals: [Int] = []
        for size in [96, 104] {
            let engine = try Engine(art: art, storage: .memory, uptime: { 0 })
            engine.bounds(base.flip(base.displays[0].usable))
            try expect(engine.save(name: "", renaming: false), "自主测试领养失败")
            engine.send(size == 96 ? .size96 : .size104)
            engine.drag(to: CGPoint(x: 500, y: 740 - size))
            engine.release(velocity: .zero)
            engine.step(350)
            let position = engine.frame.rect, mood = engine.frame.mood
            let programs: Set<UInt32> = [9, 10, 11, 19, 22, 23, 24, 25, 26]
            var history: [UInt32] = []
            var t = 0, prior = 0
            while t < 330_000 {
                let before = engine.frame
                let delta = Int(before.next_ms)
                try expect(delta > 0 && engine.step(before.next_ms), "自主调度中断")
                t += delta
                let frame = engine.frame
                try expect(frame.mood == mood, "自主活动改变心情")
                if t <= 300_000 {
                    try expect(frame.rect == position && ![3, 18].contains(frame.action), "五分钟内自行走开")
                }
                if frame.action == 3 || frame.action == 18 { break }
                if programs.contains(frame.action) && before.action != frame.action {
                    try expect(!history.suffix(2).contains(frame.action), "自主表演重复最近两次动作")
                    if history.isEmpty {
                        try expect(t == 3000, "首次自主表演时刻错误")
                    } else {
                        try expect((14_000...20_000).contains(t - prior), "自主表演间隔异常")
                        intervals.append(t - prior)
                    }
                    prior = t
                    history.append(frame.action)
                }
            }
            try expect((312_000...326_000).contains(t) && [3, 18].contains(engine.frame.action) &&
                       Set(history.prefix(9)) == programs, "五分钟后未恢复走跑或首轮遗漏自主表演")
            walks.append(t)
        }
        facts["first_walk_after_placement_ms"] = walks
        facts["autonomous_intervals_ms"] = intervals
    }
}
