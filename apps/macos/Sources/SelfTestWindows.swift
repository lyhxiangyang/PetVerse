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
            native ? WindowSnapshot.current(in: region, fixtures: ids) : simulated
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
        }
        func settle() throws {
            for _ in 0..<500 where !engine.frame.idle { try tick() }
            try expect(engine.frame.idle, "窗口动作没有落稳")
        }
        func record(_ name: String) throws {
            if !native { try exportWindow(app.pet, frame: engine.frame, windows: simulated,
                                         reference: original, name: "window-" + name) }
        }
        func drop(onto ledge: PvWindow) throws {
            let start = engine.frame.rect
            let point = CGPoint(x: (ledge.left + ledge.right) / 2, y: ledge.top - 160)
            let before = reads
            try mouse(.leftMouseDown, app, at: CGPoint(x: start.midX, y: start.midY))
            try mouse(.leftMouseDragged, app, at: point, after: 0.2)
            try expect(engine.frame.action == 5 && reads == before, "拖拽期间错误采样")
            try mouse(.leftMouseUp, app, at: point, after: 0.1)
            try expect(engine.frame.flying && reads == before + 1, "松手前没有刷新窗口")
            try settle()
            try expect(engine.support == baseID && abs(engine.frame.y + engine.frame.size * 250/256 - ledge.top) < 0.1,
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
        let startX = engine.frame.x
        app.trigger(.walk)
        for _ in 0..<20 { try tick() }
        try expect(engine.frame.action == 3 && abs(engine.frame.x - startX) > 12 && engine.support == baseID,
                   "沿窗口行走失败")
        try record("walk")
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
        try drop(onto: try require(sample(area).first, "恢复夹具失败"))
        arrange(CGRect(origin: original.origin, size: CGSize(width: 92, height: original.height)))
        try expectFall()
        arrange(original)
        try drop(onto: try require(sample(area).first, "重置夹具失败"))
        app.trigger(.pause)
        try expect(engine.frame.next_ms == 0 && app.nextWake != nil, "暂停时没有维护承托")
        arrange(nil)
        try expect(sample(area).isEmpty, "关闭后仍有夹具")
        try expectFall()
        try expect(app.nextWake == nil && !app.ticking && !NSApp.isActive, "地面停表或焦点检查失败")
        facts["window_source"] = native ? "WindowServer-owned" : "synthetic"
        facts["window_cases"] = ["release", "landing", "walk", "follow", "occlusion", "shrink", "close"]
    }
}

private extension PvWindow {
    init(id: UInt64, rect: CGRect) {
        self.init(id: id, left: rect.minX, top: rect.minY, right: rect.maxX, bottom: rect.maxY)
    }
}
