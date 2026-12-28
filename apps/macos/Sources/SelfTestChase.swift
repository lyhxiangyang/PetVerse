import AppKit

extension SelfTest {
    /// A virtual AppKit point on the upper-left display. Each read happens
    /// inside the controller, on its normal animation and observation clock.
    func testChase() throws {
        let desktop = Desktop(top: 800, displays: [
            .init(id: 6, frame: CGRect(x: -1800, y: 800, width: 1800, height: 1000),
                  usable: CGRect(x: -1800, y: 860, width: 1800, height: 900))
        ])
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
            let ledge = PvWindow(id: 53, left: area.minX + 50, top: area.midY,
                                 right: area.maxX - 50, bottom: area.maxY - 40)
            var windowReads = 0
            let app = DesktopController(engine: engine, art: art, testDesktop: desktop, testPointer: source) { _ in
                windowReads += 1
                return left ? [] : [ledge]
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
            let origin = engine.frame.rect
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
                for _ in 0..<8 where reads == previous { try tick() }
                try expect(reads == previous + 1, "一次观察未恰好读取一个模拟点")
                if let milliseconds {
                    try expect(abs((time - start) * 1000 - Double(milliseconds)) < 0.01, "短时钟重置了另一个到期时间")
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
            func finishPlay(_ code: UInt32) throws {
                let launched = time, samples = reads
                var seen = Set<UInt32>()
                var reach = 0.0, rise = 0.0
                for _ in 0..<80 where engine.frame.action == code {
                    let frame = engine.frame
                    seen.insert(frame.tile)
                    try sampleLiveTile(app, rendered: true)
                    if code == 20 && frame.tile <= 137 { try expect(frame.rect == origin, "蓄力阶段提前移动") }
                    reach = max(reach, direction * (frame.x - origin.minX))
                    rise = max(rise, origin.minY - frame.y)
                    try expect(app.pet.facingLeft == left && engine.pointerDelay == 0, "逗玩期间镜像或观察状态错误")
                    try tick()
                }
                let ms = Int(((time - launched) * 1000).rounded())
                if code == 20 {
                    try expect(reach > 30 && rise > 30 && seen == Set(135...150) && ms == 667,
                               "高处追逐的时长、运动方向或逐帧覆盖不正确")
                    facts["chase_duration_ms"] = ms
                } else {
                    try expect(reach < origin.width / 4 && rise < 1 && seen == Set(4...7) && ms == 400,
                               "低处轻拨有跳跃、漏帧或时长错误")
                    facts["swat_duration_ms"] = ms
                }
                try expect(engine.frame.rect == origin && engine.frame.idle && reads == samples &&
                           engine.frame.mood == mood && app.interaction == nil, "逗玩未归位、额外读取指针或触发了交互")
                try expect(left ? engine.support == 0 : engine.support == ledge.id, "逗玩后丢失了承托")
            }
            func wave(high: Bool) throws {
                let began = time
                let center: CGFloat = high ? -68 : 14
                for delta: CGFloat in [0, 10, -4, 8, -6, 8] where !playing() {
                    try sample(target(direction * 110, center + delta))
                }
                try expect(engine.frame.action == (high ? 20 : 2) && time - began < 1,
                           high ? "高处来回晃动没有追逐" : "低处来回晃动没有轻拨")
            }
            try sample(target(direction * 264, -64), after: 180)
            try expect(engine.frame.tile == 95, "首个远点提前改变姿态")
            try tick()
            try expect(abs(time - start - 0.25) < 0.0001 && reads == before + 1 &&
                       engine.frame.tile == 96, "指针观察延迟了 250 毫秒换帧")
            try sample(target(direction * 184, -64), after: 110)
            for dx: CGFloat in [160, 136, 112] where !playing() {
                try sample(target(direction * dx, -64), after: 60)
            }
            try expect(engine.frame.action == 20 && engine.frame.tile == 135 &&
                       engine.frame.facing_left == (left ? 1 : 0), "靠近没有触发正确方向的蓄力首帧")
            facts["chase_input_reads"] = reads - before
            try finishPlay(20)
            try expect(left ? windowReads == windowsBefore : (4...5).contains(windowReads - windowsBefore),
                       "追逐期间漏查承托或额外枚举窗口")

            // 不移远、不重置宠物，落稳后直接轻晃。随后静止、跨屏和快速掠过都必须清空候选。
            try wave(high: false)
            try finishPlay(2)
            try wave(high: true)
            try finishPlay(20)
            for _ in 0..<10 {
                try sample(target(direction * 110, 16))
                try expect(!playing(), "静止时再次发起追逐")
            }
            try expect(engine.pointerDelay == 180, "追逐后静止未降频")
            try wave(high: false)
            try finishPlay(2)
            try sample(nil)
            try sample(CGPoint(x: 100, y: 100))
            for dx: CGFloat in [210, 96, -90, -208, -450] {
                try sample(target(direction * dx, -24))
                try expect(!playing(), "无效、跨屏或快速掠过时误触")
            }
            try wave(high: true)
            if !left {
                try finishPlay(20)
                continue
            }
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
        facts["chase_cases"] = ["near", "stationary", "left-96", "right-104-window", "repeat", "low", "high", "fast-pass", "same-screen-exit",
                                "invalid", "sleep", "button", "menu", "chat", "hover", "double-click", "drag"]
    }
}
