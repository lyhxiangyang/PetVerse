import AppKit
import SQLite3

/// POSIX advisory locks are per process. The second SQLite implementation
/// must own its write transaction in a separate process, even on one Mac.
final class TestWriter {
    private let file: URL
    private var process: Process?
    private var input: FileHandle?

    init(_ file: URL) { self.file = file }
    deinit { _ = unlock() }

    func lock() -> Bool {
        guard process == nil else { return false }
        let task = Process()
        task.executableURL = URL(fileURLWithPath: "/usr/bin/sqlite3")
        task.environment = ["HOME": file.deletingLastPathComponent().path]
        task.arguments = ["-init", "/dev/null", "-batch", "-bail", file.path]
        let commands = Pipe(), answers = Pipe()
        task.standardInput = commands
        task.standardOutput = answers
        task.standardError = FileHandle.nullDevice
        do {
            try task.run()
            process = task
            input = commands.fileHandleForWriting
            try input?.write(contentsOf: Data("BEGIN IMMEDIATE;\n.print locked\n".utf8))
            let result = answers.fileHandleForReading
            var request = pollfd(fd: result.fileDescriptor, events: Int16(POLLIN), revents: 0)
            if poll(&request, 1, 3000) == 1, result.availableData == Data("locked\n".utf8) { return true }
        } catch {}
        _ = unlock()
        return false
    }

    func unlock() -> Bool {
        guard let task = process else { return false }
        // Closing stdin exits sqlite3 and rolls back its open transaction.
        try? input?.close()
        input = nil
        task.waitUntilExit()
        process = nil
        return task.terminationStatus == 0
    }
}

extension SelfTest {
    /// Set up a disposable v4 database through the actual adoption API.
    /// Fix the test clock and seed only after the core's handle has closed.
    func seededFile(in temp: URL, seed: Int64, habit: Int = 0, mood: Int = 65) throws -> URL {
        let file = temp.appendingPathComponent("合成档案-\(UUID()).sqlite3")
        do {
            let engine = try makeEngine(storage: .file(file), uptime: { 0 })
            try expect(engine.save(name: "团团", renaming: false), "不能创建合成档")
        }
        var db: OpaquePointer?
        defer { sqlite3_close(db) }
        let sql = """
            BEGIN IMMEDIATE;
            UPDATE pet SET seed=\(seed), habit=\(habit), mood=\(mood);
            UPDATE pet_life SET rng_state=\(seed), offset_min=NULL, last_seen_ms=0, away=0;
            COMMIT;
            """
        try expect(sqlite3_open_v2(file.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK &&
                   sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK, "不能设置合成档时钟和种子")
        return file
    }

    func testStorage(in temp: URL) throws {
        let file = try seededFile(in: temp, seed: -123, mood: 73)
        let writer = TestWriter(file)
        let original: CompanionIdentity
        do {
            let engine = try makeEngine(storage: .file(file), uptime: { 0 })
            original = try require(engine.identity, "新档缺少身份")
            try expect(engine.name == "团团" && engine.frame.mood == 73 && engine.frame.size == 96 &&
                       engine.frame.paused == 0 && engine.frame.reduced == 0, "合成档初始资料不匹配")
            try expect(writer.lock(), "未取得合成档写锁")
            try expect(!engine.save(name: "未提交", renaming: true) && engine.name == "团团" &&
                       engine.nameStatus == PV_STORE_BUSY, "占用时改名没有回滚或未报告写忙")
            engine.send(.size104)
            try expect(engine.preferenceStatus == PV_STORE_BUSY && engine.frame.size == 96,
                       "写忙时偏好未回滚或错误码丢失")
            try expect(writer.unlock(), "未释放合成档写锁")
            try expect(engine.save(name: "团子", renaming: true), "释放写锁后改名失败")
            engine.send(.size104)
            try expect(engine.nameStatus == PV_PACK_OK && engine.preferenceStatus == PV_PACK_OK, "解除写锁后未清除错误")
            engine.send(.pause)
            engine.send(.reduceMotion)
        }
        for _ in 0..<3 {
            let engine = try makeEngine(storage: .file(file), uptime: { 0 })
            try expect(engine.identity == original && engine.name == "团子" && engine.frame.mood == 73 &&
                       engine.frame.size == 104 && engine.frame.paused == 1 && engine.frame.reduced == 1,
                       "同代档案重开时丢失信息")
        }
        var db: OpaquePointer?
        defer { sqlite3_close(db) }
        try expect(sqlite3_open_v2(file.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK, "合成档无法独立打开")
        let sql = """
            SELECT count(*) FROM pet WHERE adopted_at=1700000000 AND seed=-123 AND habit=0 AND trait_version=1
                AND (SELECT user_version FROM pragma_user_version)=5
            """
        var statement: OpaquePointer?
        try expect(sqlite3_prepare_v2(db, sql, -1, &statement, nil) == SQLITE_OK &&
                   sqlite3_step(statement) == SQLITE_ROW && sqlite3_column_int(statement, 0) == 1,
                   "改写了原始身份、时间或种子")
        sqlite3_finalize(statement)
        for version in [1, 2, 3, 4, 6] {
            try expect(sqlite3_exec(db, "PRAGMA user_version=\(version)", nil, nil, nil) == SQLITE_OK, "版本夹具失败")
            let before = try Data(contentsOf: file)
            do {
                _ = try makeEngine(storage: .file(file), uptime: { 0 })
                throw PetError.test("不兼容版本被接受")
            } catch PetError.unavailableData {}
            let after = try Data(contentsOf: file)
            try expect(before == after, "不兼容版本被静默改写")
        }
        facts["store_reopens"] = 3
    }

    func seededEngine(in temp: URL, seed: Int64 = 1, uptime: @escaping () -> TimeInterval) throws -> Engine {
        try makeEngine(storage: .file(seededFile(in: temp, seed: seed)), uptime: uptime)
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
                var recent: [UInt32] = [], playOrder: [UInt32] = []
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
                        let play: [UInt32] = [10, 19, 24, 25]
                        let intent = play.contains(frame.action) ? play[0] : frame.action
                        try expect(recent.suffix(2) != [intent, intent], "同一自主意图连中三次")
                        recent.append(intent)
                        if intent == play[0] {
                            if let last = playOrder.last, let i = play.firstIndex(of: last) {
                                try expect(frame.action == play[(i + 1) % play.count], "玩耍变体没有按事件轮换")
                            }
                            playOrder.append(frame.action)
                        }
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
