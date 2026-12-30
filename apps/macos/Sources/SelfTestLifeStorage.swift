import AppKit
import SQLite3

extension SelfTest {
    /// Keep an independent connection to the synthetic v4 file. A failed open,
    /// a failed reward and an interrupted wake exercise different transactions.
    func testLifeStorage(in temp: URL, report: inout [String: Any]) throws {
        let file = try seededFile(in: temp, seed: 1, habit: 2)
        let storage = Engine.Storage.file(file)
        let clock = Clock()
        clock.advance(8 * 3_600_000)
        var database: OpaquePointer?
        defer { sqlite3_close(database) }
        try expect(sqlite3_open(file.path, &database) == SQLITE_OK, "无法打开 v4 合成档")
        func execute(_ sql: String) throws {
            try expect(sqlite3_exec(database, sql, nil, nil, nil) == SQLITE_OK, "操作合成档失败")
        }
        func scalar(_ sql: String) throws -> Int32 {
            var statement: OpaquePointer?
            defer { sqlite3_finalize(statement) }
            try expect(sqlite3_prepare_v2(database, sql, -1, &statement, nil) == SQLITE_OK &&
                       sqlite3_step(statement) == SQLITE_ROW, "无法读取合成档结果")
            return sqlite3_column_int(statement, 0)
        }
        func rejectOpen() throws {
            do {
                _ = try Engine(art: art, storage: storage, uptime: { clock.uptime }, calendarClock: clock.calendar)
                throw PetError.test("占用或损坏的存档仍然打开")
            } catch PetError.unavailableData {}
        }
        let writer = TestWriter(file)
        try expect(writer.lock(), "无法建立开档写锁")
        try rejectOpen()
        try expect(writer.unlock(), "无法释放开档写锁")
        let tables = try scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name NOT LIKE 'sqlite_%'")
        try expect(tables == 6, "开档失败改变了原表")
        do {
            let app = try lifeHost(clock, storage: storage)
            defer { app.stop() }
            let engine = app.engine
            let start = try require(engine.life, "v4 没有快照")
            try expect(start.days == 1 && start.energy == 75 && start.flags == 0 && start.calm_habit == 2 &&
                       start.play_habit == 0 && start.mood == 65, "首次打开伪造离线或更改习惯")
            app.trigger(.pause)
            try expect(writer.lock(), "无法建立奖励写锁")
            try touchBody(app)
            let failed = try require(engine.life, "写锁时没有状态")
            try expect(engine.frame.has(PV_FLAG_PAT) && failed.mood == 65 && failed.reward_left_ms == 0 &&
                       failed.calm_habit == 2, "写入失败仍然奖励或吞掉了直接反馈")
            try expect(writer.unlock(), "无法释放奖励写锁")
            for _ in 0..<20 { try touchBody(app) }
            let burst = try require(engine.life, "连点后没有快照")
            try expect(burst.mood == 70 && burst.calm_habit == 3 && burst.reward_left_ms == 5000,
                       "20 次连点未严格限流")
            report["burst_gain"] = burst.mood - start.mood
            app.stop()
            try expect(engine.hostFlags == PV_HOST_EXIT && !engine.savePending, "退出没有同步存档")
        }
        clock.advance(4999)
        do {
            let app = try lifeHost(clock, storage: storage)
            defer { app.stop() }
            let engine = app.engine
            try touchBody(app)
            try expect(engine.frame.mood == 70 && engine.life?.reward_left_ms == 1, "重开丢失 4999 毫秒冷却边界")
            app.trigger(.sit)
            clock.advance(1)
            try touchBody(app)
            try expect(engine.frame.mood == 75 && engine.life?.calm_habit == 4, "第 5000 毫秒仍无法奖励")
            app.trigger(.sit)
            clock.advance(5000)
            try selectPerformance(app, index: 0)
            clock.advance(417)
            app.advanceFrame()
            try expect(engine.frame.awaitingHighFive && app.pet.accessibilityPerformPress() &&
                       engine.life?.play_habit == 1 && engine.frame.mood == 80, "确认接掌没有独立养成")
        }
        // Preserve the existing round-trip check on the current schema.
        try execute("""
            UPDATE pet SET nickname='月团', paused=0, reduced=1, size=104, mood=85, habit=habit+1 WHERE instance_id=(SELECT active_instance_id FROM app_state);
            """)
        for _ in 0..<2 {
            let app = try lifeHost(clock, storage: storage)
            defer { app.stop() }
            let engine = app.engine
            let state = try require(engine.life, "合成资料写回后无法重开")
            try expect(engine.name == "月团" && engine.frame.size == 104 && engine.frame.paused == 0 &&
                       engine.frame.reduced == 1 && state.mood == 85 && state.calm_habit == 5 &&
                       state.play_habit == 1, "覆盖了当前改名、偏好或重复吸收习惯")
            report["restored_habits"] = [state.calm_habit, state.play_habit]
        }
        let version = try scalar("PRAGMA user_version")
        try expect(version == 4, "重开时意外修改版本")
        report["user_version"] = version
        try execute("PRAGMA ignore_check_constraints=ON; UPDATE pet_life SET energy=101;")
        try rejectOpen()
        let corrupt = try scalar("SELECT energy FROM pet_life")
        try expect(corrupt == 101, "损坏档案被静默重置")

        try testOfflineReopen(in: temp, report: &report)
    }

    private func testOfflineReopen(in temp: URL, report: inout [String: Any]) throws {
        let file = try seededFile(in: temp, seed: 4)
        let storage = Engine.Storage.file(file)
        let clock = Clock()
        do {
            let app = try lifeHost(clock, storage: storage)
            app.stop()
        }
        clock.advance(3_600_000)
        do {
            let app = try lifeHost(clock, storage: storage)
            defer { app.stop() }
            let state = try require(app.engine.life, "正常退出后重开失败")
            try expect(state.energy == 95 && state.flags & PV_LIFE_REUNION_PENDING != 0, "退出期间没有单次恢复")
            clock.advance(750)
            app.advanceFrame()
            let playing = try require(app.engine.life, "重开未播放重逢")
            try expect(playing.flags & PV_LIFE_REUNION_ACTIVE != 0 && app.interaction == nil, "重开没有原地重逢")
        }
        clock.unixMS -= 3_600_000
        do {
            let app = try lifeHost(clock, storage: storage)
            defer { app.stop() }
            try expect(app.engine.life?.flags == 0 && app.engine.life?.energy == 95, "回拨重开重复恢复")
        }
        clock.unixMS += 3_600_000
        let app = try lifeHost(clock, storage: storage)
        defer { app.stop() }
        let state = try require(app.engine.life, "时钟恢复后重开失败")
        try expect(state.flags == 0 && state.energy == 95, "时钟校回后补演重逢")
        report["rollback_energy"] = state.energy

        app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
        clock.advance(3_600_000)
        let writer = TestWriter(file)
        try expect(writer.lock(), "无法建立唤醒写锁")
        app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        let blocked = try require(app.engine.life, "写锁唤醒后缺少快照")
        try expect(app.engine.savePending && blocked.flags & PV_LIFE_SAVE_PENDING != 0 &&
                   blocked.flags & (PV_LIFE_REUNION_ACTIVE | PV_LIFE_REUNION_PENDING) == 0,
                   "写锁期间错误播放重逢或未保留重试")
        try expect(writer.unlock(), "无法释放唤醒写锁")
        app.showInteraction()
        try expect(!app.engine.savePending && app.engine.life?.flags == 0 &&
                   app.engine.frame.event == PV_EVT_CHAT_OPEN, "互动开场补播重逢或延迟重试")
        clock.advance(740)
        app.advanceFrame()
        try expect(!app.engine.savePending && app.engine.life?.flags == 0 && app.nextWake == nil, "主动事件没有重试或补播了重逢")
        report["wake_write_retried"] = !app.engine.savePending
    }
}
