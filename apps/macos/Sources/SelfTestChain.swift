import AppKit

extension SelfTest {
    struct Route {
        let first: CGPoint
        let at: CGPoint
        let mark, opening: UInt32
        let ms: Int
        let beats: [UInt32]
        let times: [Int]
        let still: UInt32
        var pair: Bool { mark == PV_CHAIN_MARK_FEATHER || mark == PV_CHAIN_MARK_DROP }
        var event: UInt32 { pair ? PV_EVT_CHAIN_PAIR : PV_EVT_CHAIN_REPEAT }
        var name: String { pair ? "pair" : "repeat" }

        static func routes(_ role: Builtin) -> [Route] {
            // Independent atlas-space oracle. Both paws are real targets.
            if role == .starmoon {
                let paw = CGPoint(x: 95, y: 223)
                return [
                    Route(first: CGPoint(x: 65, y: 156), at: paw, mark: 1, opening: 25, ms: 1000,
                          beats: [113,259,100,95], times: [160,650,200,110], still: 259),
                    Route(first: paw, at: paw, mark: 2, opening: 2, ms: 400,
                          beats: [150,260,152,136,95], times: [120,520,160,220,100], still: 260)
                ]
            }
            let boot = CGPoint(x: 127.5, y: 227.5)
            return [
                Route(first: CGPoint(x: 75, y: 184), at: CGPoint(x: 128.5, y: 80.5), mark: 3, opening: 31, ms: 2440,
                      beats: [202,203,204,7,6], times: [175,215,530,140,110], still: 204),
                Route(first: boot, at: boot, mark: 4, opening: 13, ms: 915,
                      beats: [205,206,207,4,5,6], times: [170,390,275,90,90,115], still: 206)
            ]
        }
    }

    @MainActor final class ChainRun {
        let suite: SelfTest
        let role: Builtin
        let size: Int
        let left, hz60: Bool
        let nativeLeft: Bool
        let source = TalkFixture()
        var clock: Clock { source.clock }
        let app: DesktopController
        var engine: Engine { app.engine }
        var frame: PvFrameEx { engine.frame }
        var state: PvChainState? { engine.chainState }
        var time: Int { Int((clock.uptime * 1000).rounded()) }
        var key: String { "\(role == .starmoon ? "star" : "qingya")-\(size)-\(left ? "left" : "right")" }
        var record: Bool { !hz60 && size == 104 && !left }

        init(_ suite: SelfTest, role: Builtin, size: Int, left: Bool, hz60: Bool = false,
             storage: Engine.Storage = .preview, limits: PetGesture.Limits = .synthetic,
             nativeLeft: Bool = false) throws {
            self.suite = suite
            self.role = role
            self.size = size
            self.left = left
            self.hz60 = hz60
            self.nativeLeft = nativeLeft
            let fixture = source, clock = source.clock
            let engine = try Engine(art: suite.art, storage: storage, uptime: { clock.uptime },
                                    calendarClock: clock.calendar)
            if engine.epoch == 0 { try suite.expect(engine.save(name: "", renaming: false), "接龙夹具领养失败") }
            app = DesktopController(engine: engine, testDesktop: suite.base, testSignals: fixture.signals,
                                    testPresenter: fixture.present,
                                    testSnapshot: { _ in .init(windows: fixture.cover, reliable: fixture.reliable) },
                                    testWindows: { _ in fixture.ledges }, testLimits: limits)
            app.start(recover: true)
            if size == 104 { app.trigger(.size104) }
            try face()
        }

        func face() throws {
            let area = suite.base.flip(suite.base.displays[0].usable)
            engine.drag(to: CGPoint(x: 500, y: area.maxY - CGFloat(size) - 40))
            engine.release(velocity: CGPoint(x: left != nativeLeft ? -450 : 450, y: 0))
            clock.advance(800)
            try suite.expect(engine.step(800), "接龙夹具无法落地")
            app.trigger(.sit)
            try ready()
        }

        func check(_ valid: Bool, _ reason: String, line: Int = #line) throws {
            try suite.expect(valid, "\(key) \(time) ms \(frame.event)/\(frame.tile) \(reason)", line: line)
        }

        func ready() throws {
            for _ in 0..<20 where frame.has(PV_FLAG_TRANSITION) { try advance(Int(frame.next_ms)) }
            try check(frame.event == PV_EVT_POSE_BASE && frame.size == Double(size) && frame.zone_set != 0 &&
                      app.pet.facingLeft == left && !app.panel.isVisible && !app.ticking,
                      "基础格、朝向、尺寸或可见性异常")
        }

        func point(_ p: CGPoint) -> CGPoint {
            let rect = app.desktop.flip(app.panel.frame)
            return CGPoint(x: rect.minX + rect.width * (left ? 256 - p.x : p.x) / 256,
                           y: rect.minY + rect.height * p.y / 256)
        }

        func mouse(_ type: NSEvent.EventType, _ p: CGPoint, clicks: Int = 1) throws {
            try suite.mouse(type, app, at: point(p), clicks: clicks, atTime: clock.uptime)
        }

        func advance(_ duration: Int, until done: () -> Bool = { false }) throws {
            let end = time + duration
            while time < end && !done() {
                guard let gap = app.nextWake else { clock.advance(end - time); break }
                let dt = hz60 ? [16,17,17][min(2, (time % 50) / 16)] : Int((gap * 1000).rounded())
                try check(dt > 0, "调度器空转")
                clock.advance(min(end - time, dt))
                app.advanceFrame()
            }
        }

        func press(_ p: CGPoint) throws -> TouchTicket {
            try mouse(.leftMouseDown, p)
            try check(app.gesture.isDown && app.pet.pressed && !app.chain.visible, "实体按下没有收标或持票")
            try mouse(.leftMouseUp, p)
            return try suite.require(app.gesture.pendingTouch, "\(key) 实体缺少按下凭据")
        }

        func confirm(_ ticket: TouchTicket) throws {
            let deadline = try suite.require(app.gesture.deadline, "没有双击期限")
            let wait = Int(((deadline - clock.uptime) * 1000).rounded())
            let mood = frame.mood
            try check(wait > 1, "单击被抢先确认")
            try advance(wait - 1)
            app.settleClick(at: deadline - 0.001)
            try check(app.gesture.pendingTouch == ticket && mood == frame.mood, "双击窗口未关就结算")
            clock.advance(1)
            app.advanceFrame()
            app.settleClick(at: deadline)
            try check(app.gesture.deadline == nil && pv_commit_touch(engine.handle, ticket.token) == PV_PACK_REJECTED,
                      "单击票可重放")
        }

        func begin(_ rule: Route) throws {
            let initial = frame.mood
            try confirm(press(rule.first))
            try check(frame.action == rule.opening && frame.event == PV_EVT_TOUCH_PART &&
                      frame.mood >= initial && !app.chain.visible && state?.phase == 0, "首击没有按部位播放")
        }

        @discardableResult
        func show(_ rule: Route) throws -> PvChainState {
            try begin(rule)
            let start = time
            try advance(rule.ms - 1)
            try check(frame.event == PV_EVT_TOUCH_PART && !app.chain.visible && state?.phase == 0,
                      "首段尚未播完便亮标")
            try advance(1)
            for _ in 0..<10 where frame.has(PV_FLAG_TRANSITION) {
                try check(frame.zone_set == 0 && !app.chain.visible, "回位过渡可触或提前展示")
                try advance(Int(frame.next_ms))
            }
            let shown = try suite.require(state, "提示状态不可读")
            try check(time - start >= rule.ms && time - start <= rule.ms + 350 && frame.idle && frame.zone_set != 0 &&
                      shown.phase == PV_CHAIN_PHASE_SHOWN && shown.token != 0 && shown.left_ms == 6000 &&
                      shown.event == rule.event && shown.mark == rule.mark &&
                      shown.u == (left ? 256-rule.at.x : rule.at.x)/256 && shown.v == rule.at.y/256 &&
                      app.chain.visible && app.chain.hint?.drawn == true && app.chain.panel?.ignoresMouseEvents == true,
                      "实绘提示、镜像或时序不符 \(shown)")
            return shown
        }

        func privacy() throws {
            try check(!app.panel.isVisible && !app.ticking && !app.proactive.active && app.proactive.panel == nil &&
                      app.chain.panel?.isVisible != true && app.chain.panel?.canBecomeKey != true &&
                      app.chain.panel?.canBecomeMain != true && source.idleReads == 0 && source.draws == 0 &&
                      !NSApp.isActive && NSApp.keyWindow == nil, "读取空闲、取得焦点或显示了窗口")
        }
    }
}
