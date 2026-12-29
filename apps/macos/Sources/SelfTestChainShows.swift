import AppKit
import SQLite3

extension SelfTest {
    /// Same synthetic clock, release velocities, seeds and day offsets as
    /// the independent full-catalogue core replay. No forced utterance,
    /// patched motion, window access or manual production storage.
    private func showHost(_ fixture: TalkFixture, seed: Int, days: Int, offset: Int,
                          size: Int, left: Bool, temp: URL) throws -> DesktopController {
        let file = temp.appendingPathComponent("show-\(UUID()).sqlite3")
        let clock = fixture.clock
        clock.offset = 0
        clock.unixMS = 1_704_099_600_000 + Int64(offset-days) * 86_400_000
        func open() throws -> Engine {
            try Engine(art: art, storage: .single(file), uptime: { clock.uptime }, calendarClock: clock.calendar)
        }
        do {
            let initial = try open()
            try expect(initial.sync(0) && initial.save(name: "合成", renaming: false) &&
                       initial.sync(PV_HOST_EXIT), "未创建合成档")
        }
        do {
            var db: OpaquePointer?
            defer { sqlite3_close(db) }
            let sql = "BEGIN; UPDATE pet SET seed=\(seed); UPDATE pet_life SET rng_state=\(seed); COMMIT;"
            try expect(sqlite3_open_v2(file.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK &&
                       sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK, "合成档种子未写入")
        }
        clock.unixMS += Int64(days) * 86_400_000
        let engine = try open()
        try expect(engine.sync(0), "重开合成档失败")
        if size == 104 { engine.send(.size104) }
        let area = CGRect(x: 0, y: 0, width: 1000, height: 720)
        let desktop = Desktop(top: 720, displays: [.init(id: 1, frame: area, usable: area)])
        let app = DesktopController(engine: engine, testDesktop: desktop,
                                    testSignals: fixture.signals, testPresenter: fixture.present)
        app.start()
        let width = Double(size)*5/6
        let y = 720 - Double(size) - width*0.4, vx = width * (left ? -8 : 8)
        engine.drag(to: CGPoint(x: 450 - vx*0.048, y: y))
        clock.advance(48)
        try expect(engine.step(48), "朝向夹具抓取失败")
        engine.drag(to: CGPoint(x: 450, y: y))
        engine.release(velocity: CGPoint(x: vx, y: 0))
        clock.advance(800)
        try expect(engine.step(800) && engine.frame.idle && engine.frame.facing_left == (left ? 1 : 0),
                   "朝向夹具无法落稳")
        app.render()
        return app
    }

    private func checkShow(_ app: DesktopController, fixture: TalkFixture, code: UInt32, left: Bool,
                           key: UInt32?, expectedMS: Int? = nil) throws -> NSBitmapImageRep? {
        let engine = app.engine
        let start = fixture.clock.unixMS
        let origin = engine.frame.rect
        let life = try require(engine.life, "开始表演前没有生活快照")
        var image: NSBitmapImageRep?
        var cells = Set<UInt32>()
        var images = Set<Data>()
        for _ in 0..<90 {
            let frame = engine.frame
            guard frame.event == code else { break }
            try expect(frame.rect == origin && !app.chain.visible && engine.chainState?.token == 0 &&
                       !app.panel.isVisible && !app.ticking, "重逢或邀请 \(code) 移动、亮标或抢焦")
            if !frame.has(PV_FLAG_TRANSITION) && cells.insert(frame.physical).inserted {
                try expect(frame.facing_left == (left ? 1 : 0), "\(code) 朝向异常")
                if images.count < 2 || frame.tile == key {
                    let rep = try capturePose(app)
                    if frame.tile == key { image = rep }
                    images.insert(try chainPixels(rep))
                }
            }
            let gap = try require(app.nextWake, "表演 \(code) 停表")
            fixture.advance(app, Int((gap * 1000).rounded()))
        }
        let duration = Int(fixture.clock.unixMS - start)
        let after = try require(engine.life, "结束表演后没有生活快照")
        try expect(cells.count >= 2 && images.count >= 2 && (key == nil || image != nil) &&
                   (!app.chain.visible && engine.chainState?.token == 0) && engine.frame.event != code &&
                   (1...2000).contains(duration) && (expectedMS == nil || duration == expectedMS) &&
                   life.mood == after.mood && life.calm_habit == after.calm_habit && life.play_habit == after.play_habit,
                   "表演 \(code) 不完整、错误计分或意外触发接龙，\(duration) ms，\(cells.sorted())")
        return image
    }

    func chainReunions(_ role: Builtin, size: Int, left: Bool, in temp: URL) throws -> [NSBitmapImageRep] {
        var poses = [NSBitmapImageRep]()
        for (seed, event) in [(1, PV_EVT_REUNION_CALM), (4, PV_EVT_REUNION_PLAY)] {
            let f = TalkFixture()
            let app = try showHost(f, seed: seed, days: 0, offset: 0, size: size, left: left, temp: temp)
            defer { app.stop() }
            let engine = app.engine
            app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
            f.clock.advance(1_800_000)
            try expect(app.dormant && app.nextWake == nil && !app.chain.visible, "重逢夹具休眠未停表")
            app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
            f.advance(app, 749)
            try expect(engine.life?.flags == PV_LIFE_REUNION_PENDING, "重逢提前或失效")
            f.advance(app, 1)
            let calm = event == PV_EVT_REUNION_CALM
            let key: UInt32 = role == .starmoon ? (calm ? 100 : 139) : (calm ? 208 : 209)
            let duration = calm ? (role == .starmoon ? 1500 : 1300) : 1000
            try expect(engine.life?.flags == PV_LIFE_REUNION_ACTIVE && engine.frame.event == event &&
                       art.pack.text(PV_TEXT_CLIP_ID, engine.frame.clip) == (calm ? "reunion.calm" : "reunion.play"),
                       "\(role.directory) 重逢选错动作 \(engine.frame.event) / \(event)")
            let image = try checkShow(app, fixture: f, code: event, left: left, key: key, expectedMS: duration)
            poses.append(try require(image, "没有重逢关键格"))
            f.advance(app, 750)
            try expect(engine.life?.flags == 0 && app.proactive.panel == nil && !app.chain.visible &&
                       f.idleReads == 0 && f.draws == 0, "重逢重复、发话或观察空闲")
        }
        return poses
    }

    func chainAnswers(_ role: Builtin, size: Int, left: Bool, in temp: URL) throws -> [NSBitmapImageRep] {
        let cases: [(Int, UInt32, Int, Int)] = [
            (7,1401,19,11), (8,1402,19,18), (9,1403,4,5), (11,1401,19,64),
            (19,1404,4,1), (20,1405,4,14), (21,1406,4,26), (22,1407,4,6),
            (23,1408,19,0), (25,1409,4,21), (26,1404,4,57), (27,1403,4,2),
            (28,1410,4,132), (29,1411,19,1), (30,1402,4,27), (35,1412,11,8)
        ]
        var seen = Set<UInt32>(), lines = Set<Int>(), poses = [NSBitmapImageRep]()
        let keys: [Int: UInt32] = role == .starmoon ? [7:21,20:47,21:6,35:165] : [7:210,20:212,21:213,35:53]
        let totals: [Int: Int] = role == .starmoon ? [:] : [7:1455,11:1455,20:1280,21:1155,35:1560]
        for (line, event, seed, day) in cases {
            try autoreleasepool {
                let f = TalkFixture()
                let (s, d) = line == 35 && !left ? (size == 96 ? (1,14) : (18,-1)) : (seed,day)
                let app = try showHost(f, seed: s, days: 365, offset: d, size: size, left: line == 35 || left, temp: temp)
                defer { app.stop() }
                let engine = app.engine
                f.advance(app, 121_000)
                // Keep both performActionForItem paths in every combination.
                // Other rows exercise the installed target/action directly.
                try enableTalk(app, animate: line == 7)
                if line == 35 {
                    // The break invitation follows a real 45-minute active period.
                    f.idle = 1
                    for minute in 0..<46 {
                        f.advance(app, minute == 0 ? 180_000 : 60_000)
                        try expect(app.proactive.panel == nil, "活跃中意外出现邀请")
                    }
                    f.idle = 29
                    f.advance(app, 59_000)
                } else { f.advance(app, 179_000) }
                app.trigger(.sit)
                let invite = try nextTalk(app, f, within: 1000)
                let old = engine.proactive.token
                try expect(invite.line.id == line && invite.choices.count == 2 && invite.drawn && invite.speech.drawn &&
                           engine.life?.days == 366 && app.pet.facingLeft == left && old != 0,
                           "\(role.directory) B\(line) 的实际邀请为 B\(invite.line.id)，朝向 \(app.pet.facingLeft)")
                f.advance(app, 500)
                try sendButtonAction(invite.choices[0])
                let answer = try require(app.proactive.view, "缺少接受后的短答")
                try expect(engine.proactive.phase == PV_PRO_ANSWERED && engine.proactive.token != old &&
                           answer.drawn && answer.line.text == invite.line.reply && answer.choices.isEmpty && !f.keyChanged &&
                           engine.frame.event == event, "B\(line) 未换票、实绘短答或触发目标动作")
                if let image = try checkShow(app, fixture: f, code: event, left: left, key: keys[line], expectedMS: totals[line]) {
                    poses.append(image)
                }
                seen.insert(event)
                lines.insert(line)
            }
        }
        try expect(seen == Set(PV_EVT_ANSWER_COZY...PV_EVT_ANSWER_STRETCH) && lines.count == 16 && poses.count == 4,
                   "邀请覆盖不完整")
        return poses
    }
}
