import AppKit

extension SelfTest {
    /// The same SINGLE launch, controller, timer deadlines and native drawing
    /// used for a local adoption. Only the clock, geometry and file are fake.
    @MainActor final class RoamFixture {
        @MainActor final class Scene {
            let signals = TalkFixture()
            var clock: Clock { signals.clock }
            let desktop: Desktop
            let work: CGRect
            var windows: [PvWindow] = []
            weak var host: DesktopController?
            var reliable = true
            var cost = 0
            var activeFrom = 5000
            private(set) var probes: [Int] = []
            private(set) var passive: [Int] = []
            private let start: Int64
            var ms: Int { Int(clock.unixMS - start) }

            init(width: Int = 420, returning: Bool) {
                // Resume after an ordinary night away. The new process has
                // its own monotonic origin. Never rewind the saved calendar.
                if returning { signals.clock.unixMS += 8 * 3_600_000 }
                let display = Desktop.Display(id: 1, frame: CGRect(x: 0, y: 0, width: width, height: 800),
                                              usable: CGRect(x: 0, y: 60, width: width, height: 714))
                desktop = Desktop(top: 800, displays: [display])
                work = desktop.flip(display.usable)
                start = signals.clock.unixMS
            }

            func read(_ area: CGRect) -> WindowSnapshot.Result {
                if area == work || (host?.engine.support ?? 0) != 0 { passive.append(ms) }
                else { probes.append(ms) }
                let rows = ms >= activeFrom ? windows : []
                clock.advance(cost)
                return .init(windows: rows, reliable: reliable)
            }
        }

        let test: SelfTest
        let role: Builtin
        let scene: Scene
        let launch: LocalLaunch
        let app: DesktopController
        var engine: Engine { app.engine }
        var frame: PvFrameEx { engine.frame }
        var clock: Clock { scene.clock }
        var ms: Int { scene.ms }
        private var tiredOnLedge = 0
        var work: CGRect { scene.work }
        var foot: Double { test.art.pack.foot(frame.size) }
        var floor: Double { work.maxY - frame.size }
        var star: Bool { role == .starmoon }
        var prefix: String { star ? "star" : "qingya" }
        var id: String { "\(prefix) \(Int(frame.size))pt \(ms)ms [\(frame.event)/\(frame.tile)]" }

        init(_ test: SelfTest, role: Builtin, size: Int, file: URL, fresh: Bool, width: Int = 420) throws {
            self.test = test
            self.role = role
            let s = Scene(width: width, returning: !fresh)
            scene = s
            let root = try test.require(Bundle.main.resourceURL, "内置角色目录丢失")
            let before = try Engine.localIdentity(file)
            let session = LocalLaunch(file: file, root: root, fixedDisplay: s.desktop, signals: s.signals.signals,
                snapshot: { _ in .init(windows: s.signals.cover, reliable: s.signals.reliable) },
                testScene: s.read, uptime: { s.clock.uptime }, calendarClock: s.clock.calendar, quit: {})
            launch = session
            session.start()
            if fresh {
                let form = try test.require(session.form, "空档没有领养页")
                try test.expect(before == nil, "空档测试误用已有伙伴")
                try test.sendButtonAction(form.cards[role == .starmoon ? 0 : 1])
                try test.sendButtonAction(form.confirm)
            }
            app = try test.require(session.desktop, "未建立 SINGLE 宿主")
            s.host = app
            // Size is the only fixture preference. No drag, recovery, manual
            // program, motion override or other input drives the flight.
            if fresh && size == 104 { app.trigger(.size104) }
            try check(engine.identity?.packID == role.rawValue && (fresh || engine.identity == before) &&
                      frame.size == Double(size) && frame.reduced == 0 && frame.paused == 0 &&
                      engine.mode == PV_OPEN_SINGLE && engine.proactive.options == 0 &&
                      engine.speech.help.contains("自己飞上窗沿") && engine.speech.help.contains("键盘操作…") &&
                      engine.speech.help.contains("向左跳") && engine.speech.help.contains("向右跳") &&
                      app.pet.accessibilityHelp() == engine.speech.help &&
                      !app.panel.isVisible && !app.ticking, "身份、偏好、启动或隔离错误")
        }

        func check(_ ok: Bool, _ message: String, line: Int = #line) throws {
            try test.expect(ok, "\(id) \(message)", line: line)
        }

        func target(low: Bool = false, id: UInt64 = 71) -> PvWindow {
            let top = low ? floor + foot - frame.size / 3 : work.midY
            return PvWindow(id: id, left: 10, top: top, right: work.maxX - 10, bottom: work.maxY)
        }

        func advance(_ dt: Int) throws {
            // The visit clock only charges intervals that begin above the
            // energy threshold and outside RESTING. A nap can span many ticks.
            if engine.support != 0, let life = engine.life, life.energy < 35 || life.mind == PV_MIND_RESTING {
                tiredOnLedge += dt
            }
            clock.advance(dt)
            app.advanceFrame()
            if app.dormant { return }
            try test.observe(frame)
            try check(app.pet.tile == frame.tile && app.pet.facingLeft == (frame.facing_left != 0) &&
                      !frame.has(PV_FLAG_SCENE_DUE | PV_FLAG_LEDGE_DUE) && !app.panel.isVisible, "绘制、一次性请求或隐藏异常")
        }

        func run(_ duration: Int, until done: () -> Bool = { false }) throws {
            let end = ms + duration
            while ms < end && !done() {
                let wait = try test.require(app.nextWake, "\(id) 生产调度停表 busy=\(app.busy) next=\(frame.next_ms) held=\(app.gesture.isDown)")
                let step = Int((wait * 1000).rounded())
                try check(step > 0, "定时器空转")
                try advance(min(step, end - ms))
            }
        }

        /// Inspect the bitmap actually drawn by PetView, including mirroring.
        func image(_ name: String? = nil) throws -> Data {
            try check(!frame.has(PV_FLAG_TRANSITION), "误取过渡格")
            let pixelsWide = Int((frame.size * app.panel.backingScaleFactor).rounded())
            try check(app.pet.sprite === app.art.sprite(physical: frame.physical, pixels: pixelsWide) &&
                      app.pet.tile == frame.tile && app.pet.facingLeft == (frame.facing_left != 0), "实绘与原格不符")
            let rep = try test.capture(app.pet)
            let pixels = try test.require(rep.bitmapData, "实绘无像素")
            let side = Int(frame.size) * 2
            try check(rep.pixelsWide == side && rep.pixelsHigh == side && rep.samplesPerPixel == 4 &&
                      rep.hasAlpha && !rep.isPlanar, "实绘图裁切或透明通道错误")
            var visible = 0
            for y in 0..<side {
                for x in 0..<side where pixels[y * rep.bytesPerRow + x * 4 + 3] > 127 { visible += 1 }
            }
            try check(visible > side * side / 32 && visible < side * side * 9 / 10, "透明方格实绘为空或带背景")
            if let name { try test.write(rep, "roam/\(prefix)-\(name)") }
            return Data(bytes: pixels, count: rep.bytesPerRow * side)
        }

        func takeoff(low: Bool) throws {
            scene.windows = [target(low: low)]
            let ready = low ? PV_EVT_ROAM_HOP_READY : PV_EVT_ROAM_FLY_READY
            let code: UInt32 = (star ? 65 : 77) + (low ? 3 : 0)
            try run(10_000) { (PV_EVT_IDLE_LOOK...PV_EVT_IDLE_SURPRISE).contains(frame.event) }
            try check(ms <= 6000 && scene.probes.isEmpty && !frame.flying && engine.support == 0 &&
                      (PV_EVT_IDLE_LOOK...PV_EVT_IDLE_SURPRISE).contains(frame.event), "首次原地活动或过早找窗")
            try run(60_000 - ms) { frame.event == ready }
            try check(scene.probes.count == 2 && scene.probes[0] >= 25_000 &&
                      scene.probes[1] - scene.probes[0] == 350 && frame.event == ready &&
                      frame.action == code && !frame.flying, "未按时复核并准备 low=\(low) probes=\(scene.probes) support=\(engine.support) E=\(engine.life?.energy ?? 0)")
            let energy = engine.life?.energy
            let pose = try image()
            try run(619)
            try check(frame.event == ready && !frame.flying && scene.probes.count == 2 &&
                      engine.life?.energy == energy, "提前起飞或扣能")
            let final = try image()
            try check(pose != final, "准备未实际换画")
            try advance(1)
            try check(scene.probes.count == 3 && scene.probes[2] - scene.probes[1] == 620 &&
                      frame.event == ready + 1 && frame.action == code + 1 &&
                      frame.has(PV_FLAG_ROAM_AIR) && frame.flying &&
                      engine.life?.energy == energy.map { $0 - (low ? 6 : 10) }, "第三拍、起飞原格或扣能错误")
        }

        func visit(low: Bool, save: Bool) throws {
            try takeoff(low: low)
            let target = self.target(low: low)
            let start = frame.rect.midX
            let event = frame.event
            let rise = try image(save && !low ? "rise" : nil)
            let tile = frame.tile
            try run(600) { frame.tile != tile || frame.event != event }
            let next = try image()
            try check(frame.event == event && next != rise && frame.y < floor, "离地未真实上升或未换画")
            try run(4000) { frame.event != event }
            try check(frame.event == event + 1 && frame.has(PV_FLAG_ROAM_AIR), "未切入下降")
            let down = try image()
            try run(40)
            let other = try image()
            try check(frame.event == event + 1 && down != other, "下降两张原格未显示")
            try run(1000) { !frame.flying }
            let contact = ms
            try check(contact <= 60_000 && engine.support == target.id && frame.event == PV_EVT_LAND_CATCH_LEDGE &&
                      !frame.has(PV_FLAG_ROAM_AIR) && abs(frame.y + foot - target.top) < 0.001 &&
                      work.contains(frame.rect), "未及时落到安全脚线")
            let body = frame.size * 5 / 6
            let inset = (frame.size - body) / 2
            let margin = min(frame.rect.minX + inset - target.left, target.right - frame.rect.maxX + inset)
            try check(abs(margin - 0.09 * body) < 0.001 &&
                      (frame.rect.midX - work.midX) * (start - work.midX) >= 0,
                      "落点没有贴近同侧安全段端点")
            let samples = scene.probes.dropFirst(2)
            try check(samples.count > 2 && zip(samples, samples.dropFirst()).allSatisfy { $1 - $0 >= 60 },
                      "自主飞行按帧枚举或接触重复采样")
            try run(349)
            try check(engine.support == target.id && engine.life?.quiet_left_ms == 0, "落地误入手放保护")
            try run(5000) {
                (PV_EVT_IDLE_LOOK...PV_EVT_IDLE_SURPRISE).contains(frame.event) && !frame.has(PV_FLAG_TRANSITION)
            }
            try check((PV_EVT_IDLE_LOOK...PV_EVT_IDLE_SURPRISE).contains(frame.event) &&
                      engine.support == target.id && ms - contact >= 3000, "上窗后缺少原地小事")
            _ = try image(save && !low ? "rest" : nil)
            try run(180_000) { engine.support == 0 || ms - contact - tiredOnLedge > 80_000 }
            let awake = ms - contact - tiredOnLedge
            try check((35_000...80_000).contains(awake) && frame.flying &&
                      scene.passive.last == ms && scene.passive.suffix(2).first != ms,
                      "返程时机或承托复核错误，合格等待 \(awake)，疲劳 \(tiredOnLedge)，承托 \(engine.support)")
            let departure = frame.rect.midX
            scene.windows[0].top += 25
            try run(6000) { !frame.flying }
            try check(engine.support == 0 && abs(frame.y - floor) < 0.001 && work.contains(frame.rect) &&
                      (frame.rect.midX - departure) * (departure - work.midX) >= 0,
                      "返程重勾原窗、向内横穿或未归地")
            try check(scene.signals.idleReads == 0 && !app.proactive.active, "自主运动越权采集空闲信号")
        }
    }
}

extension SelfTest {
    func testRoam(in temp: URL) throws {
        let folder = output.appendingPathComponent("roam")
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        var runs = [Set<String>]()
        var packs = [String]()
        var sizes = Set<Int>()
        for role in Builtin.allCases {
            let suite = role == .starmoon ? self : SelfTest(art: try Artwork.bundled(role), output: output)
            if role == .qingya { try suite.testQingyaSheet() }
            packs.append(role.directory)
            for size in [96, 104] {
                var proofs = Set<String>()
                let file = temp.appendingPathComponent("roam-\(role.directory)-\(size).sqlite3")
                for fresh in [true, false] {
                    let f = try RoamFixture(suite, role: role, size: size, file: file, fresh: fresh)
                    defer { f.launch.stop() }
                    sizes.insert(Int(f.frame.size))
                    try f.visit(low: !fresh, save: size == 104)
                    proofs.formUnion([fresh ? "flight" : "hop", "stay", "depart", "privacy"])
                }
                let edges = try PlayFixture(suite, role: role, size: size,
                                            in: temp.appendingPathComponent("edges"))
                defer { edges.app.stop() }
                try edges.testEdges(save: size == 104)
                proofs.insert("edges")
                try suite.testAnswers(role, size: size, in: temp)
                proofs.insert("answers")
                runs.append(proofs)
            }
            includeAssertions(from: suite)
        }
        func extra(_ work: (RoamFixture) throws -> Void) throws {
            let f = try interruptedFixture(in: temp)
            defer { f.launch.stop() }
            try work(f)
        }
        var failures = Set<String>()
        try extra { try $0.checkEmptyAndBlocked() }
        try testRestBeforeFlight(in: temp)
        try extra { try $0.checkSpaceAndCover() }
        failures.insert("blocked")
        for dt in [80, 150, 151, 200] { try extra { try $0.checkLate(dt) } }
        failures.insert("stale")
        try extra { try $0.checkLedgeFailure() }
        try extra { try $0.checkLowerWindow() }
        failures.insert("fallback")
        try extra { try $0.checkManualWindow() }
        try extra { try $0.checkTakeover() }
        try extra { try $0.checkBoundaries() }
        try expect(runs.count == 4 && sizes.sorted() == [96, 104] && packs == ["starmoon", "qingya"], "自主回放漏项")
        var report: [String: Any] = ["api": 1, "events": CharacterPack.bundledEvents.count,
                                     "sizes": sizes.sorted(), "packs": packs]
        for key in ["flight", "hop", "stay", "depart", "privacy", "edges", "answers"] {
            let verified = runs.allSatisfy { $0.contains(key) }
            try expect(verified, "自主回放缺少 \(key)")
            report[key] = verified
        }
        for key in ["stale", "blocked", "fallback"] {
            try expect(failures.contains(key), "缺少反例 \(key)")
            report[key] = failures.contains(key)
        }
        facts["roam"] = report
    }
}
