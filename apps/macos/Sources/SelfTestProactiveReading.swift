import AppKit

extension SelfTest {
    func testReading(in temp: URL, report: inout [String:Any]) throws {
        let f = TalkFixture()
        let app = try talkHost(f, file:legacyFile(in:temp, seed:12))
        defer { app.stop() }
        let e = app.engine
        try enableTalk(app)
        let view = try nextTalk(app, f, within:180_000)
        let window = try require(view.window, "找不到气泡所在面板")
        func hover(_ inside: Bool) throws {
            let event = try require(NSEvent.enterExitEvent(with:inside ? .mouseEntered : .mouseExited,
                location:CGPoint(x:160,y:75), modifierFlags:[], timestamp:f.clock.uptime,
                windowNumber:window.windowNumber, context:nil, eventNumber:1, trackingNumber:1, userData:nil),
                "无法建立本窗悬停事件")
            if inside { view.mouseEntered(with:event) } else { view.mouseExited(with:event) }
        }
        let label = try require(view.speech.documentView as? NSTextField,"缺少读屏节点")
        f.clock.advance(10_000)
        try hover(true)
        let held = e.proactive
        try expect(held.flags & PV_PRO_HELD != 0 && held.remaining_ms == 5000 && held.next_ms > 15000,
                   "悬停未结清前十秒或没有使用时段边界")
        view.hold(PV_PRO_PRESS,true)
        try hover(false)
        f.clock.advance(1000)
        label.setAccessibilityFocused(true)
        view.hold(PV_PRO_PRESS,false)
        view.choices[0].setAccessibilityFocused(true)
        label.setAccessibilityFocused(false)
        try expect(e.proactive.flags & PV_PRO_HELD != 0 && e.proactive.remaining_ms == held.remaining_ms,
                   "辅助聚焦在正文和按钮之间移动时丢失阅读暂停")
        f.reader = true
        app.proactive.updateReading()
        view.choices[0].setAccessibilityFocused(false)
        f.clock.advance(9000)
        try expect(e.proactive.flags & PV_PRO_HELD != 0 && e.proactive.remaining_ms == held.remaining_ms,
                   "读屏期间计时意外恢复")
        f.reader = false
        app.proactive.updateReading()
        let resumed = e.proactive
        try expect(resumed.flags & PV_PRO_HELD == 0 && resumed.next_ms == 5000 && app.nextWake == 5,
                   "阅读结束没有按剩余五秒恢复")
        f.advance(app,4999)
        try expect(app.proactive.view === view && e.proactive.missed == 0, "阅读后提前结束")
        f.advance(app,1)
        try expect(app.proactive.view == nil && e.proactive.missed == 1, "停表后没有精确到期")
        report["paused_reading"] = held.remaining_ms == resumed.remaining_ms
        try testAnswerHover(in:temp)
        for night in [false,true] {
            let fixture = TalkFixture()
            fixture.clock.advance((night ? 13 : 11)*3_600_000-181_000)
            fixture.reader = true
            let host = try talkHost(fixture, file:legacyFile(in:temp, seed:12))
            defer { host.stop() }
            try enableTalk(host)
            if night { try selectTalk("允许晚安（21–23 点）", on:host) }
            let current = try nextTalk(host,fixture,within:180_000)
            let before = host.engine.proactive
            try expect(before.flags & PV_PRO_HELD != 0 && before.next_ms == 1000 &&
                       before.remaining_ms > 1000 && (current.line.style == .night) == night,
                       "辅助阅读没有保留余量或时段末尾截止")
            fixture.advance(host,999)
            try expect(host.proactive.view === current && host.engine.proactive.remaining_ms == before.remaining_ms,
                       "时段结束前提前撤回")
            fixture.advance(host,1)
            try expect(host.proactive.panel == nil && host.engine.proactive.missed == 0 &&
                       host.engine.proactive.token == 0 && fixture.idleReads == 2,
                       "跨进 21 点或 23 点仍保留读屏气泡或多取样")
        }
    }

    func testAnswerHover(in temp: URL) throws {
        let f = TalkFixture()
        let host = try talkHost(f,file:legacyFile(in:temp,seed:12))
        defer { host.stop() }
        try enableTalk(host)
        let first = try nextTalk(host,f,within:180_000)
        let panel = try require(first.window, "缺少邀请面板")
        let key = first.choices[0]
        let center = first.convert(CGPoint(x:key.frame.midX,y:key.frame.midY), to:nil)
        func edge(_ enter: Bool, point: CGPoint? = nil) throws -> NSEvent {
            try require(NSEvent.enterExitEvent(with:enter ? .mouseEntered : .mouseExited,
                location:enter ? (point ?? center) : .zero, modifierFlags:[], timestamp:f.clock.uptime,
                windowNumber:panel.windowNumber, context:nil, eventNumber:1, trackingNumber:1, userData:nil),
                "无法构造本窗口悬停")
        }
        first.mouseEntered(with:try edge(true))
        key.performClick(nil)
        let answer = try require(host.proactive.view, "缺少悬停答语")
        try expect(answer !== first && answer.holds & PV_PRO_HOVER != 0 &&
                   host.engine.proactive.flags & PV_PRO_HELD != 0, "点按后原地悬停未交给短答")
        f.advance(host,9000)
        try expect(host.proactive.view === answer && host.engine.proactive.remaining_ms == 6000,
                   "悬停答语自行收起")
        answer.mouseExited(with:try edge(false))
        try expect(host.nextWake == 6, "移出答语后未从剩余量恢复")
        f.advance(host,6000)
        try expect(host.proactive.panel == nil, "悬停移出后短答残留")

        // With a downward placement the same button center is outside
        // the shorter answer. It cannot leave behind a stale hover flag.
        let area = base.displays[0].usable
        let pet = CGRect(x:area.midX-48,y:area.maxY-96,width:96,height:96)
        let below = try require(ProactiveView(line:first.line,manual:false,pet:pet,in:area,contrast:false),
                                "倒尾邀请布局失败")
        let short = try require(ProactiveView(line:answer.line,manual:false,pet:pet,in:area,contrast:false),
                                "倒尾短答布局失败")
        let point = CGPoint(x:below.choices[0].frame.midX, y:below.bounds.height-below.choices[0].frame.midY)
        below.mouseEntered(with:try edge(true, point:point))
        short.inheritHover(from:below)
        try expect(!below.placement.above && short.holds == 0, "倒尾短答错误保留了区域外指针")
    }

    func testTalkInterruptions(in temp: URL, report: inout [String:Any]) throws {
        enum Stop: CaseIterable {
            case menu, click, drag, double, help, later, close, pause, hidden, space, sleep, lock
            case fullscreen, blocked, unknown, snapshot, vanished, display, disable, rollback
        }
        var clean = 0
        for cause in Stop.allCases {
            let f = TalkFixture()
            let app = try talkHost(f,file:legacyFile(in:temp,seed:12))
            defer { app.stop() }
            let e = app.engine
            try enableTalk(app)
            let view = try nextTalk(app,f,within:180_000)
            let window = try require(view.window, "中断用例没有面板")
            let stale = view.choices[0].actionHandler
            f.clock.advance(15_000) // higher-priority input in the same turn as EXPIRE
            let p = CGPoint(x:e.frame.x + 0.44*e.frame.size, y:e.frame.y + 0.24*e.frame.size)
            switch cause {
            case .menu: app.trackMenu(true)
            case .help: app.showProfile(.help)
            case .pause: app.trigger(.pause)
            case .click, .drag, .double:
                try mouse(.leftMouseDown, app, at:p)
                try expect(app.proactive.panel == nil && app.gesture.isDown, "宠物按下未撤气泡")
                if cause == .drag {
                    try mouse(.leftMouseDragged,app,at:CGPoint(x:p.x-32,y:p.y-16))
                    try expect(e.frame.has(PV_FLAG_HELD), "主动窗影响了拖动")
                } else {
                    try mouse(.leftMouseUp, app, at:p)
                    try expect(app.gesture.pendingTouch != nil, "撤气泡吞掉旧触摸票")
                    if cause == .click {
                        app.settleClick(at:try require(app.gesture.deadline,"丢失单击截止"))
                        try expect(e.frame.has(PV_FLAG_PAT) && e.life?.reward_left_ms == 5000, "旧抚摸没有确认")
                    } else {
                        try mouse(.leftMouseDown,app,at:p,clicks:2)
                        try mouse(.leftMouseUp,app,at:p,clicks:2)
                        try expect(app.interaction != nil && e.life?.reward_left_ms == 0, "双击误触摸或未开对话")
                    }
                }
            case .later: view.choices[1].performClick(nil)
            case .close: view.closeButton.performClick(nil)
            case .hidden: app.updateVisibility(false)
            case .space: app.environmentChanged(Notification(name:NSWorkspace.activeSpaceDidChangeNotification))
            case .sleep: app.environmentChanged(Notification(name:NSWorkspace.willSleepNotification))
            case .lock: app.environmentChanged(Notification(name:NSWorkspace.sessionDidResignActiveNotification))
            case .fullscreen:
                f.cover = [PvWindow(id:1, rect:base.flip(base.displays[0].frame))]
                app.checkCoverage()
            case .unknown, .blocked:
                f.gate = cause == .unknown ? PV_PRO_UNKNOWN : PV_PRO_BLOCKED
                app.checkCoverage()
            case .snapshot: f.reliable = false; app.checkCoverage()
            case .display: app.updateDisplays(Desktop(top:base.top,displays:[base.displays[1]]))
            case .vanished: f.visible = false; app.advanceFrame()
            case .disable: try selectTalk("允许主动说话",on:app)
            case .rollback: f.clock.unixMS -= 60_000; app.proactive.environmentChanged()
            }
            stale?()
            let off = app.proactive.panel == nil && window.contentView == nil && !window.isVisible &&
                view.buttons.allSatisfy { !$0.isEnabled && $0.window == nil } && view.isHidden
            try expect(off && e.proactive.token == 0 && e.proactive.missed == 0 && f.idleReads == 2,
                       "中断时仍有按钮、迟到回执生效或误记未答 \(cause)")
            if app.dormant {
                try expect(app.nextWake == nil && app.proactive.deadline == nil, "遮蔽中残留计时 \(cause)")
                clean += 1
            }
        }
        try expect(clean >= 4, "没有覆盖所有隐藏路径")
        report["hidden_clean"] = clean >= 4
        report["interrupted"] = true
    }
}
