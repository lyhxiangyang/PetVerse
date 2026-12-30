import AppKit
import SQLite3

extension SelfTest {
    /// Compare with a second ABI client that never opts in. Both handles
    /// reopen independent copies of the *same* closed synthetic PV16 file.
    func chainIdle(_ role: Builtin, in temp: URL) throws {
        let f = TalkFixture(), clock = f.clock
        let file = temp.appendingPathComponent("clock-\(role.directory).sqlite3")
        let copy = file.appendingPathExtension("copy")
        func open(_ url: URL) throws -> Engine {
            try Engine(art: art, storage: .single(url), uptime: { clock.uptime }, calendarClock: clock.calendar)
        }
        do {
            let first = try open(file)
            try expect(first.sync(0) && first.save(name: "时钟", renaming: false) && first.sync(PV_HOST_EXIT),
                       "无法建立计时对照档")
        }
        do {
            var db: OpaquePointer?
            defer { sqlite3_close(db) }
            let sql = "BEGIN; UPDATE pet SET seed=19; UPDATE pet_life SET rng_state=19; COMMIT;"
            try expect(sqlite3_open_v2(file.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK &&
                       sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK, "无法设置计时对照种子")
        }
        try FileManager.default.copyItem(at: file, to: copy)
        let engine = try open(file), baseline = try open(copy)
        let app = DesktopController(engine: engine, testDesktop: base, testSignals: f.signals)
        defer { app.stop() }
        app.start()
        baseline.bounds(base.flip(base.displays[0].usable))
        let tips = role == .starmoon ? ["翅膀","羽毛","星星","小爪"] : ["伞","水滴","嫩芽","水圈","雨靴"]
        try expect(tips.allSatisfy { engine.speech.help.contains($0) && engine.speech.compact.contains($0) } &&
                   engine.speech.help == app.pet.accessibilityHelp() && engine.speech.help != baseline.speech.help,
                   "启用后正文、摘要或读屏缺少对应伙伴的摸法")
        for compact in [false, true] {
            let card = ProfileCard(mode: .help, name: "", art: art, speech: engine.speech, compact: compact)
            let panel = ActionPanel(view: card, title: "手势帮助", movable: false)
            defer { panel.close() }
            let summary = try require(card.subviews.compactMap { $0 as? NSTextField }.first {
                $0.stringValue.contains(tips[1])
            }, "帮助没有伙伴摸法摘要")
            try expect(summary.intrinsicContentSize.height <= summary.frame.height &&
                       summary.intrinsicContentSize.width <= summary.frame.width, "手势帮助摘要截断")
            try export(card, "chain-details/\(role.directory)-guide-\(compact ? "compact" : "full")", scale: 1)
        }
        func compare() throws {
            let a = engine.frame, b = baseline.frame
            let first = try require(engine.life, "缺少启用后的生活状态")
            let second = try require(baseline.life, "缺少旧宿主的生活状态")
            let wake = app.nextWake.map { Int(($0 * 1000).rounded()) } ?? 0
            try expect(!a.poseChanged(since: b) && a.event == b.event && a.rect == b.rect && a.mood == b.mood &&
                       a.next_ms == b.next_ms && wake == Int(b.next_ms) && first.energy == second.energy &&
                       first.quiet_left_ms == second.quiet_left_ms && first.reward_left_ms == second.reward_left_ms &&
                       first.mind == second.mind && first.play_habit == second.play_habit &&
                       first.calm_habit == second.calm_habit && !app.chain.visible && app.chain.panel == nil &&
                       f.idleReads == 0 && !app.ticking && !app.panel.isVisible, "非接龙路径改变了动作、唤醒、消耗或习惯")
        }
        func advance(_ milliseconds: Int) throws {
            clock.advance(milliseconds)
            app.advanceFrame()
            try expect(baseline.step(UInt32(milliseconds)), "未启用对照步进失败")
            try compare()
        }
        var elapsed = 0
        var events = Set<UInt32>()
        while elapsed < 120_000 {
            let wait = Int(baseline.frame.next_ms)
            try expect(wait > 0, "普通待机对照意外停表")
            try advance(wait)
            elapsed += wait
            events.insert(engine.frame.event)
        }
        try expect(events.count >= 3, "无人轨迹没有穿过实际动作")
        for command in [PetEvent.sit, .pause, .reduceMotion, .resume] {
            app.trigger(command)
            baseline.send(command)
            try compare()
            if command != .sit {
                clock.advance(70_000)
                app.advanceFrame()
                try expect(app.nextWake == nil && engine.settleIdle() == baseline.settleIdle(), "停表时多余唤醒")
                try compare()
            }
        }
        app.trigger(.normalMotion)
        baseline.send(.normalMotion)
        app.trigger(.sit)
        baseline.send(.sit)
        try compare()
        let point = CGPoint(x: 0.5, y: 0.47) // both noses, neither starts a chain
        let old = try require(baseline.probe(baseline.frame, u: point.x, v: point.y), "旧宿主缺少鼻部票")
        let new = try require(engine.probe(app.pet.displayed, u: point.x, v: point.y), "新宿主缺少鼻部票")
        try advance(400)
        try expect(engine.commit(new) == baseline.commit(old) && engine.frame.event == PV_EVT_TOUCH_PART,
                   "普通按下等待改变了触摸")
        app.render()
        try compare()
        for _ in 0..<40 { try advance(Int(baseline.frame.next_ms)) }
    }
}
