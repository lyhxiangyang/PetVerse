import AppKit
import SQLite3

extension SelfTest {
    /// The real 36-line catalogue selects the invitation. No edits to the
    /// utterance, grant, token, counter or current pose are involved.
    func testAnswers(_ role: Builtin, size: Int, in temp: URL) throws {
        for (seed, line, event) in [(4, 19, PV_EVT_ANSWER_SPARK), (19, 29, PV_EVT_ANSWER_ROLL)] {
            let id = "\(role.directory)-\(size)-B\(line)"
            let file = temp.appendingPathComponent("answer-\(id).sqlite3")
            let f = TalkFixture()
            let clock = f.clock
            clock.offset = 0
            clock.unixMS = 1_704_099_600_000 - 364 * 86_400_000
            do {
                let initial = try Engine(art: art, storage: .single(file), uptime: { clock.uptime },
                                         calendarClock: clock.calendar)
                initial.bounds(base.flip(base.displays[0].usable))
                try expect(initial.save(name: "", renaming: false), "邀请夹具领养失败")
                if size == 104 { initial.send(.size104) }
                try expect(initial.sync(PV_HOST_EXIT), "邀请夹具关闭失败")
            }
            do {
                var db: OpaquePointer?
                defer { sqlite3_close(db) }
                let sql = "BEGIN; UPDATE pet SET seed=\(seed); UPDATE pet_life SET rng_state=\(seed); COMMIT;"
                try expect(sqlite3_open_v2(file.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK &&
                           sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK, "邀请夹具种子写入失败")
            }
            clock.unixMS += 365 * 86_400_000
            let engine = try Engine(art: art, storage: .single(file), uptime: { clock.uptime },
                                    calendarClock: clock.calendar)
            let app = DesktopController(engine: engine, testDesktop: base, testSignals: f.signals,
                                        testPresenter: f.present, testScene: { _ in .init(windows: [], reliable: true) })
            app.start(recover: true)
            defer { app.stop() }
            try expect(engine.proactive.options == 0 && engine.frame.size == Double(size) &&
                       engine.frame.reduced == 0 && engine.identity?.packID == role.rawValue, "\(id) 默认授权或角色错误")
            try enableTalk(app)
            f.advance(app, 179_000)
            app.trigger(.sit)
            let view = try nextTalk(app, f, within: 1000)
            let original = engine.proactive
            try expect(view.line.id == line && view.choices.count == 2 && view.drawn && view.speech.drawn &&
                       view.choices.allSatisfy { $0.drawn && $0.isEnabled } &&
                       original.kind == PV_PRO_ASK && original.token != 0 && original.phase == PV_PRO_SHOWING,
                       "\(id) 没有实显预期邀请，实际 B\(view.line.id)")
            f.advance(app, 500)
            let staleAction = view.choices[0].actionHandler
            let choice = view.choices[0]
            if size == 104 {
                try expect(choice.accessibilityPerformPress(), "\(id) 辅助按下失败")
            } else { choice.performClick(nil) }
            let answer = try require(app.proactive.view, "\(id) 没有短答")
            let token = engine.proactive.token
            try expect(token != 0 && token != original.token && engine.proactive.phase == PV_PRO_ANSWERED &&
                       answer.choices.isEmpty && answer.drawn && answer.line.text == view.line.reply &&
                       answer.line.id == view.line.id && !f.keyChanged && !app.panel.isVisible,
                       "\(id) 没有换票、实绘短答或抢焦")
            staleAction?()
            try expect(engine.proactive.token == token, "\(id) 旧按钮重放")
            var tiles = Set<UInt32>()
            var images = Set<Data>()
            for _ in 0..<80 {
                let frame = engine.frame
                guard frame.event == event else { break }
                if !frame.has(PV_FLAG_TRANSITION) && tiles.insert(frame.physical).inserted {
                    let rep = try capturePose(app)
                    let png = try require(rep.representation(using: .png, properties: [:]), "答应邀请绘制失败")
                    images.insert(png)
                    if images.count == 2 { break }
                }
                let gap = try require(app.nextWake, "答应邀请意外停表")
                f.advance(app, Int((gap * 1000).rounded()))
            }
            try expect(tiles.count >= 2 && images.count == 2 && engine.frame.event == event,
                       "\(id) 答应邀请没有两张实际原格，实际事件 \(engine.frame.event)")
        }
    }
}
