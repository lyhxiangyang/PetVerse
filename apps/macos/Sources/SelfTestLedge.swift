import AppKit
import SQLite3

extension SelfTest {
    /// The host still owns all input, rendering, deadlines and geometry
    /// requests. Only the clock, desktop, temperament seed and file are fake.
    @MainActor final class LedgeFixture {
        @MainActor final class Scene {
            let input = TalkFixture()
            var rows: [PvWindow] = []
            var reliable = true
            var cost = 0
            var reads = 0
            var observations = [UInt32]()

            init() {
                input.clock.unixMS = 1_704_099_600_000
                input.clock.offset = 0
            }

            func read(_ area: CGRect) -> WindowSnapshot.Result {
                reads += 1
                input.clock.advance(cost)
                return .init(windows: rows, reliable: reliable)
            }
        }

        let suite: SelfTest
        let role: Builtin
        let left: Bool
        let hz60: Bool
        let scene: Scene
        let app: DesktopController
        let size: Double
        var clock: Clock { scene.input.clock }
        var time: Int { Int(clock.unixMS - 1_704_099_600_000) }
        var engine: Engine { app.engine }
        var frame: PvFrameEx { engine.frame }
        var event: UInt32 { frame.event }
        var foot: CGFloat { suite.art.pack.foot(size) }
        var bodyWidth: CGFloat { size * 5 / 6 }
        var prefix: String { role == .starmoon ? "star" : "qingya" }
        var proofs = Set<String>()
        var seen = Set<UInt32>()
        var record = false
        var phase: UInt32? { engine.ledgeState?.phase }
        var landing = 0

        init(_ suite: SelfTest, role: Builtin, size: Int, left: Bool, hz60: Bool,
             file: URL, seed: Int) throws {
            self.suite = suite
            self.role = role
            self.size = CGFloat(size)
            self.left = left
            self.hz60 = hz60
            let scene = Scene()
            self.scene = scene
            let clock = scene.input.clock
            let area = CGRect(x: 0, y: 0, width: 1000, height: 720)
            let desktop = Desktop(top: 720, displays: [.init(id: 1, frame: area, usable: area)])
            func open() throws -> Engine {
                try Engine(art: suite.art, storage: .single(file), uptime: { clock.uptime }, calendarClock: clock.calendar)
            }
            do {
                let initial = try open()
                try suite.expect(initial.sync(0) && initial.save(name: "", renaming: false) && initial.sync(PV_HOST_EXIT),
                                 "窗沿夹具领养失败")
            }
            // Only the closed, newly adopted fixture is seeded. No runtime
            // energy, mood, behavior, position or scene state is injected.
            do {
                var db: OpaquePointer?
                defer { sqlite3_close(db) }
                let sql = "BEGIN; UPDATE pet SET seed=\(seed); UPDATE pet_life SET rng_state=\(seed); COMMIT;"
                try suite.expect(sqlite3_open_v2(file.path, &db, SQLITE_OPEN_READWRITE, nil) == SQLITE_OK &&
                                 sqlite3_exec(db, sql, nil, nil, nil) == SQLITE_OK, "窗沿夹具种子未写入")
            }
            let identity = try Engine.localIdentity(file)
            let engine = try open()
            try suite.expect(engine.identity == identity && engine.sync(0), "重开正式合成档失败")
            if size == 104 { engine.send(.size104) }
            engine.bounds(area)
            if seed == 20 {
                var elapsed = 0
                while elapsed < 116_000 {
                    let step = hz60 ? [16, 17, 17][min(2, (elapsed % 50) / 16)] : max(1, Int(engine.frame.next_ms))
                    let dt = min(116_000 - elapsed, step)
                    clock.advance(dt)
                    try suite.expect(engine.step(UInt32(dt)), "普通清醒轨迹步进失败")
                    elapsed += dt
                }
                try suite.expect(engine.life?.mind == PV_MIND_RESTING && (engine.life?.energy ?? 100) < 35,
                                 "清醒预跑后没有进入小憩")
            } else if seed == 4 {
                try suite.expect(engine.sync(PV_HOST_ASLEEP), "休眠同步失败")
                clock.advance(1_500_000)
                try suite.expect(engine.sync(0) && (engine.life?.energy ?? 0) >= 75, "休眠后精力不足")
            }
            app = DesktopController(engine: engine, testDesktop: desktop, testSignals: scene.input.signals,
                                    testSnapshot: { _ in .init(windows: scene.rows, reliable: scene.reliable) },
                                    testScene: scene.read, testObservation: { scene.observations.append($0) })
            app.start()
            try check(engine.mode == PV_OPEN_SINGLE && frame.size == self.size && !app.panel.canBecomeKey &&
                      !app.panel.isVisible && !app.ticking && engine.support == 0 && scene.reads == 0 &&
                      phase == PV_LEDGE_PHASE_IDLE && app.engine.identity?.packID == role.rawValue,
                      "重启时泄漏场景、取得焦点或主动读窗")
        }

        func check(_ ok: Bool, _ message: String, line: Int = #line) throws {
            let key = "\(prefix) \(Int(size)) \(left ? "左" : "右") \(hz60 ? "60Hz" : "next") \(time) ms"
            try suite.expect(ok, "\(key) [\(event)/\(frame.tile)] \(message)", line: line)
        }

        func tick(_ ms: Int) throws {
            clock.advance(ms)
            app.advanceFrame()
            guard !app.dormant else { return }
            try check(!frame.has(PV_FLAG_LEDGE_DUE | PV_FLAG_SCENE_DUE) && !app.ticking &&
                      !app.panel.isVisible && app.pet.tile == frame.tile, "截止未同步处理或实绘脱节")
        }

        func run(_ duration: Int, until done: () -> Bool = { false }) throws {
            let end = time + duration
            while time < end && !done() {
                let dt: Int
                if hz60 {
                    let now = time % 50
                    dt = (now < 16 ? 16 : (now < 33 ? 33 : 50)) - now
                } else {
                    let wait = try suite.require(app.nextWake, "\(prefix) \(time) ms 动作 \(event) 意外停表")
                    dt = Int((wait * 1000).rounded())
                }
                try check(dt > 0, "调度空转")
                try tick(min(end - time, dt))
            }
        }

        func body() throws -> CGPoint {
            let box = app.desktop.flip(app.panel.frame)
            for dy in 0..<Int(size / 2) {
                for y in [size / 2 + CGFloat(dy), size / 2 - CGFloat(dy)] {
                    let local = CGPoint(x: size / 2, y: y)
                    if app.pet.hitTest(local) === app.pet {
                        return CGPoint(x: box.midX, y: box.maxY - y)
                    }
                }
            }
            throw PetError.test("无可抓取的主体")
        }

        func mouse(_ type: NSEvent.EventType, _ point: CGPoint, delay: Int = 0) throws {
            clock.advance(delay)
            try suite.mouse(type, app, at: point, atTime: clock.uptime)
        }

        func place(_ rows: [PvWindow], center: Double, top: Double) throws {
            scene.rows = rows
            let p = try body(), rect = app.desktop.flip(app.panel.frame)
            let x = center - size / 2 + p.x - rect.minX
            let y = (rows.isEmpty ? 720 - size : top - foot + 3) + p.y - rect.minY
            try mouse(.leftMouseDown, p)
            try mouse(.leftMouseDragged, CGPoint(x: x, y: 240 + p.y - rect.minY), delay: 180)
            try mouse(.leftMouseDragged, CGPoint(x: x, y: y), delay: 48)
            try mouse(.leftMouseUp, CGPoint(x: x, y: y), delay: 48)
            try check(!app.gesture.isDown && (rows.isEmpty ? engine.support == 0 :
                       engine.support == 1 && event == PV_EVT_LAND_PLACE_LEDGE), "手放未接指定脚线")
            try run(350)
            landing = time
            try check(engine.life?.quiet_left_ms == 300_000 && !frame.flying, "落稳后未获得五分钟保护")
        }

        func beat(_ code: UInt32, _ name: String, saveFirst: Bool = false) throws {
            let pair = try suite.require(suite.art.pack.ledgePair(code), "缺少直接绑定的前两格")
            func image(_ index: Int, save: Bool) throws -> Data {
                try check(event == code && frame.physical == pair[index] && frame.next_ms > 0 &&
                          !frame.has(PV_FLAG_TRANSITION) && app.pet.facingLeft == left, "\(name) 第 \(index+1) 拍、朝向或时长错误")
                let rep = try suite.capturePose(app)
                let bytes = try suite.require(rep.bitmapData, "无实绘像素")
                let n = Int(size) * 2
                try check(rep.pixelsWide == n && rep.pixelsHigh == n && rep.hasAlpha &&
                          rep.samplesPerPixel == 4 && !rep.isPlanar, "实绘尺寸或透明格式异常")
                var visible = 0
                for row in 0..<n {
                    for col in 0..<n where bytes[row * rep.bytesPerRow + 4 * col + 3] > 127 { visible += 1 }
                }
                try check(visible > n*n/32 && visible < n*n*9/10 &&
                          app.pet.hitTest(CGPoint(x: 0.5, y: size - 0.5)) == nil, "整格透明、裁切或透明角命中")
                if record && save { try suite.write(rep, "ledge/\(prefix)-\(name)") }
                return Data(bytes: bytes, count: rep.bytesPerRow * n)
            }
            let initial = time
            let a = try image(0, save: saveFirst)
            try run(117) { event != code || frame.physical != pair[0] }
            // Keep the first two pixel assertions even when a later beat
            // shows the star, water drop or folded wings more clearly.
            let feature = code == PV_EVT_LEDGE_FISH ? 4 :
                ([PV_EVT_LEDGE_HIDE, PV_EVT_LEDGE_NAP, PV_EVT_CORNER_NEST].contains(code) ? 2 : 1)
            let b = try image(1, save: !saveFirst && feature == 1)
            try check(a != b && time > initial, "\(name) 两拍实绘相同")
            if feature > 1 {
                for _ in 2...feature {
                    let previous = frame.physical
                    try run(550) { frame.physical != previous || event != code }
                    try check(event == code && frame.physical != previous && frame.next_ms > 0 &&
                              !frame.has(PV_FLAG_TRANSITION) && app.pet.facingLeft == left, "未自然到达特征拍")
                }
                let shot = try suite.capturePose(app)
                if record { try suite.write(shot, "ledge/\(prefix)-\(name)") }
            }
            seen.insert(code)
        }

        func finish(_ code: UInt32) throws {
            try run(1_500) { event != code }
            try check(event != code, "动作超时")
        }
    }
}
