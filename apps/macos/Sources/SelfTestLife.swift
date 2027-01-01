import AppKit

extension SelfTest {
    /// All test modes use an injected day and UTC offset, including pack replay.
    /// Only the production entry point samples the system calendar.
    func makeEngine(storage: Engine.Storage, uptime: @escaping () -> TimeInterval) throws -> Engine {
        try Engine(art: art, storage: storage, uptime: uptime,
                   calendarClock: { (1_700_000_000_000 + Int64((uptime() * 1000).rounded()), 480) })
    }

    final class Clock {
        var uptime: TimeInterval = 100
        var unixMS: Int64 = 1_700_000_000_000
        var offset: Int32 = 480
        var samples = 0

        func calendar() -> (Int64, Int32) {
            samples += 1
            return (unixMS, offset)
        }

        func advance(_ ms: Int) {
            unixMS += Int64(ms)
            uptime += Double(ms) / 1000
        }
    }

    func lifeHost(_ clock: Clock, storage: Engine.Storage = .memory, desktop: Desktop? = nil,
                  coverage: ((CGRect) -> [PvWindow])? = nil) throws -> DesktopController {
        let engine = try Engine(art: art, storage: storage, uptime: { clock.uptime }, calendarClock: clock.calendar)
        let app = DesktopController(engine: engine, testDesktop: desktop ?? base, testCoverage: coverage)
        app.start()
        if let form = app.profile?.view {
            try expect(engine.life == nil && engine.hostFlags == 0, "未领养时伪造了生活状态")
            PackStage.mark(.confirm)
            form.confirm.performClick(nil)
        }
        try expect(engine.frame.hasPet && app.profile == nil && !app.panel.isVisible, "离屏领养或开档失败")
        for _ in 0..<150 where !engine.frame.idle && !app.dormant {
            let wait = try require(app.nextWake, "落地前意外停表")
            clock.advance(Int((wait * 1000).rounded()))
            app.advanceFrame()
        }
        try expect(app.dormant || engine.frame.idle, "领养后未落稳")
        return app
    }

    func testLife(in temp: URL) throws {
        var report: [String: Any] = ["api": pv_life_api_version(), "bytes": MemoryLayout<PvLifeSnapshot>.size]
        try testDays(&report)
        try testReunion(&report)
        try testEnvironment(&report)
        try testDisplaySleep(&report)
        try testLockedWake(in: temp, report: &report)
        try testReunionInput(in: temp, report: &report)
        try testReunionMenu(in: temp)
        try testInterruptions(in: temp, report: &report)
        try testLifeStorage(in: temp, report: &report)
        // Reached only after v4 ownership, native locks, rollback and corrupt-file rejection.
        facts["native_store"] = (report["user_version"] as? Int32) == 5 && report["wake_write_retried"] as? Bool == true
        try testStatus(in: temp, report: &report)
        facts["life"] = report
    }

    private func testDays(_ report: inout [String: Any]) throws {
        let clock = Clock()
        let start = clock.unixMS
        let app = try lifeHost(clock)
        defer { app.stop() }
        var days: [UInt32] = [], phases: [UInt32] = []
        // A later change of UTC offset must not move the adoption boundary.
        for day in [1, 90, 91, 365, 366, 2] {
            clock.unixMS = start + Int64(day - 1) * 86_400_000
            clock.offset = -720
            app.showInteraction()
            let snapshot = try require(app.engine.life, "打开本地互动后没有状态")
            days.append(snapshot.days)
            phases.append(snapshot.phase)
            app.closeInteraction()
        }
        try expect(days == [1, 90, 91, 365, 366, 366] && phases == [1, 1, 2, 2, 3, 3], "自然日、阶段或回拨错误")
        report["days"] = days
        report["phases"] = phases
    }

    private func testReunion(_ report: inout [String: Any]) throws {
        let clock = Clock()
        let app = try lifeHost(clock)
        defer { app.stop() }
        let engine = app.engine
        let origin = engine.frame.rect
        let before = try require(engine.life, "睡前缺少快照")
        let samples = clock.samples
        app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
        app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
        let silent = try require(engine.life, "挂起时缺少快照")
        try expect(engine.hostFlags == PV_HOST_ASLEEP && silent.flags & PV_LIFE_SILENT != 0 &&
                   engine.frame.next_ms == 0 && app.nextWake == nil, "休眠没有停表")
        report["silent_next_ms"] = engine.frame.next_ms
        clock.advance(4 * 3_600_000)
        app.advanceFrame()
        try expect(engine.hostFlags == PV_HOST_ASLEEP && clock.samples == samples + 1, "重复休眠被多次结算")
        app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        let awake = try require(engine.life, "唤醒时缺少快照")
        try expect(clock.samples == samples + 2 && awake.flags & PV_LIFE_REUNION_PENDING != 0 &&
                   awake.energy == 100 && awake.mood == before.mood && awake.calm_habit == before.calm_habit &&
                   awake.play_habit == before.play_habit, "重复唤醒或睡眠结算有误")
        var count = 0, dx: CGFloat = 0, active = false
        func sample(_ ms: Int) throws {
            clock.advance(ms)
            app.advanceFrame()
            let snapshot = try require(engine.life, "重逢缺少快照")
            let playing = snapshot.flags & PV_LIFE_REUNION_ACTIVE != 0
            if playing && !active { count += 1 }
            active = playing
            dx = max(dx, abs(engine.frame.x - origin.minX))
            try expect(engine.frame.y == origin.minY && engine.frame.mood == before.mood &&
                       app.interaction == nil && !app.panel.isVisible && app.pet.tile == engine.frame.tile,
                       "重逢抢占界面、移动、奖励或绘制错误")
        }
        try sample(749)
        try expect(!active && engine.frame.next_ms == 1, "重逢提前或计时漂移")
        try sample(1)
        try expect(active, "750 毫秒没有原地重逢")
        let clip = art.pack.text(PV_TEXT_CLIP_ID, engine.frame.clip)
        for _ in 0..<80 where active { try sample(Int(engine.frame.next_ms)) }
        try expect(!active && count == 1 && dx <= 1e-6 && engine.life?.flags == 0, "没有结束唯一一次原地重逢")
        app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        try sample(750)
        try expect(count == 1 && !active && clock.samples == samples + 2, "重复唤醒补播重逢")
        report["reunion_count"] = count
        report["reunion_dx"] = dx
        report["reunion_clip"] = clip
    }

    private func testEnvironment(_ report: inout [String: Any]) throws {
        let clock = Clock()
        let primary = base.displays[0], secondary = base.displays[1]
        let full = PvWindow(id: 1, rect: base.flip(primary.frame))
        let other = PvWindow(id: 2, rect: base.flip(secondary.frame))
        let maximized = PvWindow(id: 3, rect: base.flip(primary.usable))
        var windows = [other]
        let app = try lifeHost(clock, coverage: { _ in windows })
        defer { app.stop() }
        let engine = app.engine
        var visible: Bool { engine.hostFlags == 0 && app.nextWake != nil && !app.dormant }
        try expect(visible, "副屏全屏误隐藏主屏桌宠")
        report["other_screen_visible"] = visible
        windows = [maximized, full]
        app.checkCoverage()
        try expect(visible, "普通最大化或后方窗口被判为全屏")
        report["maximized_visible"] = visible
        let autoHide = Desktop.Display(id: 1, frame: primary.frame, usable: primary.frame)
        app.updateDisplays(Desktop(top: base.top, displays: [autoHide]))
        windows = [full]
        app.checkCoverage()
        try expect(visible, "自动隐藏菜单栏和程序坞时误判全屏")
        let nearFull = Desktop.Display(id: 1, frame: primary.frame, usable: primary.frame.insetBy(dx: 0, dy: 1))
        app.updateDisplays(Desktop(top: base.top, displays: [nearFull]))
        try expect(visible, "可用区只差一点时没有保留歧义")
        windows = []
        app.updateDisplays(base)
        let area = base.flip(primary.frame)
        let overlay = PvWindow(id: 4, rect: CGRect(x: 840, y: 80, width: 320, height: 180))
        let work = PvWindow(id: 5, rect: CGRect(x: 70, y: 100, width: 640, height: 460))
        let spanning = PvWindow(id: 6, rect: area.union(base.flip(secondary.frame)))
        let inset = PvWindow(id: 7, rect: area.insetBy(dx: 1, dy: 1))
        let outset = PvWindow(id: 8, rect: area.insetBy(dx: -1, dy: -1))
        let offset = PvWindow(id: 9, rect: area.offsetBy(dx: -1, dy: 1))
        let miss = PvWindow(id: 10, rect: area.offsetBy(dx: 1.01, dy: 0))
        var coverage: [String: Bool] = [:]
        for (name, stack, expected) in [
            ("inset", [inset], true), ("beyond", [miss], false), ("outset", [outset], true),
            ("spanning", [spanning], false), ("overlay", [other, overlay, offset], true),
            ("working", [overlay, work, full], false), ("maximized", [overlay, maximized, full], false)
        ] {
            windows = stack
            app.checkCoverage()
            let covered = engine.hostFlags == PV_HOST_FULLSCREEN && app.dormant && app.nextWake == nil
            try expect(expected ? covered : visible, "全屏几何或前后层级判断错误 \(name)")
            coverage[name] = covered
        }
        report["fullscreen_cases"] = coverage
        let origin = engine.frame.rect
        windows = [other, full]
        app.checkCoverage()
        let hidden = engine.hostFlags == PV_HOST_FULLSCREEN && app.dormant && app.nextWake == nil &&
                     engine.frame.next_ms == 0 && engine.frame.paused == 0
        try expect(hidden, "当前屏全屏未隐藏，或改动了暂停偏好")
        report["current_fullscreen_hidden"] = hidden
        app.showInteraction()
        app.trigger(.run)
        clock.advance(4 * 3_600_000)
        app.advanceFrame()
        try expect(app.interaction == nil && app.nextWake == nil, "静默期泄漏互动或唤醒")
        windows = []
        app.checkCoverage()
        try expect(visible && engine.frame.rect == origin, "退出全屏没有原地恢复")
        report["resumed"] = visible
        var count = 0
        for ms in [0, 749, 1, 750] {
            clock.advance(ms)
            app.advanceFrame()
            let state = try require(engine.life, "全屏恢复没有快照")
            if state.flags & (PV_LIFE_REUNION_ACTIVE | PV_LIFE_REUNION_PENDING) != 0 { count += 1 }
            try expect(engine.frame.rect == origin, "全屏静默时间被当作动画推进")
        }
        try expect(count == 0, "仅全屏触发了离线重逢")
        report["hidden_reunion_count"] = count

        app.updateVisibility(false)
        app.environmentChanged(Notification(name: NSWorkspace.sessionDidResignActiveNotification))
        app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
        try expect(engine.hostFlags == (PV_HOST_ASLEEP | PV_HOST_LOCKED | PV_HOST_HIDDEN), "挂起掩码未聚合")
        clock.advance(3_600_000)
        app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
        app.environmentChanged(Notification(name: NSWorkspace.sessionDidBecomeActiveNotification))
        try expect(app.nextWake == nil && engine.hostFlags == PV_HOST_HIDDEN, "仍遮挡时提前唤醒")
        app.updateVisibility(true)
        clock.advance(750)
        app.advanceFrame()
        try expect(visible && engine.life?.flags == 0, "遮挡期间的重逢被补播")
        app.updateDisplays(Desktop(top: 0, displays: []))
        try expect(app.nextWake == nil && engine.hostFlags == PV_HOST_HIDDEN, "无屏时没有停表")
        app.updateDisplays(Desktop(top: base.top, displays: [secondary]))
        try expect(visible && app.display?.id == secondary.id && secondary.usable.contains(app.panel.frame),
                   "拔屏后恢复位置无效")
        windows = [other]
        app.checkCoverage()
        try expect(app.dormant, "跨屏后仍按旧屏判断全屏")
        app.updateDisplays(base)
        app.trigger(.recover)
        try expect(visible && app.display?.id == primary.id, "找回没有重新判断可用屏")
        report["display_switch"] = app.display?.id == primary.id
    }
}

extension SelfTest {
    /// Only a machine sleep counts as time away. Exercise both notification
    /// orders and a wake while the display remains hidden.
    private func testDisplaySleep(_ report: inout [String: Any]) throws {
        let screenOff = NSWorkspace.screensDidSleepNotification, screenOn = NSWorkspace.screensDidWakeNotification
        let sleep = NSWorkspace.willSleepNotification, wake = NSWorkspace.didWakeNotification
        let hidden = PV_HOST_HIDDEN, asleep = PV_HOST_ASLEEP
        var greetings: [Bool] = []
        for scenario in 0...2 {
            let clock = Clock()
            let app = try lifeHost(clock)
            defer { app.stop() }
            let engine = app.engine
            let original = try require(engine.life, "息屏测试没有快照")
            func signal(_ name: Notification.Name, _ mask: UInt32) throws {
                app.environmentChanged(Notification(name: name))
                try expect(engine.hostFlags == mask && (app.nextWake == nil) == (mask != 0),
                           "睡眠事件交叠时静默掩码错误")
            }
            if scenario == 2 {
                try signal(sleep, asleep)
                try signal(screenOff, hidden | asleep)
            } else {
                try signal(screenOff, hidden)
                if scenario == 1 { try signal(sleep, asleep | hidden) }
            }
            clock.advance(3_600_000)
            if scenario == 2 {
                try signal(screenOn, asleep)
                try signal(wake, 0)
            } else {
                if scenario == 1 { try signal(wake, hidden) }
                try signal(screenOn, 0)
            }
            let restored = try require(engine.life, "屏幕点亮没有快照")
            try expect(restored.energy == (scenario == 0 ? original.energy : min(100, original.energy + 20)),
                       "仅息屏增加了精力或真正睡眠重复结算")
            clock.advance(750)
            app.advanceFrame()
            let state = try require(engine.life, "交叠唤醒没有快照")
            greetings.append(state.flags & PV_LIFE_REUNION_ACTIVE != 0)
            try expect(state.flags & PV_LIFE_REUNION_PENDING == 0 && app.interaction == nil, "重逢仍在排队或自动打开聊天")
        }
        try expect(greetings == [false, false, true], "息屏、隐藏唤醒或真正可见唤醒误判重逢")
        report["display_sleep_reunions"] = greetings
    }

    private func testReunionMenu(in temp: URL) throws {
        for (standing, delay) in [(true, 749), (false, 749), (true, 850), (false, 850)] {
            let clock = Clock()
            let file = try seededFile(in: temp, seed: 4)
            let app = try lifeHost(clock, storage: .file(file))
            defer { app.stop() }
            let engine = app.engine
            let seated = engine.frame.clip
            if standing {
                app.trigger(.stand)
                for _ in 0..<8 where engine.frame.has(PV_FLAG_TRANSITION) {
                    clock.advance(Int(engine.frame.next_ms))
                    app.advanceFrame()
                }
            }
            let before = engine.frame
            let panel = app.panel.frame
            try expect(before.idle && before.has(PV_FLAG_STANDING) == standing &&
                       !before.has(PV_FLAG_TRANSITION), "休眠前没有完成手动换姿")
            app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
            clock.advance(3_600_000)
            app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
            clock.advance(delay)
            app.advanceFrame()
            let awake = try require(engine.life, "打开菜单前没有快照")
            let pending = delay < 750
            try expect(awake.flags == (pending ? PV_LIFE_REUNION_PENDING : PV_LIFE_REUNION_ACTIVE) &&
                       (!pending || engine.frame.clip == before.clip), "打开菜单前的重逢状态或姿势错误")

            func check() throws {
                let after = try require(engine.life, "菜单打断后没有快照")
                let frame = app.pet.displayed
                try expect(frame.idle && frame.has(PV_FLAG_STANDING) == (pending && standing) &&
                           frame.clip == (pending ? before.clip : seated) && !frame.has(PV_FLAG_TRANSITION),
                           "仅开关菜单改变了原姿或未打断问候，站立 \(standing)，唤醒后 \(delay) 毫秒")
                try expect(after.flags == 0 && frame.rect == before.rect && app.panel.frame == panel &&
                           after.mood == awake.mood && after.energy == awake.energy &&
                           after.calm_habit == awake.calm_habit && after.play_habit == awake.play_habit &&
                           after.reward_left_ms == awake.reward_left_ms, "菜单打断后重逢补播、位置跳变或产生奖励")
            }
            try app.withMenu(inMenuBar: false) { menu in
                app.menuWillOpen(menu)
                try check()
                app.menuDidClose(menu)
            }
            try check()
            for ms in [1, 749] {
                clock.advance(ms)
                app.advanceFrame()
                try check()
            }
        }
    }

    private func testInterruptions(in temp: URL, report: inout [String: Any]) throws {
        let cases = ["pause", "reduce", "chat", "menu", "touch", "drag", "hidden"]
        for entry in cases {
            let clock = Clock()
            let file = try seededFile(in: temp, seed: 4)
            let app = try lifeHost(clock, storage: .file(file))
            defer { app.stop() }
            let engine = app.engine
            func longSleep() {
                app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
                clock.advance(3_600_000)
                app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
            }
            longSleep()
            clock.advance(entry == "menu" ? 749 : 750)
            app.advanceFrame()
            let state = try require(engine.life, "没有重逢候选或动作")
            let flag = entry == "menu" ? PV_LIFE_REUNION_PENDING : PV_LIFE_REUNION_ACTIVE
            try expect(state.flags & flag != 0, "打断前没有到达正确的重逢时刻")
            switch entry {
            case "pause", "reduce":
                let pause = entry == "pause"
                app.trigger(pause ? .pause : .reduceMotion)
                try expect(engine.frame.next_ms == 0 && app.nextWake == nil, "安静模式没有立即打断重逢")
                longSleep()
                try expect(engine.frame.next_ms == 0 && app.nextWake == nil && engine.life?.flags == 0,
                           "暂停或减弱动效时唤醒启动了重逢")
                try touchBody(app)
                try expect(engine.frame.has(PV_FLAG_PAT) && engine.frame.mood == state.mood + 5,
                           "安静模式丢失直接抚摸")
                app.trigger(pause ? .resume : .normalMotion)
            case "chat":
                app.showInteraction()
                try expect(engine.frame.event == PV_EVT_CHAT_OPEN && engine.life?.flags == 0 &&
                           app.interaction != nil, "主动互动没有立即打断重逢")
                clock.advance(740)
                app.advanceFrame()
                try expect(app.nextWake == nil && engine.frame.idle && app.interaction != nil,
                           "互动开场后没有停表")
                app.closeInteraction()
            case "menu":
                app.trackMenu(true)
                app.trackMenu(false)
            case "touch", "drag":
                let point = CGPoint(x: engine.frame.rect.midX, y: engine.frame.rect.midY)
                try mouse(.leftMouseDown, app, at: point)
                try expect(app.gesture.isDown && app.nextWake == nil, "重逢按下没有锁住姿势")
                if entry == "touch" {
                    try mouse(.leftMouseUp, app, at: point)
                    app.settleClick(at: try require(app.gesture.deadline, "重逢点击未保留确认期限"))
                    try expect(engine.frame.mood == state.mood + 5, "直接点击未能打断重逢并结算")
                } else {
                    try mouse(.leftMouseDragged, app, at: CGPoint(x: point.x - 90, y: point.y - 80))
                    try expect(engine.frame.has(PV_FLAG_HELD), "重逢没有让出拖动")
                    app.updateVisibility(false)
                    try expect(!app.gesture.isDown && app.gesture.deadline == nil && !app.pet.pressed,
                               "挂起后仍持有拖动或点击")
                    app.updateVisibility(true)
                }
            default:
                app.updateVisibility(false)
                app.updateVisibility(true)
            }
            let after = try require(engine.life, "打断后没有快照")
            try expect(after.flags & (PV_LIFE_REUNION_PENDING | PV_LIFE_REUNION_ACTIVE) == 0, "重逢未被打断 \(entry)")
            clock.advance(750)
            app.advanceFrame()
            try expect(engine.life?.flags == 0 && app.interaction == nil, "解除打断后重逢补播 \(entry)")
        }
        report["reunion_interruptions"] = cases
    }
}
