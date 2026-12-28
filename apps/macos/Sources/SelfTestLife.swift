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
        app.environmentChanged(Notification(name: NSWorkspace.screensDidSleepNotification))
        let silent = try require(engine.life, "挂起时缺少快照")
        try expect(engine.hostFlags == PV_HOST_ASLEEP && silent.flags & PV_LIFE_SILENT != 0 &&
                   engine.frame.next_ms == 0 && app.nextWake == nil, "休眠没有停表")
        report["silent_next_ms"] = engine.frame.next_ms
        clock.advance(4 * 3_600_000)
        app.advanceFrame()
        app.environmentChanged(Notification(name: NSWorkspace.screensDidWakeNotification))
        try expect(engine.hostFlags == PV_HOST_ASLEEP && clock.samples == samples + 1, "息屏与休眠重复结算")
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
        windows = []
        app.updateDisplays(base)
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
        try expect(engine.hostFlags == (PV_HOST_ASLEEP | PV_HOST_HIDDEN), "挂起掩码未聚合")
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
