import AppKit

extension SelfTest {
    /// A virtual AppKit point on the upper-left display. Each read happens
    /// inside the controller, on its normal animation and observation clock.
    func testChase() throws {
        let desktop = Desktop(top: 800, displays: [
            .init(id: 6, frame: CGRect(x: -1800, y: 800, width: 1800, height: 1000),
                  usable: CGRect(x: -1800, y: 860, width: 1800, height: 900))
        ])
        var landings: [Double] = []
        var swats = 0
        for left in [true, false] {
            var time: TimeInterval = 100
            var reads = 0
            var button = false
            var location: CGPoint?
            let source = DesktopController.PointerInput(buttonDown: { button }, location: {
                reads += 1
                return location
            })
            let engine = try Engine(storage: .memory, uptime: { time })
            let area = desktop.flip(desktop.displays[0].usable)
            engine.bounds(area)
            try expect(engine.save(name: "", renaming: false), "追逐自测领养失败")
            if !left { engine.send(.size104) }
            var ledge = PvWindow(id: 53, left: area.minX + 50, top: area.midY,
                                 right: area.maxX - 50, bottom: area.maxY - 40)
            var sampledLedge = ledge
            var ceiling: PvWindow?
            var windowReads = 0
            let app = DesktopController(engine: engine, art: art, testDesktop: desktop, testPointer: source) { _ in
                windowReads += 1
                sampledLedge = ledge
                return left ? [] : [ceiling, ledge].compactMap { $0 }
            }
            app.start()
            defer { app.stop() }
            app.trigger(.recover)
            if !left {
                engine.drag(to: CGPoint(x: area.midX - 52, y: ledge.top - 104 * 250 / 256))
                engine.windows([ledge])
                engine.release(velocity: .zero)
                engine.step(400)
                app.trigger(.sit)
                try expect(engine.support == ledge.id, "追逐测试没有落在窗沿上")
            }
            app.panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
            app.panel.orderFrontRegardless()
            app.panel.display()
            var origin = engine.frame.rect
            let mood = engine.frame.mood
            let scale = origin.width / 96
            let direction: CGFloat = left ? -1 : 1
            func target(_ dx: CGFloat, _ dy: CGFloat) -> CGPoint {
                desktop.flip(CGPoint(x: origin.midX + dx * scale, y: origin.midY + dy * scale))
            }
            func tick() throws {
                time += try require(app.nextWake, "追逐时钟提前停止")
                app.advanceFrame()
                try observe(engine.frame)
            }
            func sample(_ point: CGPoint?, after milliseconds: Int? = nil) throws {
                let start = time, previous = reads
                location = point
                for _ in 0..<24 where reads == previous { try tick() }
                try expect(reads == previous + 1, "第 \(previous + 1) 次观察未恰好读取一个模拟点，当前动作 \(engine.frame.action)")
                if let milliseconds {
                    try expect(abs((time - start) * 1000 - Double(milliseconds)) < 0.01,
                               "期望观察间隔 \(milliseconds) 毫秒，实测 \(Int(((time - start) * 1000).rounded())) 毫秒")
                }
            }
            func blocked(_ reason: String) throws {
                let before = reads
                if app.nextWake != nil { try tick() }
                try expect(reads == before && ![2, 20].contains(engine.frame.action), reason)
            }
            if left {
                // A still, nearby pointer must back off; entering the pet's
                // body through a local input event still invokes hover.
                for _ in 0..<9 { try sample(target(-120, -24)) }
                try expect(engine.pointerDelay == 180 && engine.frame.action != 20, "静止时没有降频")
                try sample(target(-145, -24))
                button = true
                try blocked("按住任意按键时读取了指针")
                try expect(engine.pointerDelay == 180, "按键未重置短时观察")
                button = false
                app.trigger(.sit)
                try sample(target(-120, -12))
                try sample(target(-46, -46))
                try expect(engine.pointerDelay == 180 && app.hoverPoint == nil, "透明区成为了追逐或悬停目标")
                try sample(target(-120, -12))
                try sample(target(-120, -36))
                try expect(app.pet.tile == 231, "未能在伏低时测试单击")
                let paw = CGPoint(x: origin.midX, y: origin.minY + 0.68 * origin.height)
                try mouse(.leftMouseDown, app, at: paw)
                try mouse(.leftMouseUp, app, at: paw)
                try expect(app.gesture.pendingTouch == .pat && engine.pointerDelay == 180,
                           "伏低时没有按当前实体格保存触摸或取消追玩")
                app.cancelGesture()
                let menu = NSMenu()
                app.menuWillOpen(menu)
                try blocked("菜单打开时读取了指针")
                app.menuDidClose(menu)
                app.trigger(.pause)
                try expect(app.nextWake == nil, "暂停后仍因指针唤醒")
                app.trigger(.resume)
                app.trigger(.reduceMotion)
                try expect(app.nextWake == nil, "减弱动效时仍因指针唤醒")
                app.trigger(.normalMotion)
                app.showInteraction()
                try expect(app.nextWake == nil, "对话期间因指针唤醒")
                app.closeInteraction()
                app.showProfile(.help)
                try blocked("帮助页打开时读取了指针")
                app.profile?.view.dismissButton.performClick(nil)
                app.trigger(.run)
                try blocked("小跑期间读取了指针")
                app.trigger(.stand)
                try blocked("手动站立时读取了指针")
                app.trigger(.sit)
                try sample(target(-120, -12))
                try sample(target(-120, -36))
                app.environmentChanged(Notification(name: NSWorkspace.screensDidSleepNotification))
                try expect(app.nextWake == nil, "屏幕休眠仍有唤醒")
                time += 90
                app.environmentChanged(Notification(name: NSWorkspace.screensDidWakeNotification))
                app.panel.orderFrontRegardless()
                app.panel.display()
                try sample(target(-120, -58), after: 180)
                try expect(engine.frame.action != 20, "跨休眠回放了之前的候选")
                let center = CGPoint(x: origin.midX, y: origin.midY)
                try mouse(.mouseMoved, app, at: center)
                try expect(engine.frame.action == 17, "指针观察抢占了实体悬停")
                try blocked("悬停期间仍读取了指针")
                try mouse(.leftMouseDown, app, at: center)
                try expect(app.nextWake == nil && app.gesture.isDown, "按下没有接管悬停")
                try mouse(.leftMouseUp, app, at: center)
                try blocked("等待双击时仍读取了指针")
                app.cancelGesture()
                app.trigger(.recover)
            }
            let start = time, before = reads, windowsBefore = windowReads
            func playing() -> Bool { [2, 20].contains(engine.frame.action) }
            // 跳跃相对支撑窗口只能往前。落地后从新的脚下位置重新计算全部指针偏移。
            func finishPlay(_ code: UInt32, dx: CGFloat, carry: Bool = false) throws {
                let launched = time, samples = reads, base = sampledLedge
                var seen = Set<UInt32>()
                var previousX = 0.0, rise = 0.0
                let goal = dx * scale
                func relative() -> CGPoint {
                    CGPoint(x: engine.frame.x - origin.minX - (sampledLedge.left - base.left),
                            y: engine.frame.y - origin.minY - (sampledLedge.top - base.top))
                }
                try expect(engine.frame.action == code, "逗玩动作错误，期望 \(code)，收到 \(engine.frame.action)，已落地 \(landings.count) 次、轻拨 \(swats) 次")
                for _ in 0..<80 where engine.frame.action == code {
                    let frame = engine.frame, delta = relative()
                    seen.insert(frame.tile)
                    try sampleLiveTile(app, rendered: true)
                    try expect(engine.pointerDelay != 0 && !frame.idle, "逗玩期间停止观察或进入待机")
                    if let location {
                        try expect(!frame.rect.contains(desktop.flip(location)), "前扑过程中挡住了指针目标")
                    }
                    if code == 20 {
                        if frame.tile <= 137 { try expect(delta == .zero, "蓄力阶段提前移动") }
                        if goal != 0 {
                            try expect(app.pet.facingLeft == (goal < 0) && (delta.x - previousX) * goal >= -0.001,
                                       "前扑中途后退或镜像错误")
                        }
                        if frame.tile == 150 {
                            try expect(abs(delta.x - goal) < 0.01 && abs(delta.y) < 0.01, "收爪帧前进 \(delta.x)，应为 \(goal)")
                        }
                        if carry && frame.tile == 139 && ledge.top == base.top {
                            ledge.left += 20
                            ledge.right += 20
                            ledge.top += 15
                            ledge.bottom += 15
                        }
                    } else {
                        try expect(abs(delta.x) < origin.width / 4 && abs(delta.y) < 1, "低处轻拨位移过大")
                    }
                    previousX = delta.x
                    rise = max(rise, -delta.y)
                    try tick()
                }
                let ms = Int(((time - launched) * 1000).rounded())
                let end = relative()
                if code == 20 {
                    try expect(rise > 25 && seen == Set(135...150) && ms == 667, "追逐时长、高度或逐帧覆盖不正确")
                    try expect(abs(end.x - goal) < 0.01 && abs(previousX - end.x) < 0.01 &&
                               (goal == 0 || app.pet.facingLeft == (goal < 0)),
                               "收爪后复位或丢失朝向，实际前移 \(end.x)，期望 \(goal)")
                    if abs(dx) >= 57.6 {
                        try expect(rise >= 40 * scale && rise <= origin.minY - area.minY,
                                   "近距高扑过低或超出上方净空")
                    }
                    if carry { try expect(sampledLedge.top == base.top + 15, "前扑时漏掉窗沿平移") }
                    landings.append(end.x)
                    facts["chase_duration_ms"] = ms
                } else {
                    try expect(seen == Set(4...7) && ms == 400, "轻拨漏帧或时长错误")
                    swats += 1
                    facts["swat_duration_ms"] = ms
                }
                try expect(abs(end.y) < 0.01 && engine.frame.idle && reads > samples &&
                           engine.frame.mood == mood && app.interaction == nil, "逗玩未落稳、漏读指针或触发了交互")
                try expect(left ? engine.support == 0 : engine.support == ledge.id, "逗玩后丢失了承托")
                origin = engine.frame.rect
            }
            func wave(high: Bool) throws {
                let began = time
                let center: CGFloat = high ? -68 : 14
                for i in 0..<14 where !playing() {
                    let delta: CGFloat = i == 0 ? 0 : (i.isMultiple(of: 2) ? -4 : 8)
                    try sample(target(direction * 110, center + delta))
                }
                try expect(playing() && time - began < 1, "在身旁来回轻晃没有及时响应")
            }
            try sample(target(direction * 264, -32), after: 180)
            try expect(engine.frame.tile == 95, "首个远点提前改变姿态")
            try sample(target(direction * 192, -32), after: 60)
            try tick()
            try expect(abs(time - start - 0.25) < 0.0001 && reads == before + 2 &&
                       engine.frame.tile == 96, "指针观察延迟了 250 毫秒换帧")
            for dx: CGFloat in [166, 144, 124] {
                try sample(target(direction * dx, -32), after: dx == 166 ? 50 : 60)
            }
            try expect(engine.frame.action == 20 && engine.frame.tile == 135 &&
                       engine.frame.facing_left == (left ? 1 : 0) && reads == before + 5, "靠近没有触发正确方向的蓄力首帧")
            facts["chase_input_reads"] = reads - before
            try finishPlay(20, dx: direction * 61.6)
            try expect(windowReads - windowsBefore == (left ? 7 : 8),
                       "追逐期间漏查承托或额外枚举窗口")

            // 不移远、不重置宠物，落稳后直接低拨、反向前扑。移动中的窗沿不能将落点重置。
            for dx: CGFloat in [120, 108, 96, 84] { try sample(target(dx, 8), after: dx == 120 ? 53 : 60) }
            try finishPlay(2, dx: 0)
            for dy: CGFloat in [-12, -36, -58, -80] { try sample(target(-120, dy), after: dy == -12 ? 20 : 60) }
            try finishPlay(20, dx: -57.6, carry: !left)
            if !left {
                let landed = origin
                ledge.left -= 12
                ledge.right -= 12
                for _ in 0..<8 where engine.frame.x == landed.minX { try tick() }
                try expect(abs(engine.frame.x - landed.minX + 12) < 0.01 && engine.support == ledge.id,
                           "落地后跟随窗沿复位到了原起跳点")
                origin = engine.frame.rect
            }
            for _ in 0..<10 {
                try sample(target(direction * 110, 16))
                try expect(!playing(), "静止时再次发起追逐")
            }
            try expect(engine.pointerDelay == 180, "追逐后静止未降频")
            var intervals: [Int] = []
            // 同一方向连续轻晃时，两次轻拨间穿插一次短扑。每次都以新落点为中心。
            let responses: [UInt32] = [2, 2, 20, 2, 2]
            for code in responses {
                let landed = time
                try wave(high: false)
                intervals.append(Int(((time - landed) * 1000).rounded()))
                try finishPlay(code, dx: code == 20 ? direction * 14.4 : 0)
            }
            try expect(Array(intervals.suffix(4)) == [200, 500, 233, 200],
                       "连续轻拨没有交替留出停顿，实测 \(intervals)")
            facts["repeat_play_intervals_ms"] = intervals
            try sample(nil)
            try sample(CGPoint(x: 100, y: 100))
            for dx: CGFloat in [210, 96, -90, -208, -450] {
                try sample(target(direction * dx, -24))
                try expect(!playing(), "无效、跨屏或快速掠过时误触")
            }
            for dy: CGFloat in [-120, -108, -96] { try sample(target(0, dy)) }
            try finishPlay(20, dx: 0)
            if !left {
                // 头顶只有 1 点净空时原地拨动。前方悬空但上方有净空时会越窗。
                ceiling = PvWindow(id: 81, left: ledge.left, top: area.minY,
                                   right: ledge.right, bottom: origin.minY - 1)
                let prior = windowReads
                for _ in 0..<8 where windowReads == prior { try tick() }
                try wave(high: true)
                try finishPlay(2, dx: 0)
                ceiling = nil
                ledge.right = origin.maxX - origin.width / 12
                let refresh = windowReads
                for _ in 0..<8 where windowReads == refresh { try tick() }
                try wave(high: true)
                try expect(engine.frame.action == 20, "向窗外挑逗未起跳")
                for _ in 0..<80 where engine.frame.action == 20 { try tick() }
                try expect(engine.frame.tile == 235 && engine.support == 0 && engine.frame.x > origin.minX,
                           "短窗沿没有接上踏空")
                let miss = desktop.flip(app.panel.frame)
                let claw = CGPoint(x: miss.midX, y: miss.midY)
                try mouse(.leftMouseDown, app, at: claw)
                try expect(app.gesture.isDown && app.nextWake == nil, "不能按住踏空中的星月")
                try mouse(.leftMouseUp, app, at: claw)
                try expect(app.gesture.pendingTouch == nil && engine.frame.mood == mood,
                           "踏空中按下产生了延迟奖励")
                continue
            }
            try wave(high: true)
            try expect(engine.frame.action == 20, "高处轻晃没有追逐")
            for _ in 0..<32 where engine.frame.tile < 143 { try tick() }
            let box = desktop.flip(app.panel.frame)
            let grip = try require((12..<88).first { row in
                app.pet.containsBody(CGPoint(x: 48, y: 96 - row))
            }, "跃起时没有可抓取的像素")
            let press = CGPoint(x: box.midX, y: box.minY + CGFloat(grip))
            try mouse(.leftMouseDown, app, at: press)
            try expect(app.gesture.isDown && app.nextWake == nil, "按下未接管追逐")
            let moved = CGPoint(x: press.x + 58, y: press.y - 60)
            try mouse(.leftMouseDragged, app, at: moved, after: 0.2)
            try expect(app.gesture.dragging && engine.frame.action == 5, "拖动未打断跃起")
            try blocked("拖动中仍读取指针")
            try mouse(.leftMouseUp, app, at: moved, after: 0.1)
            try expect(engine.frame.flying && app.gesture.deadline == nil, "追逐中拖放后残留点击")
        }
        facts["chase_landing_dx_pt"] = landings
        facts["swats"] = swats
        facts["chase_cases"] = ["near", "stationary", "left-96", "right-104-window", "repeat", "low", "high",
                                "fast-pass", "same-screen-exit", "vertical", "moving-window", "ceiling", "short-ledge",
                                "invalid", "sleep", "button", "menu", "chat", "hover", "double-click", "drag"]
    }

    /// 在手动放稳的五分钟中途换位，确认下一次自主散步仍按最初的落地时间安排。
    func testQuietChase() throws {
        let area = CGRect(x: 0, y: 0, width: 1000, height: 720)
        let desktop = Desktop(top: area.height, displays: [.init(id: 8, frame: area, usable: area)])
        var time: TimeInterval = 100
        var target: CGPoint?
        var reads = 0
        let input = DesktopController.PointerInput(buttonDown: { false }, location: { reads += 1; return target })
        let engine = try Engine(storage: .memory, uptime: { time })
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "安静期逗玩测试未能领养")
        let app = DesktopController(engine: engine, art: art, testDesktop: desktop, testPointer: input)
        app.start()
        defer { app.stop() }
        app.trigger(.recover)
        app.panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
        app.panel.orderFrontRegardless()
        app.panel.display()
        func tick() throws {
            time += try require(app.nextWake, "手动放稳后意外停表")
            app.advanceFrame()
        }
        let box = desktop.flip(app.panel.frame)
        let end = CGPoint(x: 448, y: 672)
        try mouse(.leftMouseDown, app, at: CGPoint(x: box.midX, y: box.midY))
        try mouse(.leftMouseDragged, app, at: end, after: 0.2)
        try mouse(.leftMouseUp, app, at: end, after: 0.1)
        for _ in 0..<32 where !engine.frame.idle { try tick() }
        let placed = time
        try expect(engine.frame.idle && engine.frame.x == 400 && engine.frame.y == 624, "没有手动放在目标位置")
        for _ in 0..<5000 where time - placed < 150 {
            try tick()
            try expect(engine.frame.x == 400 && ![3, 18].contains(engine.frame.action), "明确逗玩前自行走开")
        }
        try expect(time - placed >= 150, "未跑到五分钟的中点")
        app.trigger(.sit)
        for dy: CGFloat in [-12, -36, -58] {
            let before = reads
            target = desktop.flip(CGPoint(x: end.x + 120, y: end.y + dy))
            for _ in 0..<8 where reads == before { try tick() }
            try expect(reads == before + 1, "手动放置后漏读近处指针")
        }
        try expect(engine.frame.action == 20, "手动放置后的五分钟不允许逗玩")
        // 保持诱饵可见直到落稳。蓄力中移出屏幕会主动收手。
        for _ in 0..<80 where engine.frame.action == 20 { try tick() }
        target = nil
        let landing = engine.frame.x
        try expect(abs(landing - 457.6) < 0.01 && engine.frame.idle, "安静期内前扑没有落到新位置")
        for _ in 0..<8000 {
            try tick()
            if [3, 18].contains(engine.frame.action) { break }
            try expect(abs(engine.frame.x - landing) < 0.01, "逗玩后复位或擅自走开")
        }
        let elapsed = time - placed
        try expect((312...328).contains(elapsed) && [3, 18].contains(engine.frame.action),
                   "逗玩后首次自主行走于 \(elapsed) 秒，动作 \(engine.frame.action)")
        facts["first_walk_after_placement_ms"] = Int((elapsed * 1000).rounded())
    }
}
