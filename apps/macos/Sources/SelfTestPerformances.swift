import AppKit

extension SelfTest {
    private func testHoverInvitation(_ app: DesktopController, tick: () throws -> Void) throws {
        let engine = app.engine
        let rect = base.flip(app.panel.frame)
        let seated = try require(app.pet.sprite, "缺少正面坐姿")
        let looking = try require(fixtureSprite(114, pixels: seated.side), "缺少竖耳姿势")
        let facing = app.pet.facingLeft
        // Start on real fur that moves away during the greeting. Retaining
        // this initial hit must not turn the empty pixel into a click target.
        var edge: CGPoint?
        for y in 1..<95 where edge == nil {
            for x in 1..<95 {
                let p = CGPoint(x: x, y: y)
                if app.pet.containsBody(p) && !looking.contains(p, in: app.pet.bounds, left: facing) {
                    edge = p
                    break
                }
            }
        }
        let point = try require(edge, "坐姿与竖耳轮廓没有差异")
        let enter = CGPoint(x: rect.minX + point.x, y: rect.maxY - point.y)
        let clear = CGPoint(x: rect.minX + 2, y: rect.minY + 2)
        let start = engine.uptime()
        try mouse(.mouseMoved, app, at: enter)
        try expect(engine.frame.has(PV_FLAG_HOVER_PENDING), "首次移入未开始计时")
        try tick()
        try expect(engine.frame.has(PV_FLAG_HOVER_GREETING), "等待 200 毫秒后未抬头")
        var changed = false
        for _ in 0..<12 where !engine.frame.has(PV_FLAG_INVITING) {
            try tick()
            if app.pet.hitTest(point) == nil {
                changed = true
                try expect(!app.handVisible, "轮廓移开后透明像素仍显示小手")
                try mouse(.mouseMoved, app, at: enter)
            }
            try expect(app.hoverPoint != nil, "换帧丢失了原有悬停")
        }
        let elapsed = Int(((engine.uptime() - start) * 1000).rounded())
        try expect(changed && elapsed == 1200 && engine.frame.action == 20, "持续悬停没有准时邀请击掌")
        facts["hover_invite_ms"] = elapsed
        try mouse(.mouseMoved, app, at: clear)
        try expect(app.hoverPoint == nil && engine.frame.action == 20, "邀请开始后移出错误地取消了举爪")
        for _ in 0..<32 where engine.frame.action == 20 { try tick() }
        try mouse(.mouseMoved, app, at: CGPoint(x: rect.midX, y: rect.midY))
        for _ in 0..<12 {
            try tick()
            try expect(!engine.frame.has(PV_FLAG_INVITING), "冷却期间重复邀请击掌")
        }
        try mouse(.mouseMoved, app, at: clear)
    }

    /// The same menu selectors, single-shot deadlines, view and gesture routing
    /// as the live pet. Only the clock and the desktop input are simulated.
    func testPerformances() throws {
        var time: TimeInterval = 100
        let engine = try makeEngine(storage: .memory, uptime: { time })
        engine.bounds(base.flip(base.displays[0].usable))
        try expect(engine.save(name: "", renaming: false), "表演自测领养失败")
        let app = DesktopController(engine: engine, testDesktop: base)
        app.start()
        defer { app.stop() }
        app.trigger(.recover)
        app.panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
        app.panel.orderFrontRegardless()
        app.panel.display()
        let origin = engine.frame.rect
        let body = CGPoint(x: origin.midX, y: origin.midY)
        let clear = CGPoint(x: origin.minX + 2, y: origin.minY + 2)
        let titles = ["击掌", "洗脸", "伸懒腰", "打滚", "扇翅膀", "星星喷嚏"]

        let codes = [20, 22, 23, 24, 25, 26]
        func choose(_ code: Int, status: Bool = false) throws {
            let root = NSMenu()
            app.populate(root, inMenuBar: status)
            let entry = try require(root.item(withTitle: "表演"), "缺少表演入口")
            let menu = try require(entry.submenu, "缺少表演子菜单")
            try expect(entry.isEnabled && menu.items.map(\.title) == titles, "表演菜单顺序或状态错误")
            menu.performActionForItem(at: try require(codes.firstIndex(of: code), "表演代码错误"))
            try expect(engine.frame.action == code && !engine.frame.has(PV_FLAG_HOVER_PENDING), "表演指令未生效或指针延时非零")
            try observe(engine.frame)
        }
        func tick() throws {
            time += try require(app.nextWake, "表演时钟提前停止")
            app.advanceFrame()
            try observe(engine.frame)
        }
        func elapsed(_ start: TimeInterval) -> Int { Int(((time - start) * 1000).rounded()) }
        func raisePaw() throws {
            try choose(20)
            for _ in 0..<8 where !engine.frame.awaitingHighFive { try tick() }
            try expect(engine.frame.awaitingHighFive && app.pet.awaitingHighFive, "没有进入举爪等待")
        }
        func tap(_ count: Int = 1) throws {
            try mouse(.leftMouseDown, app, at: body, clicks: count)
            try expect(app.gesture.isDown && app.nextWake == nil && app.pet.pressed, "按下未取得控制")
            try mouse(.leftMouseUp, app, at: body, clicks: count)
        }

        try testHoverInvitation(app, tick: tick)
        app.trigger(.recover)
        for (index, code) in codes.enumerated() {
            try choose(code)
            let start = time
            var seen: [Int] = []
            try mouse(.mouseMoved, app, at: body)
            try mouse(.mouseMoved, app, at: clear)
            for _ in 0..<40 where code == 20 ? (20...21).contains(engine.frame.action) : engine.frame.action == code {
                let frame = engine.frame
                try expect(frame.rect == origin && frame.paused == 0 && !engine.frame.has(PV_FLAG_HOVER_PENDING),
                           "表演发生位移、修改暂停设置或观察了指针")
                try samplePerformance(app)
                if seen.last != Int(frame.tile) { seen.append(Int(frame.tile)) }
                if frame.awaitingHighFive {
                    try expect(elapsed(start) == 417, "抬爪节奏不对")
                    let mood = frame.mood
                    try tap()
                    let deadline = try require(app.gesture.deadline, "击掌没有等待双击")
                    app.settleClick(at: deadline - 0.001)
                    try expect(engine.frame.mood == mood && engine.frame.awaitingHighFive, "松手过早结算击掌")
                    app.settleClick(at: deadline + 0.001)
                    try expect(engine.frame.action == 21 && engine.frame.tile == 141 && engine.frame.mood > mood &&
                               app.interaction == nil && !app.pet.awaitingHighFive, "单击未接掌或误触互动")
                } else {
                    try tick()
                }
            }
            let expected = code == 20 ? 917 : (code <= 24 ? 1500 : 1000)
            let first = 135 + index * 12
            try expect(seen == Array(first..<(first + 12)) && elapsed(start) == expected &&
                       engine.frame.idle && engine.frame.rect == origin, "表演 \(code) 漏帧、超时或未原地结束")
        }
        try expect(performanceTiles.count == 72, "菜单表演绘制不全")

        try choose(20, status: true)
        let start = time, mood = engine.frame.mood
        var withdrawn: [Int] = []
        for _ in 0..<32 where engine.frame.action == 20 {
            let tile = Int(engine.frame.tile)
            if withdrawn.last != tile { withdrawn.append(tile) }
            try tick()
        }
        try expect(withdrawn == Array(135...140) + Array((135...139).reversed()) &&
                   elapsed(start) == 3717 && engine.frame.mood == mood &&
                   engine.frame.event == PV_EVT_INVITE_TIMEOUT && engine.frame.action == 64,
                   "未接掌时没有自然收爪，或改变了心情")
        facts["highfive_withdraw_ms"] = elapsed(start)
        _ = try capturePose(app)
        for _ in 0..<16 where !engine.frame.idle { try tick() }
        try expect(engine.frame.idle && engine.frame.mood == mood && elapsed(start) == 4167,
                   "击掌超时没有完成 450ms 收势或误奖心情")

        // 点在抬爪前，双击期限内才出现举爪，不能把早先的点击补算成击掌。
        try choose(20)
        time += 0.320
        app.advanceFrame()
        let beforePat = try require(engine.life, "缺少举掌前快照")
        try tap()
        try expect(app.gesture.pendingTouch?.accepting == false, "抬爪前应取得普通触摸票")
        let early = try require(app.gesture.deadline, "抬爪前的点击没有等待双击")
        for _ in 0..<8 where !engine.frame.awaitingHighFive { try tick() }
        app.settleClick(at: early)
        let afterPat = try require(engine.life, "缺少提前点击后快照")
        try expect(engine.frame.event == PV_EVT_TOUCH_PAT && engine.frame.action == 4 &&
                   afterPat.play_habit == beforePat.play_habit && afterPat.calm_habit == beforePat.calm_habit + 1 &&
                   afterPat.mood == min(100, beforePat.mood + 5) && app.gesture.deadline == nil,
                   "抬爪前的普通抚摸未按原意结算或变成击掌")

        // The same visible invitation must remain clickable close to 3300 ms.
        try raisePaw()
        time += 2.882
        app.advanceFrame()
        try expect(engine.frame.awaitingHighFive, "邀请在 3299 毫秒前结束")
        try tap()
        let last = try require(app.gesture.deadline, "最后一刻单击没有进入待判定状态")
        time += 0.4
        app.advanceFrame()
        app.settleClick(at: last)
        try expect(engine.frame.tile == 141, "等待双击使末尾的击掌变成了普通抚摸")
        try raisePaw()
        let beforeDouble = engine.frame.mood
        try tap()
        try tap(2)
        try expect(app.interaction != nil && engine.frame.mood == beforeDouble &&
                   app.gesture.deadline == nil && engine.frame.event == PV_EVT_CHAT_OPEN, "击掌与双击互动冲突")
        for _ in 0..<16 where !engine.frame.idle { try tick() }
        try expect(engine.frame.idle && app.nextWake == nil, "双击互动回应后没有停表")
        app.closeInteraction()
        try raisePaw()
        try expect(app.pet.accessibilityPerformPress() && engine.frame.tile == 141 &&
                   app.interaction == nil, "辅助访问按钮未回应击掌")

        app.trigger(.pause)
        try choose(23)
        try tick()
        try choose(24)
        for _ in 0..<15 where !engine.frame.idle { try tick() }
        try expect(engine.frame.paused == 1 && app.nextWake == nil, "暂停时切换表演恢复了自主活动")
        app.trigger(.reduceMotion)
        var stills: [Int] = []
        for code in codes {
            try choose(code, status: true)
            let start = time
            let tile = Int(engine.frame.tile)
            stills.append(tile)
            for _ in 0..<16 where code == 20 ? (20...21).contains(engine.frame.action) : engine.frame.action == code {
                try expect(engine.frame.tile == tile && engine.frame.rect == origin, "减弱动效时播放了多张表演图")
                try tick()
            }
            if code == 20 {
                try expect(elapsed(start) == 2800 && engine.frame.event == PV_EVT_INVITE_TIMEOUT,
                           "减弱动效举爪窗口时长错误")
                for _ in 0..<4 where engine.frame.event == PV_EVT_INVITE_TIMEOUT {
                    try expect(engine.frame.tile == 95 && engine.frame.rect == origin, "减弱动效超时没有保持代表格")
                    try tick()
                }
            }
            let expected = code == 20 ? 3250 : (code <= 24 ? 1500 : 1000)
            try expect(elapsed(start) == expected && engine.frame.idle && engine.frame.paused == 1 &&
                       engine.frame.reduced == 1 && app.nextWake == nil, "减弱动效下表演超时或未恢复静止")
        }
        try expect(stills == [140, 153, 165, 177, 189, 201], "减弱动效下的表演关键帧不正确")
        facts["performance_reduced_tiles"] = stills
        app.trigger(.normalMotion)
        app.trigger(.resume)

        for code in codes {
            app.trigger(.recover)
            if code == 20 {
                try raisePaw()
                try tap()
            } else {
                try choose(code)
                for _ in 0..<6 { try tick() }
            }
            let end = CGPoint(x: body.x - 40, y: body.y - 90)
            try mouse(.leftMouseDown, app, at: body, clicks: code == 20 ? 2 : 1)
            try mouse(.leftMouseDragged, app, at: end, after: 0.2)
            try expect(app.gesture.dragging && engine.frame.action == 5, "拖动未接管表演 \(code)")
            try mouse(.leftMouseUp, app, at: end, after: 0.1)
            try expect(engine.frame.flying && app.gesture.deadline == nil && app.interaction == nil,
                       "表演中拖动被误判为单击或双击")
        }
        facts["performance_drag_interruptions"] = titles.count

        app.trigger(.recover)
        try menu("站起来", on: app)
        let standing = NSMenu()
        app.populate(standing, inMenuBar: true)
        try expect(engine.frame.event == PV_EVT_POSE_STAND && standing.item(withTitle: "站起来") == nil &&
                   standing.item(withTitle: "坐下")?.isEnabled == true, "星月站立后缺少坐下或仍可重复站立")
        standing.performActionForItem(at: standing.indexOfItem(withTitle: "坐下"))
        try expect(engine.frame.event == PV_EVT_POSE_BASE, "星月未从站立回到基础姿态")

        // The invitation keeps its input stamp across both edges of the
        // acceptance window. A stale item must not turn into the other action.
        for (ms, accepting) in [(416, false), (3299, true)] {
            try choose(20)
            time += Double(ms) / 1000
            app.advanceFrame()
            let held = NSMenu()
            app.populate(held, inMenuBar: accepting)
            let original = app.pet.displayed
            let label = accepting ? engine.speech.accept : engine.speech.pat
            try expect(original.awaitingHighFive == accepting && held.item(withTitle: label)?.isEnabled == true,
                       "举掌边界的菜单选项与实际姿态不符")
            app.menuWillOpen(held)
            time += 0.001
            app.advanceFrame()
            try expect(app.pet.displayed.awaitingHighFive == accepting, "菜单中推进了接受窗口")
            // A late redraw can still invalidate an old item. Exercise both
            // edges of the offer independently of the frozen menu timer.
            try expect(engine.step(1), "无法重放迟到的一帧")
            app.render()
            let current = app.pet.displayed
            try expect(current.input_stamp == original.input_stamp && current.awaitingHighFive != accepting &&
                       current.has(accepting ? PV_FLAG_CAN_PAT : PV_FLAG_CAN_ACCEPT), "持有菜单时未跨过举掌边界")
            held.performActionForItem(at: held.indexOfItem(withTitle: label))
            app.menuDidClose(held)
            try expect(engine.frame.event == PV_EVT_INVITE_OFFER && engine.frame.mood == current.mood &&
                       engine.frame.input_stamp == current.input_stamp && !engine.frame.poseChanged(since: current),
                       "持有的摸摸和回应击掌选项被互换")
        }
        try raisePaw()
        try menu(engine.speech.accept, on: app)
        try expect(engine.frame.event == PV_EVT_INVITE_HIT, "当前菜单无法正常回应击掌")
    }
}
