import AppKit
import SQLite3

extension SelfTest {
    /// Capture and fire the actual one-shot selectors, including invalidation,
    /// the repeating capture watchdog and the independent double-click timer.
    @MainActor final class CompanionScene {
        let input = TalkFixture()
        weak var engine: Engine?
        var rows = [PvWindow]()
        var reliable = true
        var cost = 0
        var buttonUp = false
        var reads: [(time: Int, phase: UInt32)] = []
        private var pending: [(timer: Timer, fire: Int, period: Int)] = []
        private(set) var fired = 0
        var clock: Clock { input.clock }
        var ms: Int { Int(clock.unixMS - 1_704_099_600_000) }

        init() {
            clock.unixMS = 1_704_099_600_000
            clock.offset = 0
        }

        func advance(_ dt: Int) {
            clock.advance(dt)
            clock.uptime = 100 + Double(ms)/1000
        }

        func read(_ area: CGRect) -> WindowSnapshot.Result {
            reads.append((ms, engine?.ledgeState?.phase ?? .max))
            advance(cost)
            return .init(windows: rows, reliable: reliable)
        }

        var timers: DesktopTimers {
            DesktopTimers(schedule: { [weak self] timer, interval in
                guard let self else { return }
                self.pending.removeAll { !$0.timer.isValid }
                let ms = Int((interval * 1000).rounded())
                self.pending.append((timer, self.ms + ms, ms))
            }, released: { [weak self] in self?.buttonUp == true })
        }

        var next: Int? { pending.filter { $0.timer.isValid }.map(\.fire).min() }
        var currentTimers: [Timer] { pending.map(\.timer).filter(\.isValid) }

        func fire() throws {
            guard let t = next, let i = pending.firstIndex(where: { $0.timer.isValid && $0.fire == t }) else {
                throw PetError.test("没有可用的 AppKit 唤醒")
            }
            let entry = pending.remove(at: i)
            entry.timer.fire()
            fired += 1
            if entry.timer.isValid { pending.append((entry.timer, ms + entry.period, entry.period)) }
        }
    }

    /// An independent, closed SINGLE file for every experiment. Only the
    /// synthetic temperament and life inputs are fixed before reopening.
    @MainActor final class CompanionRun {
        let suite: SelfTest
        let scene = CompanionScene()
        let app: DesktopController
        let seed: Int
        let file: URL
        let size: Int
        let left: Bool
        let width: Int
        var ms: Int { scene.ms }
        var engine: Engine { app.engine }
        var frame: PvFrameEx { engine.frame }
        var event: UInt32 { frame.event }
        var state: PvCompanionState { engine.companion() ?? PvCompanionState(token: 0, ticket: 0, phase: .max, enabled: 0, left_ms: 0, count: 0) }
        var phase: UInt32 { state.phase }
        var ledge: PvLedgeState { engine.ledgeState ?? PvLedgeState(token: 0, phase: .max, directions: 0, contact_ms: 0, reserved: 0) }
        var trace = [String]()
        var pictures = [[String: Any]]()
        var stageStart = 0
        var history = [UInt32]()
        var arrival = 0
        var name: String { engine.preview ? "preview" : suite.art.pack.text(PV_TEXT_ID) == Builtin.starmoon.rawValue ? "star" : "qingya" }
        var direction: String { left ? "left" : "right" }

        init(_ suite: SelfTest, _ temp: URL, seed: Int, size: Int = 96, left: Bool = true,
             cross: Bool = false, energy: Int = 90, interval: Double = 0.5,
             preview: Bool = false, mask: UInt32 = 7) throws {
            self.suite = suite
            self.seed = seed
            self.size = size
            self.left = left
            width = left || cross ? 1000 : 400
            file = temp.appendingPathComponent(UUID().uuidString + ".sqlite3")
            let clock = scene.clock
            let path = file
            func open() throws -> Engine {
                try Engine(art: suite.art, storage: preview ? .preview : .single(path),
                           uptime: { clock.uptime }, calendarClock: clock.calendar)
            }
            let engine: Engine
            if preview {
                engine = try open()
                try suite.expect(engine.sync(0) && engine.save(name: "合成", renaming: false), "临时包领养失败")
            } else {
                do {
                    let blank = try Engine.localIdentity(file)
                    let first = try open()
                    try suite.expect(blank == nil && first.sync(0) && first.save(name: "合成", renaming: false) &&
                                     first.sync(PV_HOST_EXIT), "新档领养失败")
                }
                do {
                    var db: OpaquePointer?
                    defer { sqlite3_close(db) }
                    let sql = """
                        BEGIN;
                        UPDATE pet SET seed=\(seed), mood=85, habit=12;
                        UPDATE pet_life SET rng_state=\(seed), energy=\(energy), play_habit=12;
                        COMMIT;
                        """
                    try suite.expect(sqlite3_open_v2(file.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK &&
                                     sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK && sqlite3_total_changes(db) == 2,
                                     "合成档性格种子写入失败")
                }
                let identity = try Engine.localIdentity(file)
                engine = try open()
                try suite.expect(engine.identity == identity && engine.sync(0) && engine.life?.mood == 85 &&
                                 engine.life?.energy == UInt32(energy) && engine.life?.play_habit == 12 &&
                                 engine.life?.quiet_left_ms == 0 && engine.life?.reward_left_ms == 0, "重启输入不符")
            }
            if size == 104 { engine.send(.size104) }
            let area = CGRect(x: 0, y: 0, width: width, height: 720)
            let desktop = Desktop(top: 720, displays: [.init(id: 1, frame: area, usable: area)])
            engine.bounds(area)
            if cross {
                let split = left ? 486.0 : 760.0
                scene.rows = [PvWindow(id: 1, left: 32, top: 360, right: split, bottom: 685),
                              PvWindow(id: 2, left: split+28, top: 360, right: 968, bottom: 685)]
            }
            scene.engine = engine
            app = DesktopController(engine: engine, testDesktop: desktop, testSignals: scene.input.signals,
                                    testSnapshot: { [scene] _ in .init(windows: scene.input.cover, reliable: scene.input.reliable) },
                                    testScene: scene.read, testLimits: .init(doubleClick: interval, movement: 6),
                                    testTimers: scene.timers, previewFixture: preview)
            app.start(recover: preview)
            try check(state.enabled == mask && engine.companionAbilities == mask && phase == PV_COMPANION_PHASE_IDLE &&
                      engine.support == 0 && frame.size == Double(size) && !app.panel.isVisible && !app.panel.canBecomeKey &&
                      !app.panel.canBecomeMain && app.panel.styleMask.contains(.nonactivatingPanel) &&
                      app.pet.acceptsFirstMouse(for: nil) && !app.panel.ignoresMouseEvents && !app.proactive.active &&
                      app.pet.accessibilityHelp() == engine.speech.help, "启动、能力或非激活边界，预期 \(mask) 实际 \(state.enabled)")
        }

        func check(_ ok: Bool, _ detail: String, line: Int = #line) throws {
            let tag = "\(name) \(size) \(direction) seed=\(seed) t=\(ms) [\(event)/\(frame.physical)] \(phase)/\(ledge.phase)"
            try suite.expect(ok, "\(tag) \(detail)", line: line)
        }

        func inspect() throws {
            if history.last != event { history.append(event) }
            guard !app.dormant else { return }
            try check(!frame.has(PV_FLAG_LEDGE_DUE | PV_FLAG_SCENE_DUE) && app.pet.tile == frame.tile &&
                      !app.panel.isVisible && !app.panel.isKeyWindow && !NSApp.isActive && NSApp.keyWindow == nil &&
                      !app.chain.visible && app.proactive.panel == nil && scene.input.idleReads == 0,
                      "漏答取样、实绘脱节、争抢提示或访问外部输入")
            if state.offering || state.listening {
                let wait = try suite.require(app.nextWake, "邀请或听拍时停钟")
                try check(wait <= 0.050_001 && app.pet.cue != nil && app.pet.cue == app.pet.paintedCue &&
                          frame.event == PV_EVT_POSE_BASE && frame.has(PV_FLAG_CAN_PAT) &&
                          !frame.has(PV_FLAG_INVITING | PV_FLAG_TRANSITION), "提示没画出或唤醒过慢")
            }
        }

        func run(_ duration: Int, until done: () -> Bool = { false }) throws {
            try check(duration >= 0, "负间隔 \(duration)")
            let end = ms + duration
            while ms < end && !done() {
                let next = try suite.require(scene.next, "清醒时钟停止 \(event) \(phase) \(ms)")
                let dt = min(end, max(ms, next)) - ms
                scene.advance(dt)
                let before = scene.fired
                if next <= end { try scene.fire() }
                else { app.advanceFrame() } // split one real wake at a requested measurement
                try check(dt > 0 || before < scene.fired, "调度空转")
                try inspect()
            }
        }

        func mouse(_ type: NSEvent.EventType, _ point: CGPoint? = nil, after dt: Int = 0, clicks: Int = 1,
                   stamp: TimeInterval? = nil) throws {
            scene.advance(dt)
            if type == .leftMouseDown { scene.buttonUp = false }
            if type == .leftMouseUp { scene.buttonUp = true }
            let p = point ?? center
            trace.append("\(ms) \(type.rawValue) \(clicks) \(p.x),\(p.y)")
            try suite.mouse(type, app, at: p, clicks: clicks, atTime: stamp ?? scene.clock.uptime)
        }

        var center: CGPoint {
            let r = app.desktop.flip(app.panel.frame)
            return CGPoint(x: r.minX + (frame.facing_left == 0 ? 0.55 : 0.45)*r.width, y: r.minY + 0.72*r.height)
        }

        func body(outside: Bool = false) throws -> CGPoint {
            let r = app.desktop.flip(app.panel.frame)
            for y in stride(from: size / 3, to: size - 1, by: 1) {
                for x in [size/2, size/3, 2*size/3] {
                    let p = CGPoint(x: x, y: size-y)
                    if app.pet.hitTest(p) === app.pet && (!outside || !app.companion.inside(p)) {
                        return CGPoint(x: r.minX + p.x, y: r.minY + CGFloat(y))
                    }
                }
            }
            throw PetError.test("找不到实体像素")
        }

        func first(_ goal: UInt32) throws {
            try run(150_000) { state.active }
            try check(phase == goal && ms >= 45_000 && (frame.facing_left != 0) == left &&
                      engine.support == 0 && frame.y == 720-frame.size, "首轮自玩或方向错误，预期 \(goal)")
            arrival = ms
        }

        func stop() throws {
            app.stop()
            try check(scene.currentTimers.isEmpty && app.pet.cue == nil && !app.panel.isVisible &&
                      !app.ticking && scene.input.idleReads == 0 && !NSApp.isActive, "结束后仍有定时器、活动窗口或提示")
        }
    }
}
