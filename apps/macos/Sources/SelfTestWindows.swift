import AppKit
import QuartzCore

extension SelfTest {
    func testWindowFilter() throws {
        let area = CGRect(x: -1200, y: -990, width: 1200, height: 960)
        let rect = CGRect(x: -1300, y: -700, width: 900, height: 620)
        let owner = getpid() + 1
        func row(_ id: Int, pid: pid_t = owner, layer: Int = 0, visible: Bool = true,
                 alpha: Double = 1, frame: CGRect = rect) -> NSDictionary {
            [kCGWindowOwnerPID: pid, kCGWindowNumber: id, kCGWindowLayer: layer,
             kCGWindowIsOnscreen: visible, kCGWindowAlpha: alpha,
             kCGWindowBounds: frame.dictionaryRepresentation]
        }
        let rows = [row(0), row(1, pid: getpid()), row(2, layer: -1), row(3, layer: 3),
                    row(4, visible: false), row(5, alpha: 0), row(6, pid: owner + 1),
                    row(7, frame: rect.offsetBy(dx: 1500, dy: 0)), row(9), row(8)]
        let selected = WindowSnapshot.select(rows, in: area) { $0 == owner }
        try expect(selected.map(\.id) == [9, 8], "窗口过滤或层叠顺序错误")
        try expect(selected[0].left == rect.minX && selected[0].right == rect.maxX &&
                   selected[0].top == rect.minY && selected[0].bottom == rect.maxY,
                   "跨屏窗口被裁剪、重复翻转或缩放")
        let owned = WindowSnapshot.select(rows, in: area, fixtures: [1, 9]) { _ in true }
        try expect(owned.map(\.id) == [1], "自测夹具混入其他应用的窗口")
        let full = WindowSnapshot.select((1...270).map { row($0) }, in: area) { _ in true }
        try expect(full.count == 256 && full.last?.id == 256, "窗口采样未保留最前面的 256 项")
    }

    /// Only --self-test-windows orders these fixtures. Their backing stores are
    /// clear and click-through, with a normal layer and window alpha of one.
    private func fixture(_ rect: CGRect) -> NSPanel {
        let panel = NSPanel(contentRect: rect, styleMask: [.borderless, .nonactivatingPanel],
                            backing: .buffered, defer: false)
        panel.isReleasedWhenClosed = false
        panel.isRestorable = false
        panel.backgroundColor = .clear
        panel.isOpaque = false
        panel.hasShadow = false
        panel.hidesOnDeactivate = false
        panel.animationBehavior = .none
        panel.ignoresMouseEvents = true
        panel.level = .normal
        return panel
    }

    /// Run the same release, clock and support logic with simulated geometry
    /// or with WindowServer geometry restricted to two owned window IDs.
    func testWindows(native: Bool) throws {
        let desktop = native ? Desktop.current() : Desktop(top: 800, displays: [
            .init(id: 4, frame: CGRect(x: -1200, y: 800, width: 1200, height: 800),
                  usable: CGRect(x: -1200, y: 850, width: 1200, height: 710))
        ])
        let screen = try require(desktop.displays.first, "需要 macOS 图形会话")
        let area = desktop.flip(screen.usable)
        let original = CGRect(x: area.midX.rounded() - 230, y: area.midY.rounded(), width: 460, height: 150)
        let base = native ? fixture(desktop.flip(original)) : nil
        let front = native ? fixture(desktop.flip(original)) : nil
        defer {
            front?.close()
            if base?.isVisible == true { base?.close() }
        }
        let baseID = try require(CGWindowID(exactly: base?.windowNumber ?? 41), "夹具窗口编号无效")
        let frontID = try require(CGWindowID(exactly: front?.windowNumber ?? 42), "遮挡窗口编号无效")
        let ids: Set<CGWindowID> = [baseID, frontID]
        var simulated: [PvWindow] = []
        func arrange(_ ledge: CGRect?, covered: Bool = false) {
            defer {
                if native {
                    CATransaction.flush()
                    RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.05))
                }
            }
            guard let ledge else {
                base?.close()
                simulated = []
                return
            }
            let cover = ledge.offsetBy(dx: 0, dy: -48)
            if let base, let front {
                base.setFrame(desktop.flip(ledge), display: false)
                if !base.isVisible { base.orderBack(nil) }
                if covered {
                    front.setFrame(desktop.flip(cover), display: false)
                    front.order(.above, relativeTo: base.windowNumber)
                } else {
                    front.orderOut(nil)
                }
            } else {
                simulated = [PvWindow(id: UInt64(baseID), rect: ledge)]
                if covered { simulated.insert(PvWindow(id: UInt64(frontID), rect: cover), at: 0) }
            }
        }
        func sample(_ region: CGRect) -> [PvWindow] {
            guard native else { return simulated }
            // 默认只枚举本进程当前空间的窗口，按层叠顺序逐个读取两个夹具的矩形。
            var rows: [NSDictionary] = []
            for number in NSWindow.windowNumbers(options: []) ?? [] where ids.contains(number.uint32Value) {
                if let info = CGWindowListCopyWindowInfo(.optionIncludingWindow, number.uint32Value) as? [NSDictionary] {
                    rows.append(contentsOf: info)
                }
            }
            return WindowSnapshot.select(rows, in: region, fixtures: ids) { _ in false }
        }
        arrange(original)
        let first = try require(sample(area).first, "未采集到承托夹具")
        try expect(first.id == baseID && first.right > first.left && !NSApp.isActive, "夹具层级或焦点错误")

        var clock: TimeInterval = 10
        var reads = 0, ticks = 0
        let engine = try Engine(storage: .memory, uptime: { clock })
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "窗口自测领养失败")
        engine.send(.recover)
        let app = DesktopController(engine: engine, art: art, testDesktop: desktop) { region in
            reads += 1
            return sample(region)
        }
        app.start()
        defer { app.stop() }
        app.panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
        app.panel.orderFrontRegardless()
        app.panel.display()
        func tick() throws {
            clock += try require(app.nextWake, "承托或下落意外停表")
            app.advanceFrame()
            ticks += 1
            try observe(engine.frame)
            try expect(app.pet.tile == engine.frame.tile && app.pet.facingLeft == (engine.frame.facing_left != 0),
                       "承托或下落时显示格与核心不一致")
        }
        func settle() throws {
            for _ in 0..<1500 where !engine.frame.idle { try tick() }
            try expect(engine.frame.idle, "窗口动作没有落稳")
        }
        func record(_ name: String) throws {
            if !native { try exportWindow(app.pet, frame: engine.frame, windows: simulated,
                                         reference: original, name: "window-" + name) }
        }
        func drop(onto ledge: PvWindow, appearingDuringFlight: Bool = false, gentle: Bool = false) throws {
            let start = engine.frame.rect
            let contact = start.height * 250 / 256
            // Place the feet four points below the ledge. A snapshot taken
            // only after release would miss this shallow, immediate landing.
            let y = gentle ? ledge.top - contact + 4 + start.height / 2 : ledge.top - 160
            let point = CGPoint(x: (ledge.left + ledge.right) / 2, y: y)
            let before = reads
            try mouse(.leftMouseDown, app, at: CGPoint(x: start.midX, y: start.midY))
            try mouse(.leftMouseDragged, app, at: point, after: 0.2)
            try expect(engine.frame.action == 5 && reads == before, "拖拽期间错误采样")
            if appearingDuringFlight { simulated = [] }
            try mouse(.leftMouseUp, app, at: point, after: 0.1)
            try expect(reads == before + 1, "松手前没有刷新窗口")
            try expect(gentle ? engine.support == baseID : engine.frame.flying, "轻放或高放没有命中正确状态")
            if appearingDuringFlight { simulated = [ledge] }
            try settle()
            try expect(engine.support == baseID && abs(engine.frame.y + contact - ledge.top) < 0.1 &&
                       abs(desktop.flip(app.panel.frame).minY + contact - ledge.top) <= 0.51,
                       "脚底接触线没有落到窗口顶边")
        }
        func expectFall() throws {
            let y = engine.frame.y
            for _ in 0..<4 where engine.support != 0 { try tick() }
            try expect(engine.support == 0 && engine.frame.flying && engine.frame.y == y,
                       "失去承托后没有原地开始下落")
            try tick()
            try expect(engine.frame.y > y, "失去承托后未排程下落")
            try settle()
            try expect(engine.support == 0 && abs(engine.frame.rect.maxY - area.maxY) < 0.1,
                       "失去承托后未落回地面")
        }

        app.trigger(.pause)
        try expect(reads == 0 && app.nextWake == nil, "地面暂停仍有采样或唤醒")
        app.trigger(.resume)
        try drop(onto: first)
        try expect(reads > 1 && reads * 3 < ticks, "飞行未刷新或采样过密")
        facts["drop_reads"] = reads
        facts["drop_ticks"] = ticks
        try record("landing")
        let landed = engine.frame.rect
        let turnedAt = clock
        app.trigger(.stand)
        var turn: [UInt32] = []
        for _ in 0..<8 where engine.frame.tile >= 223 {
            if turn.last != app.pet.tile { turn.append(app.pet.tile) }
            try expect(engine.support == baseID && engine.frame.rect == landed, "窗沿转身时改变了落脚点")
            try tick()
        }
        try expect(turn == [227, 228, 229, 230] && app.pet.tile == 0 && engine.support == baseID &&
                   abs(clock - turnedAt - 0.167) < 0.0001, "窗沿轮询打断或延迟了转身")
        facts["window_transition_seen"] = turn
        app.trigger(.sit)
        for _ in 0..<8 where engine.frame.tile >= 223 { try tick() }
        try expect(engine.support == baseID && app.pet.tile == 95, "窗沿转身后没有坐稳")
        if !native {
            var idleTiles = Set<UInt32>()
            for _ in 0..<12 {
                try tick()
                idleTiles.insert(engine.frame.tile)
            }
            try expect(engine.support == baseID && idleTiles.count >= 4, "采样重置了待机动画时钟")
            app.updateDisplays(Desktop(top: 0, displays: []))
            let before = reads
            clock += 90
            app.advanceFrame()
            try expect(!app.ticking && app.nextWake == nil && reads == before, "无显示器时仍有采样")
            app.updateDisplays(desktop)
            try expect(engine.support == baseID && reads == before + 1, "恢复显示器时没有重新确认承托")
            // The simulated controller intentionally never orders its own panel.
            app.panel.orderFrontRegardless()
            app.panel.display()
        }
        let startX = engine.frame.x
        app.trigger(.walk)
        for _ in 0..<20 { try tick() }
        try expect(engine.frame.action == 3 && abs(engine.frame.x - startX) > 12 && engine.support == baseID,
                   "沿窗口行走失败")
        try record("walk")
        let walkingX = engine.frame.x
        app.trigger(.run)
        for _ in 0..<18 { try tick() }
        try expect(engine.frame.action == 18 && abs(engine.frame.x - walkingX) > 36 && engine.support == baseID,
                   "沿窗口小跑失败")
        try record("run")
        app.trigger(.stand)
        app.showInteraction()
        let prior = engine.frame.rect
        let moved = original.offsetBy(dx: 32, dy: 22)
        arrange(moved)
        let shifted = try require(sample(area).first, "移动后夹具丢失")
        try expect(shifted.id == baseID && shifted.left > first.left && shifted.top > first.top,
                   "夹具移动后 ID 或坐标方向错误")
        for _ in 0..<4 where engine.frame.rect == prior { try tick() }
        try expect(abs(engine.frame.x - prior.minX - shifted.left + first.left) < 0.1 &&
                   abs(engine.frame.y - prior.minY - shifted.top + first.top) < 0.1 &&
                   app.interaction != nil && engine.frame.next_ms == 0, "跟随窗口时位置错误或打断了互动")
        try record("follow")
        arrange(moved, covered: true)
        try expect(sample(area).map(\.id) == [UInt64(frontID), UInt64(baseID)], "前景遮挡层次错误")
        try record("occluded")
        try expectFall()
        try expect(app.interaction != nil && app.nextWake == nil, "窗口下落打断互动或地面仍在轮询")
        app.closeInteraction()

        arrange(original)
        try drop(onto: try require(sample(area).first, "恢复夹具失败"), appearingDuringFlight: !native)
        app.trigger(.highFive)
        for _ in 0..<12 where !engine.frame.awaitingHighFive { try tick() }
        try expect(engine.frame.awaitingHighFive && engine.support == baseID, "窗沿上没有举爪")
        let body = CGPoint(x: engine.frame.rect.midX, y: engine.frame.rect.midY)
        let mood = engine.frame.mood
        try mouse(.leftMouseDown, app, at: body)
        try mouse(.leftMouseUp, app, at: body)
        try expect(app.gesture.deadline != nil && app.nextWake != nil, "等待击掌时停止了窗沿检测")
        arrange(CGRect(origin: original.origin, size: CGSize(width: 92, height: original.height)))
        try expectFall()
        try expect(app.gesture.deadline == nil && engine.frame.mood == mood, "失去承托后仍结算击掌")
        for turning in [false, true] {
            arrange(original)
            try drop(onto: try require(sample(area).first, "重置夹具失败"), gentle: true)
            app.trigger(.sit)
            if turning { app.trigger(.stand) }
            let nose = CGPoint(x: engine.frame.rect.midX, y: engine.frame.rect.midY)
            try mouse(.leftMouseDown, app, at: nose)
            try mouse(.leftMouseUp, app, at: nose)
            try expect(app.pet.tile == (turning ? 227 : 95) &&
                       app.gesture.pendingTouch == (turning ? .pat : .touchFace), "窗沿上没有按显示格保存分区")
            arrange(original, covered: true)
            let deadline = try require(app.gesture.deadline, "窗沿上的待定单击期限缺失")
            app.settleClick(at: deadline)
            try expectFall()
            try expect(app.gesture.deadline == nil && engine.frame.mood == mood, "窗沿失效后仍有待定分区单击")
        }
        arrange(original)
        try drop(onto: try require(sample(area).first, "恢复轻放夹具失败"), gentle: true)
        app.trigger(.pause)
        try expect(engine.frame.next_ms == 0 && app.nextWake != nil, "暂停时没有维护承托")
        if let base, let front {
            try testWindowClock(area: area, ledge: first, sample: sample, hide: { base.orderOut(nil) })
            // Leave room to the right for a complete outward leap and a catcher.
            arrange(original.offsetBy(dx: -190, dy: 0))
            let launch = try require(sample(area).first, "未能摆放起跳窗沿")
            try testWindowLeap(desktop: desktop, area: area, ledge: launch, lower: front, sample: sample)
            arrange(original)
        }
        app.trigger(.roll)
        try tick()
        try expect(engine.frame.action == 24 && engine.support == baseID && engine.frame.paused == 1,
                   "窗沿暂停状态下未能原地表演")
        arrange(nil)
        try expect(sample(area).isEmpty, "关闭后仍有夹具")
        try expectFall()
        try expect(app.nextWake == nil && !app.ticking && !NSApp.isActive, "地面停表或焦点检查失败")
        facts["window_source"] = native ? "WindowServer-owned" : "synthetic"
        facts["window_cases"] = ["release", "landing", "walk", "run", "follow", "occlusion", "pending-highfive",
                                 "turn", "pending-touch", "pending-transition", "shrink", "gentle", "performance", "close"]
            + (native ? ["orderOut", "runLoop", "tease-ledge", "late-catch"] :
                ["new-window-in-flight", "display-change"])
    }

    /// Exercise the production timer on an off-screen pet. Both empty,
    /// click-through panels belong to this test. The catcher enters the
    /// WindowServer list only after the pet has actually left its support.
    private func testWindowLeap(desktop: Desktop, area: CGRect, ledge: PvWindow, lower: NSPanel,
                                sample: @escaping (CGRect) -> [PvWindow]) throws {
        let engine = try Engine(storage: .memory)
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "真实窗沿追玩测试未能领养")
        let x = ledge.right - 40 - 48
        let contact = engine.frame.size * 250 / 256
        engine.windows(sample(area))
        engine.drag(to: CGPoint(x: x, y: ledge.top - contact + 2))
        engine.release(velocity: .zero)
        engine.step(350)
        let origin = engine.frame.rect
        let room = area.maxX - origin.midX
        try expect(engine.support == ledge.id && room > 256 && area.maxY - ledge.top > 178,
                   "显示器可用区不足以摆放上下两层窗沿和追玩目标")
        let smoke = SmokeProbe(active: true)
        var reads = 0, inFlight = 0, airSnapshots = 0
        let input = DesktopController.PointerInput(buttonDown: { false }, location: {
            let dy = [12.0, 36, 60][min(reads, 2)]
            reads += 1
            if engine.frame.action == 20 && engine.support == 0 { inFlight += 1 }
            return desktop.flip(CGPoint(x: origin.midX + 256, y: origin.midY - dy))
        })
        let app = DesktopController(engine: engine, art: art, smoke: smoke, testPointer: input) { region in
            if engine.support == 0 { airSnapshots += 1 }
            return sample(region)
        }
        app.start()
        defer { app.stop(); lower.orderOut(nil) }
        let lowerID = UInt64(lower.windowNumber)
        let start = engine.uptime()
        var introduced = false, missed = false, glided = false
        let top = min(ledge.top + 172, area.maxY - 104)
        while engine.uptime() - start < 5 {
            RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.008))
            let frame = engine.frame
            if !introduced && frame.action == 20 && engine.support == 0 {
                lower.setFrame(desktop.flip(CGRect(x: origin.midX + 40, y: top, width: 288, height: 96)),
                               display: false)
                lower.orderBack(nil)
                CATransaction.flush()
                introduced = true
            }
            if (235...238).contains(frame.tile) { missed = true }
            if frame.action == 7 { glided = true }
            if frame.idle && engine.support == lowerID { break }
        }
        // AppKit may constrain even a transparent panel to the usable area.
        // Compare contact against the measured surface, as the core does.
        let catcher = try require(sample(area).first { $0.id == lowerID }, "未采集到新下层窗口")
        let error = engine.frame.y + contact - catcher.top
        try expect(introduced && missed && glided && engine.support == lowerID && engine.frame.action == 15 &&
                   catcher.top > ledge.top && abs(error) < 0.1 && inFlight >= 2 && airSnapshots >= 5,
                   "真实主循环踏空或承接失败，空中观察 \(inFlight)，窗口采样 \(airSnapshots)，" +
                   "踏空 \(missed)，滑翔 \(glided)，格 \(engine.frame.tile)，落差 \(error)，" +
                   "支撑正确 \(engine.support == lowerID)")
        let landed = engine.frame.rect
        lower.setFrameOrigin(lower.frame.offsetBy(dx: -13, dy: 10).origin)
        CATransaction.flush()
        let moved = engine.uptime()
        while engine.frame.rect == landed && engine.uptime() - moved < 1 {
            RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.01))
        }
        let movedWindow = try require(sample(area).first { $0.id == lowerID }, "移动时下层窗口消失")
        let dx = movedWindow.left - catcher.left, dy = movedWindow.top - catcher.top
        try expect(dx < 0 && dy < 0 && engine.support == lowerID && engine.frame.rect == landed.offsetBy(dx: dx, dy: dy),
                   "真实窗口移动 \(dx)、\(dy)，跟随 \(engine.frame.x - landed.minX)、\(engine.frame.y - landed.minY)")
        try expect(!NSApp.isActive && smoke.draws > 0, "离屏追玩未绘制或抢焦点")
        facts["tease_live_pointer_reads"] = reads
        facts["tease_live_air_reads"] = inFlight
        facts["tease_live_air_window_reads"] = airSnapshots
        facts["tease_live_contact_error_pt"] = error
        facts["tease_live_ledge_catches"] = 1
    }

    /// A second pet uses the real run loop, not the simulated stepper. The
    /// smoke configuration keeps its nonactivating panel off every display.
    private func testWindowClock(area: CGRect, ledge: PvWindow, sample: @escaping (CGRect) -> [PvWindow],
                                 hide: () -> Void) throws {
        let engine = try Engine(storage: .memory)
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "实时计时器测试领养失败")
        engine.send(.recover)
        engine.send(.pause)
        let smoke = SmokeProbe(active: true)
        var reads = 0
        let app = DesktopController(engine: engine, art: art, smoke: smoke) { region in
            reads += 1
            return sample(region)
        }
        app.start()
        defer { app.stop() }
        func waitFor(_ condition: @autoclosure () -> Bool, _ reason: String, timeout: TimeInterval = 2) throws {
            let deadline = engine.uptime() + timeout
            while !condition() {
                guard engine.uptime() < deadline else { throw PetError.test(reason) }
                RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.01))
            }
        }
        try expect(!app.ticking && reads == 0, "地面暂停时启动了计时器")
        engine.drag(to: CGPoint(x: (ledge.left + ledge.right - engine.frame.size) / 2, y: ledge.top - 132))
        engine.windows(sample(area))
        engine.release(velocity: .zero)
        app.render()
        try waitFor(engine.support == ledge.id && engine.frame.next_ms == 0, "真实计时器没有推进到窗沿")
        let stable = reads
        RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.6))
        try expect(app.ticking && (1...3).contains(reads - stable), "暂停时承托轮询过密或中断")
        facts["support_reads_600ms"] = reads - stable
        hide()
        try waitFor(engine.support == 0 && engine.frame.flying && app.ticking, "隐藏窗口后计时器未恢复动画")
        try waitFor(engine.frame.idle && !app.ticking, "下落结束后未停表", timeout: 2 + area.height / 250)
        let onFloor = (reads, smoke.advances)
        RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.4))
        try expect(onFloor == (reads, smoke.advances) && engine.frame.rect.maxY == area.maxY,
                   "暂停落地后仍有采样或唤醒")
        facts["paused_floor_wakeups_400ms"] = smoke.advances - onFloor.1
        app.trigger(.resume)
        try waitFor(smoke.advances > onFloor.1, "恢复自主活动后未唤醒")
        try expect(reads == onFloor.0, "地面动画仍在枚举窗口")
        app.trigger(.stand)
        try expect(app.pet.tile == 227 && app.ticking, "真实计时器没有调度转身")
        try waitFor(engine.frame.tile < 223, "真实计时器停在过渡格")
        try expect(engine.frame.action == 1 && app.pet.tile == engine.frame.tile, "转身没有落到站姿")
        app.trigger(.sit)
        try expect(app.pet.tile == 230, "站姿没有开始坐下")
        app.trigger(.reduceMotion)
        let still = smoke.advances
        RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.4))
        try expect(!app.ticking && app.nextWake == nil && app.pet.tile == 95 && smoke.advances == still &&
                   reads == onFloor.0, "减弱动效未取消过渡或仍在唤醒")
        facts["reduced_floor_wakeups_400ms"] = smoke.advances - still
    }
}

private extension PvWindow {
    init(id: UInt64, rect: CGRect) {
        self.init(id: id, left: rect.minX, top: rect.minY, right: rect.maxX, bottom: rect.maxY)
    }
}
