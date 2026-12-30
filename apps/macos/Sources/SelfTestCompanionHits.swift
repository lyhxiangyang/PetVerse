import AppKit
import QuartzCore

extension SelfTest {
    /// Reuse the existing below-desktop guard and its owned lower target.
    /// No query starts above the guard. Only the full native suite orders
    /// these windows. The DEV offscreen route never calls this test.
    func nativeCompanionHits(in temp: URL, pet: PetView, upper: PetPanel, lower: PetPanel,
                             guardWindow: PetPanel, center: CGRect, target: (CGPoint) -> Int) throws {
        let level = upper.level.rawValue + 1
        try expect(companionSamples.count == 32 && level < guardWindow.level.rawValue &&
                   guardWindow.level.rawValue < Int(CGWindowLevelForKey(.desktopWindow)), "没有自有提示命中测试层")
        let initial = upper.frame
        defer { pet.cue = nil; upper.setFrame(initial, display: false) }
        func flush() {
            CATransaction.flush()
            RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.12))
        }
        var hits = 0, passes = 0
        for sample in companionSamples {
            let frame = sample.frame
            let size = frame.size
            let rect = center.insetBy(dx: (center.width-size)/2, dy: (center.height-size)/2)
            upper.setFrame(rect, display: false)
            let pixels = Int((size*upper.backingScaleFactor).rounded())
            let sprite = try require(sample.art.sprite(physical: frame.physical, pixels: pixels), "缺少实际承托格")
            pet.display(sprite: sprite, frame: frame)
            pet.cue = sample.cue
            upper.display()
            flush()
            let anchor = CompanionCue.center(size: size, left: frame.facing_left != 0)
            try expect(pet.paintedCue == sample.cue && !upper.canBecomeKey && !upper.canBecomeMain &&
                       !upper.ignoresMouseEvents && pet.subviews.isEmpty, "提示额外接受焦点或输入")
            for dx in [-6.0, 0, 6] {
                let point = CGPoint(x: anchor.x+dx, y: anchor.y)
                try expect(pet.hitTest(point) === pet && target(point) == upper.windowNumber,
                           "提示挡住了宠物本身或未命中原位身体")
                hits += 1
            }
            for x in [4.0, size-4] {
                let clear = CGPoint(x: x, y: size-4)
                try expect(pet.hitTest(clear) == nil && target(clear) == lower.windowNumber,
                           "提示扩大了原图透明区命中")
                passes += 1
            }
        }
        // Dispatch native events through an ordered, non-key panel. Its
        // synthetic desktop is fixed, so pin it back under the guard between
        // events if the controller reinstalled the logical body position.
        for seed in [4, 15] {
            try groundRound(temp, seed) { f in
                if seed == 4 { try f.offer() } else { try f.listen() }
                let window = f.app.panel
                window.level = NSWindow.Level(level)
                window.collectionBehavior = guardWindow.collectionBehavior
                window.setFrame(center, display: false)
                try f.check(window.level.rawValue == level && !window.canBecomeMain && !window.canBecomeKey,
                            "真实输入面板越界")
                window.display()
                window.orderFrontRegardless()
                defer { window.orderOut(nil) }
                flush()
                let anchor = CompanionCue.center(size: center.width, left: true)
                let p = upper.convertPoint(fromScreen: window.convertPoint(toScreen: anchor))
                try f.check(window.isVisible && target(p) == window.windowNumber &&
                            !window.isKeyWindow && f.app.pet.paintedCue != nil, "提示不是最高可交互身体")
                try f.mouse(.leftMouseDown, after: 20)
                try f.check(f.app.companion.press?.listen == (seed == 15) && f.app.gesture.isDown &&
                            !window.isKeyWindow, "原生首次按下未取得票")
                window.setFrame(center, display: false)
                try f.mouse(.leftMouseUp, after: 30)
                window.orderOut(nil)
                if seed == 4 { try f.run(500) }
                try f.check((seed == 4 ? f.event == PV_EVT_BUBBLE_LIFT : f.state.count == 1) &&
                            !NSApp.isActive && NSApp.keyWindow == nil, "非激活输入未正确提交")
            }
        }
        try expect(hits == 96 && passes == 64 && !NSApp.isActive && NSApp.keyWindow == nil,
                   "原生提示缺少点透对照或取得焦点")
        print("companion native hits=\(hits) passes=\(passes) captures=2 scale=\(upper.backingScaleFactor)")
    }
}
