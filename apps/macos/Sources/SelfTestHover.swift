import AppKit

extension SelfTest {
    /// Compare rendered frames with the same adoption and no pointer input.
    /// Dispatch local events through PetPanel.sendEvent and PetView.track.
    func testReunionInput(in temp: URL, report: inout [String: Any]) throws {
        var reference: [[UInt32]] = []
        var passed: [String] = []
        for (name, entry) in [("baseline", -100), ("pending", 500), ("crossing", 725), ("playing", 850),
                              ("dwell", 850), ("pressPending", 500), ("pressPlaying", 850)] {
            let clock = Clock()
            let file = try seededFile(in: temp, seed: 4)
            let app = try lifeHost(clock, storage: .file(file))
            defer { app.stop() }
            let engine = app.engine
            app.environmentChanged(Notification(name: NSWorkspace.willSleepNotification))
            clock.advance(3_600_000)
            app.environmentChanged(Notification(name: NSWorkspace.didWakeNotification))
            let box = app.desktop.flip(app.panel.frame)
            let body = CGPoint(x: box.midX, y: box.midY)
            let clear = CGPoint(x: box.minX + 1, y: box.minY + 1)
            let mood = engine.frame.mood
            app.panel.level = NSWindow.Level(Int(CGWindowLevelForKey(.minimumWindow)) + 1)
            app.panel.orderFrontRegardless()
            app.panel.display()
            try expect(app.panel.isVisible && !app.panel.isKeyWindow, "本地事件未进入自有非激活面板")
            func step(_ ms: Int) {
                clock.advance(ms)
                app.advanceFrame()
            }
            if name.hasPrefix("press") {
                step(entry)
                try expect(engine.life?.flags == (entry < 750 ? PV_LIFE_REUNION_PENDING : PV_LIFE_REUNION_ACTIVE),
                           "未在重逢前后分别测试按下")
                try mouse(.leftMouseDown, app, at: body)
                try expect(app.gesture.isDown && app.nextWake == nil && engine.life?.flags == 0,
                           "实际按下没有立即撤销重逢 \(name)")
                try mouse(.leftMouseUp, app, at: body)
                let deadline = try require(app.gesture.deadline, "单击没有等待双击")
                step(251)
                try expect(engine.life?.flags == 0 && engine.frame.mood == mood && app.gesture.pendingTouch != nil,
                           "等待双击时重逢抢播或提前奖励")
                app.settleClick(at: deadline)
                try expect(engine.frame.mood == mood + 5 && engine.life?.flags == 0, "按下撤销重逢后丢失有效点击")
            } else if name == "dwell" {
                step(entry)
                try mouse(.mouseMoved, app, at: body)
                step(199)
                try expect(engine.life?.flags == PV_LIFE_REUNION_ACTIVE && engine.frame.has(PV_FLAG_HOVER_PENDING) &&
                           !engine.frame.has(PV_FLAG_HOVER_GREETING), "未停够 200 毫秒就打断重逢")
                step(1)
                try expect(engine.life?.flags == 0 && engine.frame.has(PV_FLAG_HOVER_GREETING) &&
                           app.pet.tile == engine.frame.tile && engine.frame.mood == mood,
                           "满 200 毫秒后实际问候没有接管重逢")
            } else {
                var trace: [[UInt32]] = []
                for t in stride(from: 25, through: 2_750, by: 25) {
                    step(25)
                    if t == entry {
                        try mouse(.mouseMoved, app, at: body)
                        try expect(app.handVisible && app.hoverPoint != nil && engine.frame.has(PV_FLAG_HOVER_PENDING),
                                   "本地移动未命中重逢姿势 \(name)")
                    } else if t == entry + 50 {
                        try mouse(.mouseMoved, app, at: clear)
                        try expect(!app.handVisible && app.hoverPoint == nil, "掠过后仍在悬停")
                    }
                    let state = try require(engine.life, "掠过后没有快照")
                    let frame = app.pet.displayed
                    trace.append([frame.clip, frame.tile, frame.facing_left, state.flags, state.mood])
                }
                if name == "baseline" {
                    try expect(trace[29][3] == PV_LIFE_REUNION_ACTIVE && engine.life?.flags == 0, "基准重逢未完整播放")
                    reference = trace
                } else {
                    try expect(trace == reference, "短暂掠过改变了重逢的实显动作或节奏 \(name)")
                }
            }
            passed.append(name)
        }
        report["reunion_input"] = passed
    }

    func testHoverGate() throws {
        var clock: TimeInterval = 100
        let engine = try makeEngine(storage: .memory, uptime: { clock })
        try expect(engine.save(name: "", renaming: false), "实体停留自测领养失败")
        let app = DesktopController(engine: engine, testDesktop: base)
        app.start(recover: true)
        defer { app.stop() }
        let box = base.flip(app.panel.frame)
        let face = CGPoint(x: box.midX, y: box.minY + 0.44 * box.height)
        let clear = CGPoint(x: box.minX + 1, y: box.minY + 1)
        // Local movement outside the silhouette never starts a hover timer.
        let original = engine.frame
        let originalWake = app.nextWake
        var delayed = 0
        for i in 0..<120 {
            let p = i % 3 == 0 ? clear : CGPoint(x: box.midX - 120, y: box.midY - CGFloat(i % 2) * 60)
            try mouse(.mouseMoved, app, at: p)
            engine.step(0)
            if app.hoverPoint != nil || app.nextWake != originalWake { delayed += 1 }
            try expect(!engine.frame.poseChanged(since: original) && engine.frame.rect == original.rect &&
                       !engine.frame.has(PV_FLAG_HOVER_PENDING), "轮廓外移动改变了姿势")
        }
        try expect(delayed == 0, "轮廓外移动仍请求指针采样")
        facts["pointer_delay_ms"] = delayed
        func enter() throws {
            try mouse(.mouseMoved, app, at: face)
            try expect(app.handVisible && engine.frame.has(PV_FLAG_HOVER_PENDING) &&
                       !engine.frame.has(PV_FLAG_HOVER_GREETING) && engine.frame.idle &&
                       (app.nextWake ?? 1) <= 0.200001, "首次移入未排程或过早打断")
        }
        try enter()
        clock += 0.199
        try mouse(.mouseMoved, app, at: clear)
        try expect(!engine.frame.has(PV_FLAG_HOVER_PENDING) && !app.handVisible && engine.frame.idle,
                   "199 毫秒离开未取消问候")
        try enter()
        clock += 0.199
        app.advanceFrame()
        try expect(engine.frame.next_ms == 1 && engine.frame.idle, "第 199 毫秒提前问候")
        try mouse(.leftMouseDown, app, at: face)
        try expect(app.gesture.isDown && !engine.frame.has(PV_FLAG_HOVER_PENDING), "按下未取消候选")
        try mouse(.leftMouseUp, app, at: face)
        let deadline = try require(app.gesture.deadline, "按下未进入单击判定")
        app.settleClick(at: deadline)
        try expect(engine.frame.action == 26, "候选期间按下未按实显脸区回应")
        app.trigger(.recover)
        try enter()
        clock += 0.199
        try selectPerformance(app, index: 1)
        try expect(!engine.frame.has(PV_FLAG_HOVER_PENDING) && engine.frame.action == 22, "手动表演未抢占候选")
        app.trigger(.recover)
        let start = clock
        try enter()
        clock += 0.199
        app.advanceFrame()
        try expect(engine.frame.idle && engine.frame.next_ms == 1, "实体停留不足 200 毫秒就改变姿势")
        clock += try require(app.nextWake, "丢失问候时钟")
        app.advanceFrame()
        let gate = Int(((clock - start) * 1000).rounded())
        try expect(gate == 200 && engine.frame.has(PV_FLAG_HOVER_GREETING), "问候时刻不正确或取消消耗冷却")
        facts["hover_gate_ms"] = gate
        clock += 0.999
        app.advanceFrame()
        try expect(engine.frame.has(PV_FLAG_HOVER_GREETING) && engine.frame.next_ms == 1, "问候不足 1000 毫秒")
        clock += 0.001
        app.advanceFrame()
        try expect(engine.frame.has(PV_FLAG_INVITING) && !engine.frame.awaitingHighFive, "1200 毫秒未邀请")
        clock += 0.417
        app.advanceFrame()
        try expect(engine.frame.awaitingHighFive, "1617 毫秒不可接掌")
    }
}
