import AppKit
import SQLite3

extension SelfTest {
    /// Fix only temperament and the initial random sequence in a closed,
    /// freshly adopted SINGLE fixture. Memory must come from actual inputs.
    func deskIndividual(in temp: URL, seed: Int) throws -> URL {
        let file = temp.appendingPathComponent(UUID().uuidString + ".sqlite3")
        let clock = CompanionScene().clock
        do {
            let initial = try Engine(art: art, storage: .single(file), uptime: { clock.uptime },
                                     calendarClock: clock.calendar)
            try expect(initial.sync(0) && initial.save(name: "团子", renaming: false) &&
                       initial.sync(PV_HOST_EXIT), "创建独立虚构档失败")
        }
        var db: OpaquePointer?
        defer { sqlite3_close(db) }
        let sql = "BEGIN; UPDATE pet SET seed=\(seed); UPDATE pet_life SET rng_state=\(seed); COMMIT;"
        try expect(sqlite3_open_v2(file.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK &&
                   sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK && sqlite3_total_changes(db) == 2,
                   "固定性格和随机序列失败")
        return file
    }

    func checkIndividuals(in temp: URL, role: Builtin) throws {
        var traits = [[UInt32]](), histories = [[UInt32]]()
        for seed in [4, 19] {
            let r = try DeskRun(self, file: deskIndividual(in: temp, seed: seed))
            defer { r.app.stop() }
            let life = try require(r.engine.life, "个体生活快照缺失")
            traits.append([life.activity, life.curiosity])
            try r.check(r.app.desk.change(PV_DESK_SET, arg: PV_DESK_DAILY, origin: r.engine.epoch),
                        "设置单独日常失败")
            r.app.checkCoverage()
            var history = [UInt32]()
            for _ in 0..<15 {
                try r.run(180_000) { r.state.phase == PV_DESK_ACTIVITY }
                try r.check(r.state.phase == PV_DESK_ACTIVITY && r.state.token == 0 &&
                            (PV_DESK_TIDY...PV_DESK_MISHAP).contains(r.state.scene), "没有独立日常")
                history.append(r.state.scene)
                try r.run(20_000) { r.state.phase != PV_DESK_ACTIVITY }
                try r.check(r.state.phase != PV_DESK_ACTIVITY, "日常不能自然收尾")
                if Set(history).count == 5 { break }
            }
            histories.append(history)
        }
        let observed = Set(histories.flatMap { $0 })
        try expect(traits[0] != traits[1] && histories[0] != histories[1] &&
                   observed == Set(PV_DESK_TIDY...PV_DESK_MISHAP), "同种角色的个体和日常不符 \(traits) \(histories)")
        deskProof.extra["traits-\(role.directory)"] = traits
        deskProof.extra["activities-\(role.directory)"] = histories
    }

    func checkDeskBond(in temp: URL, role: Builtin) throws {
        var trace = [[UInt32]]()
        for play in [false, true] {
            let r = try DeskRun(self, file: deskIndividual(in: temp, seed: 4))
            defer { r.app.stop() }
            let page = try openDeskBook(r, page: .memory)
            let memory = try require(page.view.memory, "无记忆授权")
            memory.performClick(nil)
            try helpKey(53, page.panel)
            for _ in 0..<3 {
                try r.run(5500)
                try r.tap()
                try r.run(800)
            }
            try r.check(r.state.calm == 3 && r.state.preference == PV_DESK_CALM, "反复互动未产生安静偏好")
            if play {
                let update = try openDeskBook(r, page: .memory)
                update.view.correction[2].performClick(nil)
                try helpKey(53, update.panel)
            }
            func wake(after gap: Int) throws {
                r.app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
                r.source.advance(gap)
                r.app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
                try r.run(750)
                let s = r.state
                trace.append([s.preference, s.phase, s.scene, r.frame.event, r.engine.life?.days ?? 0])
                try r.check(s.phase == PV_DESK_REUNION && s.scene == PV_DESK_BOND &&
                            r.engine.life?.flags == PV_LIFE_REUNION_ACTIVE &&
                            r.frame.event == (play ? PV_EVT_REUNION_PLAY : PV_EVT_REUNION_CALM) &&
                            s.preference == (play ? PV_DESK_PLAY : PV_DESK_CALM), "重逢未接续授权偏好")
                try r.check(s.token == 0 && r.app.dialogue.view == nil && r.app.proactive.panel == nil &&
                            r.app.desk.displayPreference == PV_DESK_AUTO && s.calm == 3 && s.play == 0,
                            "未经展示授权提起记忆或重逢改变记录")
                try r.run(4500)
                try r.check(!r.phases.contains(PV_DESK_ANNIVERSARY), "没有展示授权却出现纪念表现")
                try r.check(r.engine.life?.flags == 0 && r.state.phase != PV_DESK_REUNION, "重逢没有自然结束")
            }
            try wake(after: 1_800_000)
            try wake(after: 6 * 86_400_000)
            try wake(after: 23 * 86_400_000)
            try wake(after: 335 * 86_400_000)
            let consent = try openDeskBook(r, page: .memory)
            let share = try require(consent.view.share, "缺少独立展示开关")
            share.performClick(nil)
            try helpKey(53, consent.panel)
            try r.run(120_000) { r.state.phase == PV_DESK_ANNIVERSARY }
            try r.check(r.state.phase == PV_DESK_ANNIVERSARY && r.engine.life?.days == 365 &&
                        r.state.scene == PV_DESK_BOND && r.state.token == 0 && r.app.dialogue.view == nil,
                        "独立展示授权后没有纪念动作，或主动开口")
            trace.append([r.state.preference, r.state.phase, r.state.scene, r.frame.event, r.engine.life?.days ?? 0])
            try r.run(25_000)
            try r.check(r.phases.filter { $0 == PV_DESK_ANNIVERSARY }.count == 1 &&
                        r.state.phase != PV_DESK_ANNIVERSARY, "纪念重复或没有自然结束")
        }
        print("desk reunions \(role.directory) \(trace)")
        deskProof.extra["bond-\(role.directory)"] = trace
    }

    func checkDeskSaveFailure(in temp: URL) throws {
        let file = temp.appendingPathComponent(UUID().uuidString + ".sqlite3")
        let r = try DeskRun(self, file: file)
        defer { r.app.stop() }
        let page = try openDeskBook(r, page: .memory)
        let memory = try require(page.view.memory, "没有授权按钮")
        let writer = TestWriter(file)
        try r.check(writer.lock(), "无法锁定自测档案")
        memory.performClick(nil)
        try r.check(r.app.desk.saveFailed && r.state.options == PV_DESK_DEFAULT && memory.state == .off &&
                    page.view.share?.isEnabled == false && page.view.status.stringValue.contains("保存失败"),
                    "写忙时错误开启记忆或未提示保存失败")
        try r.check(writer.unlock(), "释放写锁失败")
        memory.performClick(nil)
        try r.check(!r.app.desk.saveFailed && r.state.options == PV_DESK_DEFAULT | PV_DESK_MEMORY &&
                    memory.state == .on && page.view.share?.state == .off,
                    "写忙恢复仍无法明确授权或自动授权展示")
        let share = try require(page.view.share, "缺少展示授权")
        share.performClick(nil)
        page.view.correction[2].performClick(nil)
        try r.check(writer.lock(), "无法锁定撤销操作")
        memory.performClick(nil)
        try r.check(r.app.desk.saveFailed && r.state.options == PV_DESK_DEFAULT && r.state.has(PV_DESK_DIRTY) &&
                    r.state.correction == 0 && r.app.desk.displayPreference == PV_DESK_AUTO &&
                    memory.state == .off && share.state == .off && !share.isEnabled &&
                    page.view.status.stringValue.contains("未保存") && page.view.status.stringValue.contains("重开可能恢复"),
                    "写忙撤销仍在使用记忆或没有提示")
        try r.check(writer.unlock(), "释放撤销写锁失败")
        try r.check(r.engine.sync(0) && !r.state.has(PV_DESK_DIRTY) && !r.app.desk.saveFailed &&
                    r.state.options == PV_DESK_DEFAULT,
                    "解除写锁后未提交撤销")
    }
}
