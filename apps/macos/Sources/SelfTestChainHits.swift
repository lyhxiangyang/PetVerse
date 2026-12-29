import AppKit
import QuartzCore

extension SelfTest {
    /// The lower and guard panels already belong to the isolated alpha test.
    /// Queries never start above the guard. A deliberately *non-passive*
    /// duplicate of the same art proves this probe would detect a regression.
    func nativeChainHits(pet: PetView, upper: PetPanel, lower: PetPanel, guardWindow: PetPanel,
                         center: CGRect, target: (CGPoint) -> Int) throws {
        let level = upper.level.rawValue + 1
        try expect(level < guardWindow.level.rawValue && guardWindow.level.rawValue <
                   Int(CGWindowLevelForKey(.desktopWindow)), "提示测试层越过了自有对照窗")
        var samples = 0
        func flush() {
            CATransaction.flush()
            RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.12))
        }
        for role in Builtin.allCases {
            let suite = role == .starmoon ? self : SelfTest(art: try Artwork.bundled(role), output: output)
            if role == .qingya {
                // All zoned poses (standing, seated, resting, glance),
                // plus all twelve new ending, reunion and answer cells.
                let tiles: [UInt32] = [0,1,2,6,7,8,50,51] + Array(202...213)
                let view = PetView()
                let host = PetPanel(view: view)
                defer { host.close() }
                host.appearance = NSAppearance(named: .aqua)
                let pixels = try suite.compareAlpha(host, pet: view, cells: tiles)
                try expect(pixels == tiles.count * 2 * 5 * (96*96 + 104*104) && !host.isVisible,
                           "晴芽各触区与新姿势的透明像素检查未跑全")
            }
            for size in [96,104] {
                let rect = center.insetBy(dx: (center.width-CGFloat(size))/2, dy: (center.height-CGFloat(size))/2)
                upper.setFrame(rect, display: false)
                for (i, rule) in Route.routes(role).enumerated() {
                    let run = try ChainRun(suite, role: role, size: size, left: i == 1)
                    defer { run.app.stop() }
                    try run.show(rule)
                    let panel = try require(run.app.chain.panel, "未建立原生提示层")
                    let hint = try require(run.app.chain.hint, "缺少原生提示视图")
                    defer { panel.orderOut(nil) }
                    let side = Int((CGFloat(size)*upper.backingScaleFactor).rounded())
                    let sprite = try require(suite.art.sprite(physical: run.frame.physical, pixels: side), "缺少实际主体图")
                    pet.display(sprite: sprite, frame: run.frame)
                    upper.display()
                    panel.level = NSWindow.Level(level)
                    panel.collectionBehavior = guardWindow.collectionBehavior
                    panel.setFrame(rect, display: false)
                    try expect(panel.ignoresMouseEvents && !panel.canBecomeKey && !panel.canBecomeMain &&
                               panel.level.rawValue == level, "提示层取得鼠标、焦点或暴露在桌面上")
                    panel.display()
                    panel.orderFrontRegardless()
                    flush()
                    let anchor = hint.centerPoint
                    try expect(panel.isVisible && !panel.isKeyWindow && hint.drawn &&
                               pet.hitTest(anchor) === pet && target(anchor) == upper.windowNumber,
                               "真实提示抢占了可摸目标")
                    // Put just this test marker on a transparent corner.
                    // The marked pixel must still reach our own lower panel.
                    let clear = CGPoint(x: 11, y: CGFloat(size)-11)
                    hint.configure(center: clear, mark: PV_CHAIN_MARK_STAR)
                    panel.display()
                    flush()
                    try expect(hint.drawn && pet.hitTest(clear) == nil && target(clear) == lower.windowNumber,
                               "真实提示扩大了透明区域命中")
                    let control = ChainHint()
                    let trap = PetPanel(view: control)
                    defer { trap.orderOut(nil); trap.close() }
                    trap.level = NSWindow.Level(level)
                    trap.collectionBehavior = guardWindow.collectionBehavior
                    trap.setFrame(rect, display: false)
                    control.configure(center: clear, mark: PV_CHAIN_MARK_STAR)
                    try expect(!trap.ignoresMouseEvents && !trap.canBecomeKey && trap.level.rawValue == level,
                               "反例未使用隔离测试层")
                    trap.display()
                    trap.orderFrontRegardless()
                    flush()
                    try expect(control.drawn && target(clear) == trap.windowNumber, "原生点透反例漏报")
                    samples += 1
                }
            }
            includeAssertions(from: suite)
        }
        try expect(samples == 8 && NSApp.keyWindow == nil, "原生接龙点透缺项或取得焦点")
    }
}
