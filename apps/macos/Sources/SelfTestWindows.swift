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
        var errors = 0
        let filtered = WindowSnapshot.select([row(0, layer: 1), row(0, pid: 0, alpha: 0),
            row(0, frame: rect.offsetBy(dx: 1500, dy: 0)), row(9), row(0)], in: area,
            onFailure: { errors += 1 }, isRegular: { _ in true })
        try expect(filtered.map(\.id) == [9] && errors == 1 &&
                   !WindowSnapshot.Result(windows: full, reliable: true).complete &&
                   !WindowSnapshot.Result(windows: filtered + filtered, reliable: true).complete &&
                   WindowSnapshot.Result(windows: [], reliable: true).complete, "无关窗、未知遮挡或截断判断错误")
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

    /// Reuse the same bounded source before testing manual drops. In the
    /// native route it can only contain the two owned, transparent fixtures.
    private func testWindowVisit(in temp: URL, desktop: Desktop, target: PvWindow,
                                 read: @escaping (CGRect) -> [PvWindow]) throws {
        let clock = Clock()
        let file = temp.appendingPathComponent("window-visit.sqlite3")
        let engine = try Engine(art: art, storage: .single(file), uptime: { clock.uptime },
                                calendarClock: clock.calendar)
        engine.bounds(desktop.flip(desktop.displays[0].usable))
        try expect(engine.save(name: "", renaming: false), "承托回放无法领养")
        var reads = 0
        // A fresh SINGLE scene also needs an explicitly available synthetic
        // session. Never substitute real session or idle observations here.
        let source = TalkFixture()
        let app = DesktopController(engine: engine, testDesktop: desktop, testSignals: source.signals, testScene: { area in
            reads += 1
            let rows = read(area)
            return .init(windows: rows, reliable: rows.count == 1 && rows[0].id == target.id)
        })
        app.start()
        defer { app.stop() }
        let start = clock.unixMS
        var lift = false
        while clock.unixMS - start < 60_000 && engine.support == 0 {
            let gap = try require(app.nextWake, "自有窗回放停表")
            clock.advance(Int((gap * 1000).rounded()))
            app.advanceFrame()
            lift = lift || engine.frame.has(PV_FLAG_ROAM_AIR)
        }
        try expect(lift && engine.support == target.id && clock.unixMS - start <= 60_000 &&
                   (3...60).contains(reads) && abs(engine.frame.y + art.pack.foot(engine.frame.size) - target.top) < 0.01 &&
                   !app.panel.isVisible && !NSApp.isActive && source.gateReads > 0 && source.idleReads == 0,
                   "自有窗没有按时自主接住或采样过密，t=\(clock.unixMS-start) reads=\(reads) lift=\(lift) support=\(engine.support)")
        print("window visit t=\(clock.unixMS-start) reads=\(reads) lift=\(lift) support=\(engine.support)")
        _ = try capturePose(app)
    }

    private var virtualWindowsDesktop: Desktop {
        Desktop(top: 800, displays: [
            .init(id: 4, frame: CGRect(x: -1200, y: 800, width: 1200, height: 800),
                  usable: CGRect(x: -1200, y: 850, width: 1200, height: 710))
        ])
    }

    #if PETVERSE_DEV
    /// The unordered first half of the window test, with the same negative
    /// origin, target, and unseeded adoption. No WindowServer ordering.
    func testSyntheticVisit(in temp: URL) throws {
        let desktop = virtualWindowsDesktop
        let area = desktop.flip(desktop.displays[0].usable)
        let rect = CGRect(x: area.midX.rounded() - 214, y: area.midY.rounded(), width: 460, height: 150)
        let target = PvWindow(id: 41, rect: rect)
        try testWindowVisit(in: temp, desktop: desktop, target: target, read: { _ in [target] })
    }
    #endif

    /// Run the same release, clock and support logic with simulated geometry
    /// or with WindowServer geometry restricted to two owned window IDs.
    func testWindows(native: Bool, in temp: URL) throws {
        let desktop = native ? Desktop(top: 720, displays: [
            .init(id: 1, frame: CGRect(x: 0, y: 0, width: 960, height: 720),
                  usable: CGRect(x: 0, y: 0, width: 960, height: 720))
        ]) : virtualWindowsDesktop
        let screen = try require(desktop.displays.first, "需要 macOS 图形会话")
        let area = desktop.flip(screen.usable)
        let original = CGRect(x: area.midX.rounded() - 214, y: area.midY.rounded(), width: 460, height: 150)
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
        var originOffset: Double?
        func sample(_ region: CGRect) -> [PvWindow] {
            guard native else { return simulated }
            // 默认只枚举本进程当前空间的窗口，按层叠顺序逐个读取两个夹具的矩形。
            var rows: [NSDictionary] = []
            for number in NSWindow.windowNumbers(options: []) ?? [] where ids.contains(number.uint32Value) {
                if let info = CGWindowListCopyWindowInfo(.optionIncludingWindow, number.uint32Value) as? [NSDictionary] {
                    rows.append(contentsOf: info)
                }
            }
            // Relate CG and synthetic AppKit coordinates using the first
            // owned fixture only. No display or other app query is needed.
            var owned = WindowSnapshot.select(rows, in: .infinite, fixtures: ids) { _ in false }
            if originOffset == nil, let reference = owned.first(where: { $0.id == baseID }), let base {
                originOffset = reference.top - desktop.flip(base.frame).minY
            }
            for i in owned.indices {
                owned[i].top -= originOffset ?? 0
                owned[i].bottom -= originOffset ?? 0
            }
            return owned
        }
        arrange(original)
        let first = try require(sample(area).first, "未采集到承托夹具")
        try expect(first.id == baseID && first.right > first.left && !NSApp.isActive, "夹具层级或焦点错误")

        try testWindowVisit(in: temp, desktop: desktop, target: first, read: sample)

        var clock: TimeInterval = 10
        var reads = 0, ticks = 0
        let engine = try makeEngine(storage: .memory, uptime: { clock })
        engine.bounds(area)
        try expect(engine.save(name: "", renaming: false), "窗口自测领养失败")
        engine.send(.recover)
        let app = DesktopController(engine: engine, testDesktop: desktop, testWindows: { region in
            reads += 1
            return sample(region)
        })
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
            let contact = art.pack.foot(start.height)
            // Place the feet four points below the ledge. A snapshot taken
            // only after release would miss this shallow, immediate landing.
            let y = gentle ? ledge.top - contact + 4 + start.height / 2 : ledge.top - 160
            let point = CGPoint(x: (ledge.left + ledge.right) / 2, y: y)
            let before = reads
            let fromLedge = engine.support != 0
            try mouse(.leftMouseDown, app, at: CGPoint(x: start.midX, y: start.midY))
            try mouse(.leftMouseDragged, app, at: point, after: 0.2)
            try expect(engine.frame.action == (fromLedge ? 46 : 5) && reads == before, "拖拽期间错误采样")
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
        for size in [104, 96] {
            app.trigger(size == 104 ? .size104 : .size96)
            try expect(engine.frame.size == Double(size) && engine.support == baseID &&
                       abs(engine.frame.y + art.pack.foot(engine.frame.size) - first.top) < 1e-6,
                       "更改尺寸时离开窗沿")
        }
        let turnedAt = clock
        app.trigger(.stand)
        var turn: [UInt32] = []
        for _ in 0..<8 where engine.frame.has(PV_FLAG_TRANSITION) {
            if turn.last != app.pet.tile { turn.append(app.pet.tile) }
            try expect(engine.support == baseID && engine.frame.rect == landed, "窗沿转身时改变了落脚点")
            try tick()
        }
        try expect(turn == [211, 212, 213, 214] && app.pet.tile == 0 && engine.support == baseID &&
                   abs(clock - turnedAt - 0.167) < 0.0001, "窗沿轮询打断或延迟了转身")
        facts["window_transition_seen"] = turn
        app.trigger(.sit)
        for _ in 0..<8 where engine.frame.has(PV_FLAG_TRANSITION) { try tick() }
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
        try expect(engine.frame.event == PV_EVT_CHAT_OPEN && engine.frame.action == 63, "开启互动没有回应")
        _ = try capturePose(app)
        try settle()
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
        try selectPerformance(app, index: 0)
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
            try expect(app.pet.tile == (turning ? 211 : 95) &&
                       app.gesture.pendingTouch != nil && (engine.frame.zone_set == 0) == turning, "窗沿上没有按显示格保存分区")
            arrange(original, covered: true)
            let deadline = try require(app.gesture.deadline, "窗沿上的待定单击期限缺失")
            app.settleClick(at: deadline)
            try expectFall()
            try expect(app.gesture.deadline == nil && engine.frame.mood == mood, "窗沿失效后仍有待定分区单击")
        }
        // An actual button-down must freeze an eligible high five, but never
        // pin a pet in mid-air when its window moves away or disappears.
        for inviting in [false, true] {
            arrange(original)
            let source = try require(sample(area).first, "按住前恢复窗沿失败")
            try drop(onto: source, gentle: true)
            if inviting {
                try selectPerformance(app, index: 0)
                for _ in 0..<12 where !engine.frame.awaitingHighFive { try tick() }
                try expect(engine.frame.awaitingHighFive, "按住前没有发出邀请")
            }
            let held = engine.frame
            let down = CGPoint(x: held.rect.midX, y: held.rect.midY)
            try mouse(.leftMouseDown, app, at: down)
            try expect(app.gesture.isDown && app.nextWake != nil, "按下中停止检查窗沿")
            arrange(moved)
            let destination = try require(sample(area).first, "按住时移动夹具丢失")
            let dx = destination.left - source.left, dy = destination.top - source.top
            try tick()
            let actual = engine.frame
            try expect(destination.id == source.id && dx > 0 && dy > 0 &&
                       abs(actual.x - held.x - dx) < 1e-6 && abs(actual.y - held.y - dy) < 1e-6,
                       "按住时跟随异常，夹具移动 \(dx),\(dy)，桌宠移动 \(actual.x - held.x),\(actual.y - held.y)")
            try expect(app.gesture.isDown && actual.tile == held.tile && held.awaitingHighFive == actual.awaitingHighFive,
                       "按住时丢失按下姿势，按下 \(app.gesture.isDown)，图块 \(held.tile) → \(actual.tile)")
            arrange(moved, covered: true)
            try tick()
            try expect(!app.gesture.isDown && !app.pet.pressed && engine.support == 0 && engine.frame.flying,
                       "按住期间失去承托没有立即撤销手势")
            try mouse(.leftMouseUp, app, at: down)
            try expect(app.gesture.deadline == nil && engine.frame.mood == held.mood, "失去承托后仍然结算按下")
            try settle()
        }
        arrange(original)
        try drop(onto: try require(sample(area).first, "恢复轻放夹具失败"), gentle: true)
        app.trigger(.pause)
        try expect(engine.frame.next_ms == 0 && app.nextWake != nil, "暂停时没有维护承托")
        if let base {
            let before = reads
            for _ in 0..<2 { try tick() }
            try expect(reads - before == 2 && app.nextWake == 0.25, "暂停时窗沿时钟未按期运行")
            facts["support_reads_600ms"] = reads - before
            base.orderOut(nil)
            CATransaction.flush()
            try expectFall()
            let afterFall = reads
            clock += 0.4
            app.advanceFrame()
            try expect(app.nextWake == nil && reads == afterFall, "落地后未停止窗沿检测")
            facts["paused_floor_wakeups_400ms"] = reads - afterFall
            app.trigger(.resume)
            app.trigger(.stand)
            try tick()
            try expect(engine.frame.has(PV_FLAG_TRANSITION), "没有调度转身")
            app.trigger(.reduceMotion)
            let quiet = reads
            clock += 0.4
            app.advanceFrame()
            try expect(app.nextWake == nil && reads == quiet, "减弱动效未取消过渡或仍在唤醒")
            facts["reduced_floor_wakeups_400ms"] = reads - quiet
            app.trigger(.normalMotion)
            app.trigger(.pause)
            arrange(original)
            try drop(onto: try require(sample(area).first, "窗沿恢复失败"), gentle: true)
        }
        try selectPerformance(app, index: 3)
        try tick()
        try expect(engine.frame.action == 24 && engine.support == baseID && engine.frame.paused == 1,
                   "窗沿暂停状态下未能原地表演")
        arrange(nil)
        try expect(sample(area).isEmpty, "关闭后仍有夹具")
        try expectFall()
        try expect(app.nextWake == nil && !app.ticking && !NSApp.isActive, "地面停表或焦点检查失败")
        facts["window_source"] = native ? "WindowServer-owned" : "synthetic"
        facts["window_cases"] = ["release", "landing", "walk", "run", "follow", "occlusion", "pending-highfive",
                                 "turn", "pending-touch", "pending-transition", "held-touch", "held-highfive", "resize", "shrink", "gentle", "performance", "close"]
            + (native ? ["orderOut", "manual-clock"] :
                ["new-window-in-flight", "display-change"])
    }

}

extension PvWindow {
    init(id: UInt64, rect: CGRect) {
        self.init(id: id, left: rect.minX, top: rect.minY, right: rect.maxX, bottom: rect.maxY)
    }
}
