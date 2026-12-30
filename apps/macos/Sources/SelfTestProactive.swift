import AppKit
import SQLite3

extension SelfTest {
    /// Synthetic sources sit at the boundary of AppKit/Quartz. The controller,
    /// one-shot deadline, layout, buttons, storage and Rust session are real.
    @MainActor final class TalkFixture {
        let clock = Clock()
        var gate = PV_PRO_UNAVAILABLE
        var reliable = true
        var cover: [PvWindow] = []
        var ledges: [PvWindow] = []
        var idle: Double? = 29
        var reader = false
        var visible = true
        var paint = true
        var idleReads = 0
        var gateReads = 0
        var draws = 0
        var afterPaint: (() -> Void)?
        var nextIdle: (() -> Double?)?
        var keyChanged = false
        var exerciseNativeOrder = false
        var nonKeyOrders = 0

        init() { clock.unixMS = 1_700_013_600_000 } // 10:00 local
        var signals: ProactiveSignals {
            ProactiveSignals(session: {
                self.gateReads += 1
                return self.gate
            }, idle: {
                self.idleReads += 1
                if let next = self.nextIdle { return next() }
                return self.idle
            }, reader: { self.reader }, visible: { window in
                self.visible && (window is PetPanel || (window.contentView as? ProactiveView)?.drawn == true)
            })
        }

        func present(_ window: ProactivePanel) {
            guard paint, let view = window.contentView as? ProactiveView,
                  let image = view.bitmapImageRepForCachingDisplay(in: view.bounds) else { return }
            if exerciseNativeOrder && !window.manual {
                // Only our own panel, always below the desktop and clear
                // of the foreground. Use production ordering and focus checks.
                let bottom = Int(CGWindowLevelForKey(.minimumWindow)) + 2
                guard bottom < Int(CGWindowLevelForKey(.desktopWindow)),
                      !window.canBecomeKey, !window.canBecomeMain else { return }
                window.level = NSWindow.Level(bottom)
                window.collectionBehavior = [.canJoinAllSpaces, .stationary, .fullScreenAuxiliary, .ignoresCycle]
                window.ignoresMouseEvents = true
                window.present()
                if window.isVisible && !window.isKeyWindow { nonKeyOrders += 1 }
            }
            view.layoutSubtreeIfNeeded()
            view.cacheDisplay(in: view.bounds, to: image)
            draws += 1
            afterPaint?()
            if NSApp.isActive || NSApp.keyWindow != nil || window.isKeyWindow { keyChanged = true }
        }

        func advance(_ app: DesktopController, _ milliseconds: Int) {
            clock.advance(milliseconds)
            app.advanceFrame()
        }
    }

    func talkHost(_ fixture: TalkFixture, file: URL, reduced: Bool = true) throws -> DesktopController {
        let clock = fixture.clock
        let engine = try Engine(art: art, storage:.file(file), uptime:{ clock.uptime }, calendarClock:clock.calendar)
        let app = DesktopController(engine:engine, testDesktop:base, testSignals:fixture.signals,
            testPresenter:fixture.present,
            testSnapshot: { _ in WindowSnapshot.Result(windows:fixture.cover, reliable:fixture.reliable) },
            testWindows: { _ in fixture.ledges })
        app.start(recover:true)
        if reduced && engine.frame.reduced == 0 { app.trigger(.reduceMotion) }
        try expect(engine.frame.hasPet && engine.frame.idle && !app.panel.isVisible && !app.ticking,
                   "虚构档案启动或停靠失败")
        return app
    }

    func talkMenu(_ app: DesktopController, bar: Bool = false) -> NSMenu? {
        let menu = NSMenu()
        app.populate(menu, inMenuBar:bar)
        return menu.item(withTitle:"设置")?.submenu?.item(withTitle:"主动交流")?.submenu
    }

    func selectTalk(_ title: String, on app: DesktopController, bar: Bool = false, animate: Bool = true) throws {
        var entered = false
        try app.withMenu(inMenuBar: bar) { root in
            entered = true
            let menu = try require(root.item(withTitle: "设置")?.submenu?.item(withTitle: "主动交流")?.submenu, "缺少主动交流菜单")
            let entry = try require(menu.item(withTitle:title), "缺少主动交流选项 \(title)")
            try expect(entry.isEnabled, "菜单未启用 \(title)")
            if animate {
                menu.performActionForItem(at: menu.index(of:entry))
            } else {
                // Repeated catalogue setups use the very same installed action
                // and tracking lifecycle, without waiting for AppKit's highlight.
                let action = try require(entry.action, "菜单缺少操作 \(title)")
                try expect(entry.target === app && NSApp.sendAction(action, to: app, from: entry),
                           "菜单未发送操作 \(title)")
            }
        }
        try expect(entered, "主动交流管理入口失效")
    }

    func enableTalk(_ app: DesktopController, idle: Bool = true, animate: Bool = true) throws {
        try selectTalk("允许主动说话", on:app, animate: animate)
        if idle { try selectTalk("参考本机空闲时长", on:app, bar:true, animate: animate) }
        try expect(app.engine.proactive.options == (idle ? PV_PRO_ON | PV_PRO_IDLE : PV_PRO_ON),
                   "设置未生效")
    }

    func nextTalk(_ app: DesktopController, _ fixture: TalkFixture, within limit: Int) throws -> ProactiveView {
        let start = fixture.clock.unixMS
        while fixture.clock.unixMS - start < limit && app.proactive.view == nil {
            let wait = try require(app.nextWake, "主动交流意外停表 \(app.engine.proactive)")
            let ms = Int((wait * 1000).rounded())
            try expect(ms > 0 && ms <= limit, "主动调度间隔错误 \(ms)")
            fixture.advance(app, ms)
        }
        let view = try require(app.proactive.view, "合适时段未显示 \(app.engine.proactive)")
        try expect(app.engine.proactive.phase == PV_PRO_SHOWING && fixture.clock.unixMS - start <= limit &&
                   !view.manual && view.drawn && app.proactive.panel?.canBecomeKey == false, "未确认实显")
        try checkProactiveView(view)
        return view
    }

    func testProactive(in temp: URL) throws {
        let fixture = TalkFixture()
        let file = try seededFile(in:temp, seed:12)
        let app = try talkHost(fixture, file:file)
        defer { app.stop() }
        var report = [String:Any]()
        let engine = app.engine
        let state = engine.proactive
        try expect(state.available && !state.enabled && state.options == 0 && state.saved_options == 0 &&
                   state.next_ms == 0 && state.missed == 0 && state.token == 0 && app.nextWake == nil &&
                   fixture.idleReads == 0 && fixture.gateReads == 0, "主动交流没有默认关闭或产生了额外唤醒")
        report["default_off"] = state.options == 0
        try proactiveArt(engine, report:&report)
        try checkPreview(app, fixture, file:file, export:true)
        fixture.exerciseNativeOrder = true
        try enableTalk(app)
        let invite = try nextTalk(app, fixture, within:180_000)
        try expect(invite.choices.count == 2, "固定档首句不是邀请 \(invite.line.id)")
        try respond(app, fixture, invite:invite, report:&report)
        try selectTalk("保持静音", on:app)
        try checkPreview(app, fixture, file:file)
        report["preview_clean"] = app.proactive.panel == nil && app.engine.proactive.missed == 0
        try testCadence(in:temp, report:&report)
        try testReading(in:temp, report:&report)
        try testTalkInterruptions(in:temp, report:&report)
        try testTalkSignals(in:temp, report:&report)
        try testTalkLock(in:temp)
        try testSupportAndMotion(in:temp)
        try compareManual(app, in:temp, report:&report)
        facts["proactive"] = report
    }

    func checkPreview(_ app: DesktopController, _ f: TalkFixture, file: URL, export: Bool = false) throws {
        let e = app.engine
        var observer: OpaquePointer?
        defer { sqlite3_close(observer) }
        try expect(sqlite3_open_v2(file.path, &observer, SQLITE_OPEN_READONLY, nil) == SQLITE_OK, "无法监视合成库")
        func version() throws -> Int32 {
            var statement: OpaquePointer?
            defer { sqlite3_finalize(statement) }
            try expect(sqlite3_prepare_v2(observer, "PRAGMA data_version", -1, &statement, nil) == SQLITE_OK &&
                       sqlite3_step(statement) == SQLITE_ROW, "无法核对样例期间的合成库写入")
            return sqlite3_column_int(statement, 0)
        }
        let before = e.proactive, pose = e.frame, wake = app.nextWake, life = try require(e.life,"缺少快照")
        let reads = f.idleReads, samples = f.clock.samples, db = try version()
        try selectTalk("看看示例", on:app)
        let window = try require(app.proactive.panel, "手动示例未打开")
        let first = try require(app.proactive.view, "手动示例无视图")
        try expect(window.manual && window.canBecomeKey && first.manual && first.choices.isEmpty && first.line.id == 24 &&
                   first.line.style == .note && window.firstResponder === first.nextButton, "示例首张、按键或键盘焦点错误")
        try checkProactiveView(first)
        if export { try self.export(first, "proactive/preview") }
        for button in Array(first.buttons.dropFirst()) + [first.buttons[0]] {
            try pageKey(48, in:window)
            try expect(window.firstResponder === button, "示例 Tab 焦点没有依次到达所有可见按键")
        }
        var seen = [first.line.style]
        var ids = [first.line.id]
        for index in 0..<5 {
            let next = try require(app.proactive.view?.nextButton, "缺少换一句")
            if index == 0 { try pageKey(36, in:window) } else { next.performClick(nil) }
            let changed = try require(app.proactive.view, "换一句失败")
            try checkProactiveView(changed)
            seen.append(changed.line.style)
            ids.append(changed.line.id)
            try expect(changed.choices.isEmpty && window.firstResponder === changed.nextButton, "独白含答复或焦点丢失")
        }
        try expect(ids == [24,10,3,6,1,33] && seen == [.note,.ears,.cloud,.burst,.night,.mist], "六款示例未正确轮换")
        try pageKey(53, in:window)
        try expect(app.proactive.panel == nil && window.contentView == nil, "Esc 未关闭示例")
        try selectTalk("看看示例", on:app, bar:true)
        let second = try require(app.proactive.view, "菜单栏示例未打开")
        second.closeButton.performClick(nil)
        try expect(app.proactive.view == nil, "关闭示例没有收起")
        try selectTalk("看看示例", on:app)
        app.proactive.view?.closeButton.performClick(nil)
        let after = e.proactive, afterDB = try version()
        try expect(afterDB == db && f.clock.samples == samples && f.idleReads == reads &&
                   app.proactive.view == nil && app.nextWake == wake && !e.frame.poseChanged(since:pose) &&
                   withUnsafeBytes(of: life) { Data($0) } == e.life.map { withUnsafeBytes(of: $0) { Data($0) } } &&
                   withUnsafeBytes(of: before) { Data($0) } == withUnsafeBytes(of: after) { Data($0) },
                   "示例改变日历、存储、采样、生活、姿势、授权或正式状态")
    }
}
